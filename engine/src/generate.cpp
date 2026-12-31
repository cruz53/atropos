#include "generate.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <utility>

#include "lower.h"
#include "runtime_files.h"
#include "text.h"

namespace atropos {

namespace {

using ir::Node;
using ir::Op;
using ir::Statement;

// Every name from the source gets a '_' at the end. So it cannot be a word of C++ or a
// macro of the board, and it cannot clash with the names that are made up here.
std::string own(const std::string& name) { return name + "_"; }

std::string cppType(ElementaryType type) { return std::string(nameOf(type)); }

std::string indented(int depth) { return std::string(static_cast<std::size_t>(depth) * 4, ' '); }

std::string literal(const ir::Cell& cell, ElementaryType type) {
    if (type == ElementaryType::Bool) return cell.whole != 0 ? "true" : "false";
    if (isReal(type)) {
        if (std::isinf(cell.real)) return cell.real > 0 ? "INFINITY" : "-INFINITY";
        char text[40];
        std::snprintf(text, sizeof text, type == ElementaryType::Real ? "%.9g" : "%.17g",
                      cell.real);
        std::string result = text;
        std::replace(result.begin(), result.end(), ',', '.');  // The PC's region again.
        if (result.find_first_of(".e") == std::string::npos) result += ".0";
        return type == ElementaryType::Real ? result + "f" : result;
    }
    std::string number;
    if (type == ElementaryType::Ulint) {
        number = std::to_string(static_cast<std::uint64_t>(cell.whole)) + "u";
    } else if (cell.whole == INT64_MIN) {
        number = "INT64_MIN";  // Written out, it would be too large before the minus.
    } else {
        number = std::to_string(cell.whole);
    }
    return cppType(type) + "(" + number + ")";
}

struct Writer {
    const ir::Module& module;
    std::string text;
    std::map<ir::Slot, std::size_t> blockOf;  // For each pin.
    std::vector<int> programOfRoutine;

    explicit Writer(const ir::Module& source) : module(source) {
        for (std::size_t i = 0; i < module.blocks.size(); ++i) {
            const ir::Slot first = module.blocks[i].firstPin;
            const std::string instance = instanceName(first);
            for (ir::Slot pin = first; pin < static_cast<ir::Slot>(module.variables.size()) &&
                                       at(pin).role == ir::Variable::Role::Pin &&
                                       at(pin).program == at(first).program &&
                                       instanceName(pin) == instance;
                 ++pin) {
                blockOf[pin] = i;
            }
        }
    }

    const ir::Variable& at(ir::Slot slot) const {
        return module.variables[static_cast<std::size_t>(slot)];
    }
    const std::string& programName(int program) const {
        return module.programs[static_cast<std::size_t>(program)].name;
    }
    // Timer1 of Timer1.Q
    std::string instanceName(ir::Slot pin) const {
        return at(pin).name.substr(0, at(pin).name.find('.'));
    }
    std::string memberName(ir::Slot pin) const {
        return at(pin).name.substr(at(pin).name.find('.') + 1);
    }

    std::string name(ir::Slot slot) const {
        if (slot == module.elapsed) return "run.scan.elapsed";
        const ir::Variable& variable = at(slot);
        const std::string program = own(programName(variable.program)) + ".";
        switch (variable.role) {
            case ir::Variable::Role::Declared: return program + own(variable.name);
            case ir::Variable::Role::Pin:
            case ir::Variable::Role::Step:
                return program + own(instanceName(slot)) + "." + memberName(slot);
            case ir::Variable::Role::Hidden: break;
        }
        return program + "h" + std::to_string(slot);
    }

    void line(int depth, const std::string& content) {
        text += indented(depth) + content + "\n";
    }

    // ----- Values

    struct Value {
        std::string text;
        bool isSimple = true;  // Needs no brackets.
        bool canFail = false;
        Op joined = Op::Not;   // And or Or, if it is a row of those.
    };

    static std::string bracketed(const Value& value) {
        return value.isSimple ? value.text : "(" + value.text + ")";
    }

    // The first inputs are followed in a loop, because a long condition is a long line of
    // them.
    Value valueOf(const Node& node) const {
        std::vector<const Node*> waiting;
        const Node* start = &node;
        while (start->kind == Node::Kind::Operation) {
            waiting.push_back(start);
            start = start->inputs[0].get();
        }
        Value value;
        value.text = start->kind == Node::Kind::Constant ? literal(start->constant, start->type)
                                                         : name(start->slot);
        for (; !waiting.empty(); waiting.pop_back()) {
            value = applied(*waiting.back(), std::move(value));
        }
        return value;
    }

