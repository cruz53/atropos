// Simulator tests.
//
// Every .atp file in tests/simulation is run, and so is every folder in it that has a
// hardware file. The lines that start with "//?" say what to do:
//
//   //? overflow hold            a project setting; before anything else
//   //? set StartPB = TRUE       also Local.I1, or Other.Name for another program
//   //? force Motor = TRUE       and release Motor
//   //? scan 3                   runs 3 scans
//   //? run T#100ms              runs that long
//   //? expect Motor = TRUE
//   //? fault division by zero   the next fault that has not been looked at says this
//   //? stopped                  a fault has stopped the programs
//   //? reset
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "frontend.h"
#include "hardware.h"
#include "lexer.h"
#include "project.h"
#include "simulation.h"
#include "testing.h"

namespace {

using namespace atropos;

std::string trimmed(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\r");
    if (first == std::string::npos) return "";
    return text.substr(first, text.find_last_not_of(" \t\r") + 1 - first);
}

struct Scenario {
    std::string file;
    std::vector<SourceFile> sources;
    HardwareFile hardware;
    bool hasHardware = false;
    std::unique_ptr<Simulation> simulation;
    std::vector<RuntimeFault> faults;

    void start(const std::string& overflow) {
        Diagnostics diagnostics;
        const ProjectSettings settings = parseSettings("[execution]\ninteger_overflow = " + overflow, diagnostics);
        std::vector<const SourceFile*> files;
        for (const SourceFile& source : sources) files.push_back(&source);
        simulation = std::make_unique<Simulation>(files, hasHardware ? &hardware : nullptr, settings);
    }

    // A name by itself is a channel, or a variable of any program.
    int find(const std::string& name) const {
        int item = simulation->find("", name);
        for (const SourceFile& source : sources) {
            for (const Program& program : source.programs) {
                if (item < 0) item = simulation->find(program.name, name);
                const std::size_t dot = name.find('.');
                if (item < 0 && dot != std::string::npos && name.substr(0, dot) == program.name) {
                    item = simulation->find(program.name, name.substr(dot + 1));
                }
            }
        }
        return item;
    }

    void run(int scans) {
        for (int i = 0; i < scans; ++i) simulation->scan();
        for (RuntimeFault& fault : simulation->takeFaults()) faults.push_back(std::move(fault));
    }

    void play(const std::string& text) {
        std::string overflow = "wrap";
        std::istringstream lines(text);
        std::string line;
        for (int number = 1; std::getline(lines, line); ++number) {
            const std::size_t marker = line.find("//?");
            if (marker == std::string::npos) continue;
            const std::string at = file + ":" + std::to_string(number);
            const std::string command = trimmed(line.substr(marker + 3));
            const std::size_t space = command.find(' ');
            const std::string verb = command.substr(0, space);
            const std::string rest = space == std::string::npos ? "" : trimmed(command.substr(space));
            if (verb == "overflow") {
                overflow = rest;
                continue;
            }
            if (!simulation) start(overflow);
            if (verb == "scan") {
                run(rest.empty() ? 1 : std::stoi(rest));
            } else if (verb == "run") {
                Diagnostics diagnostics;
                Lexer lexer(rest, diagnostics);
                run(static_cast<int>(lexer.next().nanoseconds / simulation->period()));
            } else if (verb == "reset") {
                simulation->reset();
            } else if (verb == "stopped") {
                expectEqual(at, simulation->hasStopped() ? "stopped" : "running", "stopped");
            } else if (verb == "fault") {
                if (faults.empty()) {
                    expectEqual(at, "no fault", rest);
                    continue;
                }
                const std::string& message = faults.front().message;
                expectEqual(at, message.find(rest) != std::string::npos ? rest : message, rest);
                faults.erase(faults.begin());
            } else {
                const std::size_t equals = rest.find(" = ");
                const std::string name = trimmed(rest.substr(0, equals));
                const std::string value =
                    equals == std::string::npos ? "" : trimmed(rest.substr(equals + 3));
                const int item = find(name);
                if (item < 0) {
                    expectEqual(at, "there is no " + name, "");
                } else if (verb == "expect") {
                    expectEqual(at + " " + name, simulation->text(item), value);
                } else if (verb == "release") {
                    simulation->force(item, false);
                } else if (verb == "set" || verb == "force") {
                    expectEqual(at, simulation->setText(item, value), "");
                    if (verb == "force") simulation->force(item, true);
                } else {
                    expectEqual(at, "unknown command " + verb, "");
                }
            }
        }
        std::string unexpected;
        for (const RuntimeFault& fault : faults) {
            unexpected += std::to_string(fault.pos.line) + ": " + fault.message + "\n";
        }
        expectEqual(file + " faults left over", unexpected, "");
    }

    void add(const std::string& text) {
        Diagnostics diagnostics;
        sources.push_back(analyze(text, diagnostics));
        std::string problems;
        for (const Diagnostic& d : diagnostics.sorted()) problems += format("", d) + "\n";
        expectEqual(file + " has no mistakes", problems, "");
    }
};

void testScenarios(const std::filesystem::path& root) {
    int count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(root / "simulation")) {
        Scenario scenario;
        scenario.file = entry.path().filename().string();
        std::string script;
        if (!entry.is_directory()) {
            script = readText(entry.path());
            scenario.add(script);
        } else {
            for (const auto& part : std::filesystem::directory_iterator(entry.path())) {
                const std::string text = readText(part.path());
                if (isHardwareFile(part.path().u8string())) script = text;
                else scenario.add(text);
            }
            const ProjectPrograms project = readProjectPrograms(entry.path().u8string());
            Diagnostics diagnostics;
            scenario.hardware = analyzeHardware(script, &project.programs, diagnostics);
            scenario.hasHardware = true;
            expectEqual(scenario.file + " mistakes",
                        std::to_string(diagnostics.sorted().size()), "0");
        }
        scenario.play(script);
        ++count;
    }
    expectEqual("simulation files", count >= 7 ? "enough" : std::to_string(count), "enough");
}

