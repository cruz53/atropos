// Writes a test for generated code.
//
//   write_code_test TESTS FOLDER
//
// It runs every program of the simulator tests and the language tests in the simulator,
// with random inputs, and notes every variable after every scan. FOLDER/code_test.cpp then
// has the C++ that is made for each program, and what it has to do. The same file can be
// compiled for a controller, to compare that with the simulator too.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <random>
#include <sstream>

#include "frontend.h"
#include "generate.h"
#include "lower.h"
#include "project.h"
#include "simulation.h"
#include "testing.h"

namespace {

using namespace atropos;
namespace fs = std::filesystem;

constexpr int kScans = 60;

std::mt19937 randomNumbers(20261230);

int pick(int count) { return static_cast<int>(randomNumbers() % static_cast<unsigned>(count)); }

ir::Cell randomValue(ElementaryType type) {
    ir::Cell cell;
    if (type == ElementaryType::Bool) {
        cell.whole = pick(2);
    } else if (isReal(type)) {
        const double values[] = {0, 1, -1, 1.0e30, -3.5, 0.1, 100, 3.0e38, 2.5};
        cell.real = values[pick(9)];
        if (type == ElementaryType::Real) cell.real = static_cast<float>(cell.real);
    } else if (type == ElementaryType::Time) {
        const std::int64_t values[] = {0, 5'000'000, 30'000'000, 100'000'000};
        cell.whole = values[pick(4)];
    } else {
        // Small numbers, and both ends of the type.
        const int values[] = {0, 1, 2, 3, 7, 100, 127, -1, -5, -128};
        const std::string_view name = nameOf(type);
        const bool isUnsigned = name.front() == 'U';
        const int bits = name.find("SINT") != std::string_view::npos   ? 8
                         : name.find("DINT") != std::string_view::npos ? 32
                         : name.find("LINT") != std::string_view::npos ? 64
                                                                       : 16;
        const std::uint64_t all = ~std::uint64_t{0} >> (64 - bits);
        cell.whole = values[pick(isUnsigned ? 7 : 10)];
        if (pick(3) == 0) {
            const std::uint64_t largest = isUnsigned ? all : all >> 1;
            cell.whole = static_cast<std::int64_t>(pick(2) == 0 || isUnsigned
                                                       ? largest - static_cast<unsigned>(pick(3))
                                                       : ~largest + static_cast<unsigned>(pick(3)));
        }
    }
    return cell;
}

std::string number(const ir::Cell& cell, ElementaryType type) {
    char text[64];
    if (isReal(type)) {
        if (std::isnan(cell.real)) return "{0, NAN}";
        if (std::isinf(cell.real)) return cell.real > 0 ? "{0, INFINITY}" : "{0, -INFINITY}";
        std::snprintf(text, sizeof text, "{0, %.17g}", cell.real);
    } else if (cell.whole == INT64_MIN) {
        return "{INT64_MIN, 0}";
    } else {
        std::snprintf(text, sizeof text, "{%lldLL, 0}", static_cast<long long>(cell.whole));
    }
    return text;
}

// What runs, and how the test gets at it.
struct Subject {
    std::string name;
    std::string code;        // Everything before the test itself.
    std::string scan;        // Runs one scan.
    std::unique_ptr<Simulation> simulation;
    std::vector<int> items;               // To compare.
    std::vector<std::string> cppNames;    // Of the same ones.
    std::vector<int> inputs;              // To change at random.
    std::vector<std::string> inputNames;
};

// Appends the test and returns the name of its function.
std::string writeTest(Subject& subject, int index, std::ostringstream& out) {
    Simulation& simulation = *subject.simulation;
    const std::string space = "test" + std::to_string(index);
    const auto typeOf = [&](int item) {
        return simulation.items()[static_cast<std::size_t>(item)].type;
    };

    std::ostringstream sets;
    std::ostringstream expected;
    int scans = 0;
    bool isStuck = false;
    while (scans < kScans && !simulation.hasStopped()) {
        for (std::size_t i = 0; i < subject.inputs.size(); ++i) {
            if (scans == 0 || pick(6) != 0) continue;
            const ElementaryType type = typeOf(subject.inputs[i]);
            const ir::Cell cell = randomValue(type);
            simulation.set(subject.inputs[i], cell);
            sets << "    {" << scans << ", " << i << ", " << number(cell, type) << "},\n";
        }
        simulation.scan();
        ++scans;
        for (int item : subject.items) {
            expected << "    " << number(simulation.value(item), typeOf(item)) << ",\n";
        }
    }
    for (const RuntimeFault& fault : simulation.takeFaults()) {
        if (fault.isStopping && fault.message.find("never ends") != std::string::npos) {
            isStuck = true;
        }
    }

    out << "// ----- " << subject.name << "\nnamespace " << space << " {\n\n" << subject.code
        << "static const Set sets[] = {\n" << sets.str() << "    {-1, 0, {0, 0}}};\n"
        << "static const Cell expected[] = {\n" << expected.str() << "    {0, 0}};\n"
        << "static const char* const names[] = {";
    for (const std::string& name : subject.cppNames) out << "\"" << name << "\", ";
    out << "\"\"};\n\nstatic void set(int input, Cell cell) {\n    switch (input) {\n";
    for (std::size_t i = 0; i < subject.inputs.size(); ++i) {
        const std::string& name = subject.inputNames[i];
        out << "        case " << i << ": put(" << name << ", cell); break;\n";
    }
    out << "        default: (void)cell; break;\n    }\n}\n\nstatic bool check(const Cell* wanted, int scan) {\n"
        << "    bool isRight = true;\n    (void)wanted;\n    (void)scan;\n";
    for (std::size_t i = 0; i < subject.items.size(); ++i) {
        out << "    isRight = same(" << subject.cppNames[i] << ", wanted[" << i << "], names[" << i
            << "], scan) && isRight;\n";
    }
    out << "    return isRight;\n}\n\nstatic bool test() {\n"
        << "    return play(run, sets, expected, " << subject.items.size() << ", " << scans << ", "
        << (simulation.hasStopped() ? "true" : "false") << ", " << (isStuck ? "true" : "false")
        << ", set, check, [] { " << subject.scan << " });\n}\n\n}  // namespace " << space
        << "\n\n";
    return space;
}

const char* const kStart = R"(// Made by write_code_test.cpp.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <type_traits>

#include "Arduino.h"
#include "program.cpp"
#include "controller.cpp"

struct Cell {
    long long whole;
    double real;
};
struct Set {
    int scan;
    int input;
    Cell cell;
};

template <typename T>
void put(T& variable, Cell cell) {
    if constexpr (std::is_floating_point_v<T>) variable = static_cast<T>(cell.real);
    else variable = static_cast<T>(cell.whole);
}

template <typename T>
bool same(T actual, Cell wanted, const char* name, int scan) {
    bool isSame = false;
    double shown = 0;
    double shownWanted = 0;
    if constexpr (std::is_floating_point_v<T>) {
        // The last digits of SIN and the like depend on the library of the compiler.
        const double limit = std::fabs(wanted.real) * (sizeof(T) == 4 ? 1e-6 : 1e-13);
        isSame = static_cast<double>(actual) == wanted.real ||
                 std::fabs(static_cast<double>(actual) - wanted.real) <= limit ||
                 (std::isnan(actual) && std::isnan(wanted.real));
        shown = static_cast<double>(actual);
        shownWanted = wanted.real;
    } else {
        isSame = static_cast<long long>(actual) == wanted.whole;
        shown = static_cast<double>(actual);
        shownWanted = static_cast<double>(wanted.whole);
    }
    if (!isSame) {
        std::printf("  scan %d: %s is %g and should be %g\n", scan + 1, name, shown, shownWanted);
    }
    return isSame;
}

template <typename Put, typename Check, typename Scan1>
bool play(Runner& runner, const Set* sets, const Cell* expected, int width, int scans,
          bool willStop, bool isStuck, Put set, Check check, Scan1 scan) {
    // The same limit as in the simulator, or it would take too long in an emulator.
    runner.isOverdue = [](std::uint32_t passes) { return passes > 300000; };
    for (int i = 0; i < scans; ++i) {
        for (; sets->scan == i; ++sets) set(sets->input, sets->cell);
        scan();
        // How far an endless loop comes is not the same in both.
        if (i == scans - 1 && isStuck) break;
        if (!check(expected + i * width, i)) return false;
    }
    if (runner.hasStopped() != willStop) {
        std::printf("  it %s stop at line %d\n", willStop ? "did not" : "should not",
                    runner.stop.line);
        return false;
    }
    return true;
}

)";