    Value applied(const Node& node, Value a) const {
        const auto second = [&] { return valueOf(*node.inputs[1]); };
        const auto infix = [&](const char* sign) {
            const Value b = second();
            Value result;
            result.canFail = a.canFail || b.canFail;
            result.isSimple = false;
            const bool isRow = a.joined == node.op && (node.op == Op::And || node.op == Op::Or);
            result.text = (isRow ? a.text : bracketed(a)) + " " + sign + " " + bracketed(b);
            result.joined = node.op;
            return result;
        };
        const std::string type = "<" + cppType(node.type) + ">(";
        const auto ofOne = [&](const char* function) {
            return Value{function + type + a.text + ", run.context)", true, true, Op::Not};
        };
        const auto ofTwo = [&](const char* function) {
            return Value{function + type + a.text + ", " + second().text + ", run.context)", true,
                         true, Op::Not};
        };
        const auto plain = [&](const char* function) {
            const Value b = second();
            return Value{function + type + a.text + ", " + b.text + ")", true,
                         a.canFail || b.canFail, Op::Not};
        };
        switch (node.op) {
            case Op::And: return infix("&&");
            case Op::Or: return infix("||");
            case Op::Xor: return infix("!=");
            case Op::Not: return {"!" + bracketed(a), true, a.canFail, Op::Not};
            case Op::Less: return infix("<");
            case Op::LessEqual: return infix("<=");
            case Op::Greater: return infix(">");
            case Op::GreaterEqual: return infix(">=");
            case Op::Equal: return infix("==");
            case Op::NotEqual: return infix("!=");
            case Op::Add: return ofTwo("add");
            case Op::Subtract: return ofTwo("subtract");
            case Op::Multiply: return ofTwo("multiply");
            case Op::Divide: return ofTwo("divide");
            case Op::Modulo: return ofTwo("modulo");
            case Op::Negate: return ofOne("negate");
            case Op::Absolute: return ofOne("absolute");
            case Op::Minimum: return plain("minimum");
            case Op::Maximum: return plain("maximum");
            case Op::Select: {
                const Value b = second();
                const Value c = valueOf(*node.inputs[2]);
                return {"select" + type + a.text + ", " + b.text + ", " + c.text + ")", true,
                        a.canFail || b.canFail || c.canFail, Op::Not};
            }
            case Op::Convert: return ofOne("convert");
            case Op::Truncate: return {"truncate(" + a.text + ", run.context)", true, true, Op::Not};
            case Op::SquareRoot: return ofOne("squareRoot");
            case Op::Ln: return ofOne("naturalLog");
            case Op::Log: return ofOne("decimalLog");
            case Op::Exp: return ofOne("exponential");
            case Op::Power: return ofTwo("power");
            case Op::Sin: return ofOne("sine");
            case Op::Cos: return ofOne("cosine");
            case Op::Tan: return ofOne("tangent");
            case Op::Asin: return ofOne("arcSine");
            case Op::Acos: return ofOne("arcCosine");
            case Op::Atan: return ofOne("arcTangent");
        }
        return a;
    }

    // ----- Statements

    static std::string stopIfFailed(SourcePos pos) {
        return "if (run.failed(" + std::to_string(pos.line) + ")) return false;";
    }

    std::string condition(const Statement& statement) const {
        const Value value = valueOf(*statement.value);
        if (!value.canFail) return value.text;
        return "run.test(" + value.text + ", " + std::to_string(statement.pos.line) + ")";
    }

    void write(const std::vector<Statement>& statements, int depth) {
        for (const Statement& statement : statements) write(statement, depth);
    }