// ---------------------------------------------------------------------------
// Arithmetic, compared with the same calculation in a type that is large enough.

template <typename T>
void testArithmetic(const std::string& type, std::mt19937& random) {
    using Limits = std::numeric_limits<T>;
    std::vector<__int128> values = {Limits::min(), Limits::min() + 1, 0, 1, 2, 3, 10,
                                    Limits::max() - 1, Limits::max(), Limits::max() / 2};
    if (Limits::is_signed) values.insert(values.end(), {-1, -2, -7});
    for (int i = 0; i < 6; ++i) values.push_back(static_cast<T>(random()));

    std::string wrong;
    const auto show = [](__int128 value) {
        return value < 0 ? std::to_string(static_cast<long long>(value))
                         : std::to_string(static_cast<unsigned long long>(value));
    };
    for (const std::string& overflow : {std::string("wrap"), std::string("hold")}) {
        Scenario scenario;
        scenario.file = type;
        scenario.add("PROGRAM P\nVAR A, B, S, D, M, Q, R, N : " + type +
                     "; END_VAR\nST Math\n S := A + B; D := A - B; M := A * B;\n"
                     " IF B <> 0 THEN Q := A / B; R := A MOD B; END_IF;\n N := ABS(A);\nEND_ST\n"
                     "END_PROGRAM\n");
        scenario.start(overflow);
        Simulation& simulation = *scenario.simulation;
        for (__int128 a : values) {
            for (__int128 b : values) {
                ir::Cell cell;
                cell.whole = static_cast<std::int64_t>(a);
                simulation.set(simulation.find("P", "A"), cell);
                cell.whole = static_cast<std::int64_t>(b);
                simulation.set(simulation.find("P", "B"), cell);
                simulation.scan();
                const auto check = [&](const char* name, __int128 exact) {
                    T expected = static_cast<T>(static_cast<unsigned __int128>(exact));
                    if (overflow == "hold" && exact < Limits::min()) expected = Limits::min();
                    if (overflow == "hold" && exact > Limits::max()) expected = Limits::max();
                    const auto actual =
                        static_cast<T>(simulation.value(simulation.find("P", name)).whole);
                    if (actual == expected) return;
                    wrong += std::string(name) + " of " + show(a) + ", " + show(b) + "; ";
                };
                check("S", a + b);
                check("D", a - b);
                // Two large ULINT values do not even fit in 128 bits.
                __int128 product = 0;
                if (!__builtin_mul_overflow(a, b, &product)) check("M", product);
                if (b != 0) {
                    check("Q", a / b);
                    check("R", a % b);
                }
                check("N", a < 0 ? -a : a);
            }
        }
    }
    expectEqual("arithmetic of " + type, wrong, "");
}

// ---------------------------------------------------------------------------
// Long lines must not use up the stack.

void testLongLines() {
    std::string text = "PROGRAM P\nVAR A, B, M, N, L : BOOL; I, J : DINT; END_VAR\nLADDER Logic\n";
    text += "RUNG Wide A";
    for (int i = 0; i < 990; ++i) text += " | B";
    text += " -> M;\nRUNG Long A";
    for (int i = 0; i < 990; ++i) text += " & B";
    text += " -> N;\nEND_LADDER\nST Math\nI := J";
    for (int i = 0; i < 990; ++i) text += " + J";
    text += ";\nL := A";
    for (int i = 0; i < 990; ++i) text += " OR B";
    text += ";\nIF I = 1 THEN J := 1;\n";
    for (int i = 0; i < 20000; ++i) text += "ELSIF I = " + std::to_string(i + 2) + " THEN J := 2;\n";
    text += "END_IF;\nEND_ST\nEND_PROGRAM\n";
    Scenario scenario;
    scenario.file = "long lines";
    scenario.add(text);
    scenario.start("wrap");
    Simulation& simulation = *scenario.simulation;
    const auto textOf = [&](const char* name) {
        return simulation.text(simulation.find("P", name)) + " ";
    };
    simulation.setText(simulation.find("P", "B"), "TRUE");
    simulation.setText(simulation.find("P", "J"), "1");
    simulation.scan();
    expectEqual("long lines", textOf("M") + textOf("N") + textOf("L") + textOf("I") + textOf("J"),
                "TRUE FALSE TRUE 991 2 ");
}

}  // namespace

void testSimulation(const std::filesystem::path& root) {
    testScenarios(root);
    std::mt19937 random(7);
    testArithmetic<std::int8_t>("SINT", random);
    testArithmetic<std::int16_t>("INT", random);
    testArithmetic<std::int32_t>("DINT", random);
    testArithmetic<std::int64_t>("LINT", random);
    testArithmetic<std::uint8_t>("USINT", random);
    testArithmetic<std::uint16_t>("UINT", random);
    testArithmetic<std::uint32_t>("UDINT", random);
    testArithmetic<std::uint64_t>("ULINT", random);
    testLongLines();
}