// Checks the parts that only a controller has, with a pretend board.
const char* const kBoardTest = R"(
static bool expect(const char* what, bool isTrue) {
    if (!isTrue) std::printf("  board: %s\n", what);
    return isTrue;
}

static bool testBoard() {
    using namespace pretend;
    bool ok = true;
    controller::begin();
    ok = expect("inputs are pulled down", mode[D2] == INPUT_PULLDOWN) && ok;
    ok = expect("outputs start turned off", mode[D8] == OUTPUT && !level[D8]) && ok;
    ok = expect("lights start turned off", level[LED3_G]) && ok;
    ok = expect("converters", readBits == 14 && writeBits == 12) && ok;

    // 100 scans of 10 ms have to take a second, also when the counter starts over.
    const std::uint64_t start = cycles;
    for (int i = 0; i < 100; ++i) controller::runScan();
    const double seconds = static_cast<double>(cycles - start) / 160000000;
    ok = expect("the rate of the scans", seconds > 0.985 && seconds < 1.005) && ok;
    ok = expect("it is running", !machine::runner.hasStopped() && level[LED4_R]) && ok;

    level[D2] = true;
    analog[A2] = 16383;
    controller::runScan();
    ok = expect("an output turns on", level[D8]) && ok;
    ok = expect("a light turns on when its pin is low", !level[LED3_G]) && ok;
    ok = expect("an analog output", converter[0] == 3839 && converter[1] == 4095) && ok;
    ok = expect("an inverted output", level[D9]) && ok;
    for (int i = 0; i < 5; ++i) controller::runScan();
    ok = expect("a timer", !level[D9]) && ok;

    // Dividing by zero. The message comes when Linux has had time to start.
    level[D4] = true;
    try {
        controller::runScan();
        ok = expect("a fault stops everything", false);
    } catch (const Finished&) {
    }
    ok = expect("outputs turn off", !level[D8] && level[D9] && converter[1] == 1241) && ok;
    ok = expect("the red light", !level[LED4_R] && level[LED4_G]) && ok;
    ok = expect("the message",
                printed.find("Press, line 19: division by zero") != std::string::npos) && ok;

    CounterClock clock(3);  // A third of a second cannot be written exactly.
    clock.start(0xFFFFFFFE);
    ok = expect("a third", clock.read(0xFFFFFFFF) == 333333333) && ok;
    ok = expect("two thirds", clock.read(0) == 666666666) && ok;
    ok = expect("a whole second", clock.read(1) == 1000000000) && ok;
    return ok;
}
)";

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: write_code_test TESTS FOLDER\n";
        return 2;
    }
    const fs::path tests = argv[1];
    const fs::path output = argv[2];
    std::ostringstream out;
    out << kStart;
    std::vector<std::string> names;
    std::vector<std::string> spaces;

    std::vector<fs::path> paths;
    for (const char* folder : {"simulation", "conformance"}) {
        for (const auto& entry : fs::recursive_directory_iterator(tests / folder)) {
            if (entry.path().extension() == ".atp") paths.push_back(entry.path());
        }
    }
    std::sort(paths.begin(), paths.end());
    int index = 0;
    for (const fs::path& path : paths) {
        const std::string text = readText(path);
        Diagnostics diagnostics;
        const SourceFile file = analyze(text, diagnostics);
        if (diagnostics.hasErrors() || file.programs.empty()) continue;
        for (const char* overflow : {"wrap", "hold", "fault"}) {
            const ProjectSettings settings =
                parseSettings("[execution]\ninteger_overflow = " + std::string(overflow), diagnostics);
            ir::Module module = makeModule();
            for (const Program& program : file.programs) lowerProgram(program, module);
            Subject subject;
            subject.name = path.filename().string() + ", " + overflow;
            subject.code = generateLogic(
                module, std::string(overflow) == "wrap"   ? runtime::Overflow::Wrap
                        : std::string(overflow) == "hold" ? runtime::Overflow::Hold
                                                          : runtime::Overflow::Fault);
            subject.scan = "run.startScan(10000000); (void)(";
            for (std::size_t i = 0; i < module.programs.size(); ++i) {
                subject.scan += (i > 0 ? " && scan" : "scan") + module.programs[i].name + "_()";
            }
            subject.scan += ");";
            subject.simulation = std::make_unique<Simulation>(
                std::vector<const SourceFile*>{&file}, nullptr, settings);
            const auto& items = subject.simulation->items();
            for (std::size_t i = 0; i < items.size(); ++i) {
                const std::string name = cppNameOf(module, items[i].slot);
                subject.items.push_back(static_cast<int>(i));
                subject.cppNames.push_back(name);
                if (items[i].isWritten) continue;
                subject.inputs.push_back(static_cast<int>(i));
                subject.inputNames.push_back(name);
            }
            spaces.push_back(writeTest(subject, index++, out));
            names.push_back(subject.name);
        }
    }

    // A whole project, with its inputs and outputs.
    const fs::path folder = tests / "simulation" / "Bench";
    const ProjectPrograms project = readProjectPrograms(folder.u8string());
    Diagnostics diagnostics;
    const HardwareFile hardware =
        analyzeHardware(readText(folder / "Bench.hardware"), &project.programs, diagnostics);
    std::vector<const SourceFile*> files;
    for (const auto& source : project.sources) files.push_back(&source.file);
    const GeneratedProject code = generateProject(files, hardware, {});
    for (const GeneratedFile& file : code.files) {
        const fs::path path = output / file.path;
        fs::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << file.text;
    }
    Subject subject;
    subject.name = "Bench.hardware";
    subject.code = "static machine::Inputs in;\nstatic machine::Outputs out;\n"
                   "static Runner& run = machine::runner;\n";
    subject.scan = "machine::scan(in, out, 10000000);";
    subject.simulation = std::make_unique<Simulation>(files, &hardware, ProjectSettings{});
    const auto& items = subject.simulation->items();
    for (std::size_t i = 0; i < items.size(); ++i) {
        const std::string point = items[i].name.substr(items[i].name.find('.') + 1);
        if (items[i].kind == Simulation::Item::Kind::Output) {
            subject.items.push_back(static_cast<int>(i));
            subject.cppNames.push_back("out.out_" + point);
        } else if (items[i].kind == Simulation::Item::Kind::Input && point != "D4") {
            subject.inputs.push_back(static_cast<int>(i));
            subject.inputNames.push_back("in.in_" + point);
        }
    }

    out << kBoardTest << "\n";
    const std::string bench = writeTest(subject, index, out);
    out << "int main() {\n    int failures = 0;\n    int passed = 0;\n"
        << "    const auto count = [&](bool isRight, const char* name) {\n"
        << "        if (isRight) { ++passed; return; }\n        ++failures;\n"
        << "        std::printf(\"FAIL %s\\n\", name);\n    };\n";
    for (std::size_t i = 0; i < spaces.size(); ++i) {
        out << "    count(" << spaces[i] << "::test(), \"" << names[i] << "\");\n";
    }
    out << "    count(" << bench << "::test(), \"Bench.hardware\");\n"
        << "    run = Runner(Overflow::Wrap);\n    Press_ = {};\n"
        << "    count(testBoard(), \"the board\");\n"
        << "    std::printf(\"%d programs run as in the simulator, %d do not\\n\", passed, failures);\n"
        << "    return failures == 0 && passed > 30 ? 0 : 1;\n}\n";
    // A test that never uses a function says nothing about it.
    const std::string whole = out.str().substr(std::string(kStart).size());
    for (const char* part :
         {"add<", "subtract<", "multiply<", "divide<", "modulo<", "negate<", "absolute<",
          "minimum<", "maximum<", "select<", "convert<", "truncate(", "squareRoot<", "naturalLog<",
          "decimalLog<", "exponential<", "power<", "sine<", "cosine<", "tangent<", "arcSine<",
          "arcCosine<", "arcTangent<", "Loop<", "do {", "for (;;) {", "break;", "continue;", "TON ",
          "TOF ", "TP ", "R_TRIG ", "F_TRIG ", "CTU ", "CTD ", "CTUD ", "SR ", "RS "}) {
        if (whole.find(part) != std::string::npos) continue;
        std::cerr << "write_code_test: no test program uses '" << part << "'\n";
        return 1;
    }
    fs::create_directories(output);
    std::ofstream(output / "code_test.cpp", std::ios::binary) << out.str();
    return 0;
}