    void write(const Statement& statement, int depth) {
        const std::string lineNumber = std::to_string(statement.pos.line);
        switch (statement.kind) {
            case Statement::Kind::Store: {
                const Value value = valueOf(*statement.value);
                if (!value.canFail) {
                    line(depth, name(statement.slot) + " = " + value.text + ";");
                    return;
                }
                // The variable keeps its value if the program has to stop here.
                line(depth, "{");
                line(depth + 1, "const " + cppType(statement.value->type) + " result = " +
                                    value.text + ";");
                line(depth + 1, stopIfFailed(statement.pos));
                line(depth + 1, name(statement.slot) + " = result;");
                line(depth, "}");
                return;
            }
            case Statement::Kind::If: writeIf(statement, depth); return;
            case Statement::Kind::Choose: writeChoose(statement, depth); return;
            case Statement::Kind::While: {
                line(depth, "for (;;) {");
                line(depth + 1, "if (run.isStuck(" + lineNumber + ")) return false;");
                const Value value = valueOf(*statement.value);
                line(depth + 1, "const bool isTrue = " + value.text + ";");
                if (value.canFail) line(depth + 1, stopIfFailed(statement.pos));
                line(depth + 1, "if (!isTrue) break;");
                write(statement.body, depth + 1);
                line(depth, "}");
                return;
            }
            case Statement::Kind::Repeat:
                line(depth, "do {");
                line(depth + 1, "if (run.isStuck(" + lineNumber + ")) return false;");
                write(statement.body, depth + 1);
                line(depth, "} while (!(" + valueOf(*statement.value).text + ") && !run.failed(" +
                                lineNumber + "));");
                line(depth, stopIfFailed(statement.pos));
                return;
            case Statement::Kind::For: {
                const std::string type = cppType(statement.value->type);
                line(depth, "{");
                line(depth + 1, "Loop<" + type + "> loop(" + valueOf(*statement.value).text + ", " +
                                    valueOf(*statement.limit).text + ", " +
                                    literal({statement.step, 0}, ElementaryType::Lint) + ");");
                line(depth + 1, stopIfFailed(statement.pos));
                line(depth + 1, "while (loop.next(" + name(statement.slot) + ")) {");
                line(depth + 2, "if (run.isStuck(" + lineNumber + ")) return false;");
                write(statement.body, depth + 2);
                line(depth + 1, "}");
                line(depth, "}");
                return;
            }
            case Statement::Kind::Exit: line(depth, "break;"); return;
            case Statement::Kind::Continue: line(depth, "continue;"); return;
            case Statement::Kind::Block: {
                const ir::Block& block = module.blocks[static_cast<std::size_t>(statement.index)];
                const std::string pin = name(block.firstPin);
                line(depth, pin.substr(0, pin.rfind('.')) + ".run(run.scan);");
                return;
            }
            case Statement::Kind::Routine:
                line(depth, "if (!action" + std::to_string(statement.index) + "()) return false;");
                return;
        }
    }

    void writeIf(const Statement& statement, int depth) {
        const Value value = valueOf(*statement.value);
        if (statement.value->kind == Node::Kind::Constant && statement.value->constant.whole != 0) {
            write(statement.body, depth);
            return;
        }
        line(depth, "if (" + condition(statement) + ") {");
        write(statement.body, depth + 1);
        if (!statement.otherwise.empty()) {
            line(depth, value.canFail ? "} else if (!run.hasStopped()) {" : "} else {");
            write(statement.otherwise, depth + 1);
        }
        line(depth, "}");
        if (value.canFail) line(depth, "if (run.hasStopped()) return false;");
    }

    // Only the first one that is true. After a fault, no other branch may run.
    void writeChoose(const Statement& statement, int depth) {
        bool canFail = false;
        bool isFirst = true;
        for (const Statement& choice : statement.body) {
            const bool isElse = choice.value->kind == Node::Kind::Constant &&
                                choice.value->constant.whole != 0;
            const std::string start = isFirst ? "if (" : "} else if (";
            if (!isElse) {
                line(depth, start + condition(choice) + ") {");
                canFail = canFail || valueOf(*choice.value).canFail;
            } else if (isFirst || canFail) {
                line(depth, start + "!run.hasStopped()) {");
            } else {
                line(depth, "} else {");
            }
            write(choice.body, depth + 1);
            isFirst = false;
            if (isElse) break;  // Nothing after it can run.
        }
        if (!isFirst) line(depth, "}");
        if (canFail) line(depth, "if (run.hasStopped()) return false;");
    }

    // ----- Everything

    void writeVariables(int program) {
        const std::string& programText = programName(program);
        line(0, "// The variables of " + programText + ".");
        line(0, "static struct {");
        std::set<std::string> steps;
        for (std::size_t i = 0; i < module.variables.size(); ++i) {
            const ir::Slot slot = static_cast<ir::Slot>(i);
            const ir::Variable& variable = module.variables[i];
            if (variable.program != program || slot == module.elapsed) continue;
            switch (variable.role) {
                case ir::Variable::Role::Declared:
                    line(1, cppType(variable.type) + " " + own(variable.name) + " = " +
                                literal(variable.initial, variable.type) + ";");
                    break;
                case ir::Variable::Role::Hidden:
                    line(1, cppType(variable.type) + " h" + std::to_string(i) + " = " +
                                literal(variable.initial, variable.type) + ";");
                    break;
                case ir::Variable::Role::Step:
                    if (steps.insert(toUpper(instanceName(slot))).second) {
                        line(1, "Step " + own(instanceName(slot)) + ";");
                    }
                    break;
                case ir::Variable::Role::Pin: {
                    const ir::Block& block = module.blocks[blockOf.at(slot)];
                    if (block.firstPin == slot) {
                        line(1, block.type + " " + own(instanceName(slot)) + ";");
                    }
                    break;
                }
            }
        }
        line(0, "} " + own(programText) + ";");
        line(0, "");
    }

    void writeAll(runtime::Overflow overflow) {
        const char* setting = overflow == runtime::Overflow::Hold    ? "Hold"
                              : overflow == runtime::Overflow::Fault ? "Fault"
                                                                     : "Wrap";
        line(0, "static Runner run(Overflow::" + std::string(setting) + ");");
        line(0, "");
        for (std::size_t i = 0; i < module.programs.size(); ++i) {
            writeVariables(static_cast<int>(i));
        }
        // An action can be used by any step, so they are all announced first.
        for (std::size_t i = 0; i < module.routines.size(); ++i) {
            line(0, "static bool action" + std::to_string(i) + "();");
        }
        if (!module.routines.empty()) line(0, "");
        for (std::size_t i = 0; i < module.routines.size(); ++i) {
            line(0, "static bool action" + std::to_string(i) + "() {");
            write(module.routines[i], 1);
            line(1, "return true;");
            line(0, "}");
            line(0, "");
        }
        for (const ir::Program& program : module.programs) {
            line(0, "// Returns false if a fault stopped it.");
            line(0, "static bool scan" + own(program.name) + "() {");
            line(1, "run.enter(\"" + program.name + "\");");
            write(program.statements, 1);
            line(1, "return true;");
            line(0, "}");
            line(0, "");
        }
    }
};

// ---------------------------------------------------------------------------
// The parts for a controller

constexpr const char* kNotice =
    "// Made by Atropos from your source. It belongs to you, but do not change it here: the\n"
    "// next time it is made, everything in this folder is written again.\n";

// A channel of the controller that is linked to something.
struct Channel {
    std::string name;  // D2, A0, LED3_R
    ElementaryType type;
    bool isOutput;
    std::string field() const { return (isOutput ? "out_" : "in_") + name; }
    std::string pin() const {
        if (isOutput && isAnalog()) return "DAC" + name.substr(1);
        return name;
    }
    bool isAnalog() const { return type != ElementaryType::Bool; }
    bool isLight() const { return name.rfind("LED", 0) == 0; }
};

class UnoQProject {
public:
    UnoQProject(const ir::Module& module, const HardwareFile& hardware)
        : module_(module), hardware_(hardware), writer_(module) {}

    GeneratedProject make(runtime::Overflow overflow) {
        GeneratedProject project;
        project.folder = hardware_.name;
        findProblems(project.problems);
        if (!project.problems.empty()) return project;
        readTask();
        for (const ResolvedLink& link : hardware_.links) addChannel(link);

        const std::string name = hardware_.name;
        project.files = {{name + ".ino", sketch()},
                         {"sketch.yaml", settingsFile()},
                         {"src/program.h", programHeader()},
                         {"src/program.cpp", programSource(overflow)},
                         {"src/controller.cpp", controllerSource()}};
        for (const RuntimeFile& file : runtimeFiles()) {
            project.files.push_back({"src/" + std::string(file.path), file.text()});
        }
        return project;
    }

private:
    void findProblems(std::vector<GeneratedProject::Problem>& problems) const {
        for (const HardwareSection& section : hardware_.sections) {
            if (section.keyword == "DEVICE") {
                problems.push_back({section.pos, "a DEVICE runs only in the simulator so far; the "
                                                 "UNO Q has its network on the Linux side"});
            }
        }
    }

    void readTask() {
        for (const HardwareSection& section : hardware_.sections) {
            if (section.keyword != "TASK") continue;
            for (const Reference& program : section.programs) order_.push_back(program.name);
            for (const HardwareSetting& setting : section.settings) {
                const auto* value = std::get_if<atropos::Value>(&setting.value);
                const auto* time = value ? std::get_if<TimeLiteral>(value) : nullptr;
                if (time == nullptr) continue;
                if (setting.name == "EVERY") period_ = time->nanoseconds;
                if (setting.name == "WATCHDOG") watchdog_ = time->nanoseconds;
            }
        }
    }

    static std::string pointOf(const ResolvedLink& link) {
        return toUpper(link.channel.substr(link.channel.find('.') + 1));
    }

    void addChannel(const ResolvedLink& link) {
        const Channel channel{pointOf(link), link.channelType, link.source.isOutput};
        const bool isKnown = std::any_of(
            channels_.begin(), channels_.end(),
            [&channel](const Channel& other) { return other.field() == channel.field(); });
        if (!isKnown) channels_.push_back(channel);
    }

    std::string sketch() const {
        return std::string(kNotice) +
               "//\n"
               "// The program is in src/program.cpp, and the pins in src/controller.cpp.\n"
               "#include \"src/program.h\"\n\n"
               "void setup() { controller::begin(); }\n\n"
               "void loop() { controller::runScan(); }\n";
    }

    // "no" makes the program start with the power, instead of when Linux is up.
    static std::string settingsFile() {
        return "default_fqbn: arduino:zephyr:unoq:wait_linux_boot=no\n";
    }

    std::string programHeader() const {
        std::string text = std::string(kNotice) + "#pragma once\n\n#include \"atropos/program.h\"\n\n"
                           "namespace machine {\n\n";
        const auto fields = [&](const char* title, const char* type, bool isOutput) {
            text += std::string("// ") + title + "\nstruct " + type + " {\n";
            for (const Channel& channel : channels_) {
                if (channel.isOutput != isOutput) continue;
                text += channel.isAnalog() ? "    float " + channel.field() + " = 0;  // Volts.\n"
                                           : "    bool " + channel.field() + " = false;\n";
            }
            text += "};\n\n";
        };
        fields("What the pins read.", "Inputs", false);
        fields("What the pins are set to.", "Outputs", true);
        return text +
               "constexpr atropos::runtime::Time kPeriod = " + std::to_string(period_) +
               ";    // Nanoseconds.\n"
               "constexpr atropos::runtime::Time kWatchdog = " + std::to_string(watchdog_) +
               ";  // 0 if there is none.\n\n"
               "extern atropos::runtime::Runner& runner;\n\n"
               "// Runs everything once. After a fault it only gives the outputs their ELSE values.\n"
               "void scan(const Inputs& inputs, Outputs& outputs, atropos::runtime::Time elapsed);\n\n"
               "}  // namespace machine\n\n"
               "namespace controller {\n\nvoid begin();\nvoid runScan();\n\n"
               "}  // namespace controller\n";
    }

    // The variable of a link.
    ir::Slot slotOf(const ResolvedLink& link) const {
        for (std::size_t i = 0; i < module_.variables.size(); ++i) {
            const ir::Variable& variable = module_.variables[i];
            if (variable.role == ir::Variable::Role::Declared &&
                sameName(variable.name, link.variable) &&
                sameName(writer_.programName(variable.program), link.program)) {
                return static_cast<ir::Slot>(i);
            }
        }
        return -1;
    }

    // The same steps as Simulation::carry.
    static std::string carried(const ResolvedLink& link, const std::string& value,
                               ElementaryType from, ElementaryType to) {
        if (link.source.isInverted) return "!" + value;
        if (!link.source.scale && !isReal(from) && !isReal(to)) return value;
        std::string amount = from == ElementaryType::Lreal ? value : "LREAL(" + value + ")";
        if (link.source.scale) {
            const HardwareScale& scale = *link.source.scale;
            amount = "scaled(" + amount;
            for (const NumberLiteral& end :
                 {scale.fromLow, scale.fromHigh, scale.toLow, scale.toHigh}) {
                amount += ", " + literal(cellOf(end, ElementaryType::Lreal), ElementaryType::Lreal);
            }
            amount += ")";
        }
        return "signal<" + cppType(to) + ">(" + amount + ")";
    }

    std::string programSource(runtime::Overflow overflow) {
        Writer logic(module_);
        logic.writeAll(overflow);
        std::string text = std::string(kNotice) + "#include \"program.h\"\n\n"
                           "using namespace atropos::runtime;\n\n" + logic.text;
        text += "namespace machine {\n\nRunner& runner = run;\n\n"
                "void scan(const Inputs& inputs, Outputs& outputs, Time elapsed) {\n"
                "    (void)inputs;\n    (void)outputs;\n"
                "    if (!run.hasStopped()) {\n        run.startScan(elapsed);\n";
        std::string outputs;
        std::string fallbacks;
        for (const ResolvedLink& link : hardware_.links) {
            const Channel channel{pointOf(link), link.channelType, link.source.isOutput};
            const ir::Slot slot = slotOf(link);
            const ElementaryType type = writer_.at(slot).type;
            const std::string variable = writer_.name(slot);
            if (!link.source.isOutput) {
                text += "        " + variable + " = " +
                        carried(link, "inputs." + channel.field(), channel.type, type) + ";\n";
                continue;
            }
            const std::string field = "outputs." + channel.field();
            outputs += "        " + field + " = " +
                       carried(link, variable, type, channel.type) + ";\n";
            const ir::Cell fallback = link.source.fallback
                                          ? cellOf(*link.source.fallback, channel.type)
                                          : ir::Cell{};
            fallbacks += "        " + field + " = " + literal(fallback, channel.type) + ";\n";
        }
        std::string programs;
        for (const std::string& program : order_) {
            for (const ir::Program& known : module_.programs) {
                if (sameName(known.name, program)) {
                    programs += (programs.empty() ? "" : " && ") + ("scan" + own(known.name)) + "()";
                }
            }
        }
        text += "        (void)(" + programs + ");  // The first one that fails is the last.\n    }\n";
        text += "    if (!run.hasStopped()) {\n" + outputs + "    } else {\n" + fallbacks + "    }\n}\n\n";
        return text + "}  // namespace machine\n";
    }

    std::string controllerSource() const {
        std::string setup;
        std::string read;
        std::string write;
        bool readsAnalog = false;
        bool writesAnalog = false;
        for (const Channel& channel : channels_) {
            const std::string pin = channel.pin();
            if (!channel.isOutput) {
                // An open input reads as FALSE, like the terminal of a PLC.
                if (!channel.isAnalog()) setup += "    pinMode(" + pin + ", INPUT_PULLDOWN);\n";
                read += channel.isAnalog()
                            ? "    readVolts(" + pin + ", inputs." + channel.field() + ");\n"
                            : "    inputs." + channel.field() + " = digitalRead(" + pin + ") == HIGH;\n";
                readsAnalog = readsAnalog || channel.isAnalog();
                continue;
            }
            const std::string value = "outputs." + channel.field();
            if (channel.isLight()) {
                setup += "    UnoQ::light(" + pin + ", false);\n";
                write += "    digitalWrite(" + pin + ", " + value + " ? LOW : HIGH);\n";
            } else if (channel.isAnalog()) {
                write += "    writeVolts(" + pin + ", " + value + ");\n";
                writesAnalog = true;
            } else {
                setup += "    pinMode(" + pin + ", OUTPUT);  // This also turns it off.\n";
                write += "    digitalWrite(" + pin + ", " + value + " ? HIGH : LOW);\n";
            }
        }
        std::string text = std::string(kNotice) +
                           "#include \"arduino_uno_q/controller.h\"\n#include \"program.h\"\n\n"
                           "using namespace atropos::runtime;\n\n"
                           "static UnoQ board(machine::kPeriod, machine::kWatchdog);\n"
                           "static machine::Inputs inputs;\nstatic machine::Outputs outputs;\n\n";
        if (readsAnalog) {
            text += "static void readVolts(int pin, float& volts) {\n"
                    "    const int raw = analogRead(pin);\n"
                    "    if (raw >= 0) volts = raw * 3.3f / 16383;  // It keeps its value if this fails.\n"
                    "}\n\n";
        }
        if (writesAnalog) {
            text += "static void writeVolts(dacPins pin, float volts) {\n"
                    "    const float raw = volts / 3.3f * 4095;\n"
                    "    analogWrite(pin, raw > 0 ? raw < 4095 ? static_cast<int>(raw + 0.5f) : 4095 : 0);\n"
                    "}\n\n";
        }
        text += "static void readPins() {\n" + read + "}\n\n"
                "static void writePins() {\n" + write + "}\n\n"
                "static bool isOverdue(std::uint32_t) { return board.isOverdue(); }\n\n"
                "void controller::begin() {\n" + setup;
        if (readsAnalog) text += "    analogReadResolution(14);\n";
        if (writesAnalog) text += "    analogWriteResolution(12);\n";
        return text +
               "    machine::runner.isOverdue = isOverdue;\n"
               "    board.begin();\n"
               "}\n\n"
               "void controller::runScan() {\n"
               "    const Time elapsed = board.waitForScan();\n"
               "    readPins();\n"
               "    machine::scan(inputs, outputs, elapsed);\n"
               "    writePins();\n"
               "    if (board.isTooSlow() && !machine::runner.hasStopped()) {\n"
               "        machine::runner.stopBecauseTooSlow(0);\n"
               "        machine::scan(inputs, outputs, 0);  // Only gives the outputs their ELSE values.\n"
               "        writePins();\n"
               "    }\n"
               "    if (!machine::runner.hasStopped()) {\n"
               "        board.showRunning();\n"
               "        return;\n"
               "    }\n"
               "    for (;;) board.showFault(machine::runner.stop);  // Until it is reset.\n"
               "}\n";
    }

    const ir::Module& module_;
    const HardwareFile& hardware_;
    Writer writer_;
    std::vector<std::string> order_;
    std::vector<Channel> channels_;
    std::int64_t period_ = 0;
    std::int64_t watchdog_ = 0;
};

}  // namespace

std::string generateLogic(const ir::Module& module, runtime::Overflow overflow) {
    Writer writer(module);
    writer.writeAll(overflow);
    return writer.text;
}

std::string cppNameOf(const ir::Module& module, ir::Slot slot) { return Writer(module).name(slot); }

bool canGenerateFor(const std::string& target) { return target == "ARDUINO_UNO_Q"; }

GeneratedProject generateProject(const std::vector<const SourceFile*>& files,
                                 const HardwareFile& hardware, const ProjectSettings& settings) {
    GeneratedProject project;
    if (!canGenerateFor(hardware.target)) {
        project.problems.push_back({hardware.targetPos, "code can only be made for ARDUINO_UNO_Q "
                                                        "so far; " + hardware.target +
                                                        " runs in the simulator"});
        return project;
    }
    // Only the Programs that the task runs.
    std::set<std::string> wanted;
    for (const HardwareSection& section : hardware.sections) {
        for (const Reference& program : section.programs) wanted.insert(toUpper(program.name));
    }
    ir::Module module = makeModule();
    for (const SourceFile* file : files) {
        for (const Program& program : file->programs) {
            if (wanted.count(toUpper(program.name)) != 0) lowerProgram(program, module);
        }
    }
    if (module.programs.empty()) {
        project.problems.push_back({hardware.pos, "the TASK runs no Program"});
        return project;
    }
    const runtime::Overflow overflow =
        settings.integerOverflow == IntegerOverflow::Hold    ? runtime::Overflow::Hold
        : settings.integerOverflow == IntegerOverflow::Fault ? runtime::Overflow::Fault
                                                             : runtime::Overflow::Wrap;
    return UnoQProject(module, hardware).make(overflow);
}

std::string writeProject(const GeneratedProject& project, const std::string& parentFolder,
                         std::string& folder) {
    namespace fs = std::filesystem;
    const fs::path root = fs::u8path(parentFolder) / "generated" / fs::u8path(project.folder);
    folder = root.u8string();
    for (const GeneratedFile& file : project.files) {
        const fs::path path = root / fs::u8path(file.path);
        std::error_code error;
        fs::create_directories(path.parent_path(), error);
        {
            std::ifstream existing(path, std::ios::binary);
            const std::string text{std::istreambuf_iterator<char>(existing), {}};
            if (existing && text == file.text) continue;
        }
        std::ofstream output(path, std::ios::binary);
        output << file.text;
        output.close();
        if (!output) return "cannot write '" + path.u8string() + "'";
    }
    return "";
}

}  // namespace atropos
