#include "lower.h"

#include <cstdlib>
#include <locale>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <utility>

#include "catalog.h"
#include "check.h"
#include "functions.h"
#include "text.h"

namespace atropos {

using ir::Node;
using ir::NodePtr;
using ir::Op;
using ir::Slot;
using ir::Statement;
using ir::Variable;
using Statements = std::vector<Statement>;

ir::Cell cellOf(const Value& literal, ElementaryType type) {
    ir::Cell cell;
    if (const auto* number = std::get_if<NumberLiteral>(&literal)) {
        const std::string& text = number->text;
        if (isReal(type)) {
            std::istringstream stream(text);
            stream.imbue(std::locale::classic());  // Always '.', whatever the PC's region.
            stream >> cell.real;
            if (type == ElementaryType::Real) {
                cell.real = static_cast<double>(static_cast<float>(cell.real));
            }
        } else if (type == ElementaryType::Ulint) {
            cell.whole = static_cast<std::int64_t>(std::strtoull(text.c_str(), nullptr, 10));
        } else {
            cell.whole = std::strtoll(text.c_str(), nullptr, 10);
        }
    } else if (const auto* time = std::get_if<TimeLiteral>(&literal)) {
        cell.whole = time->nanoseconds;
    } else if (const auto* flag = std::get_if<BoolLiteral>(&literal)) {
        cell.whole = flag->value ? 1 : 0;
    }
    return cell;
}

ir::Module makeModule() {
    ir::Module module;
    Variable elapsed;
    elapsed.name = "elapsed";
    elapsed.type = ElementaryType::Time;
    elapsed.program = -1;
    module.variables.push_back(elapsed);
    return module;
}

namespace {

// ---------------------------------------------------------------------------
// Building blocks

NodePtr constant(ElementaryType type, ir::Cell cell) {
    auto expression = std::make_unique<Node>();
    expression->type = type;
    expression->constant = cell;
    return expression;
}

NodePtr truth(bool value) {
    ir::Cell cell;
    cell.whole = value ? 1 : 0;
    return constant(ElementaryType::Bool, cell);
}

template <typename... Inputs>
NodePtr operation(Op op, ElementaryType type, Inputs... inputs) {
    auto expression = std::make_unique<Node>();
    expression->kind = Node::Kind::Operation;
    expression->op = op;
    expression->type = type;
    (expression->inputs.push_back(std::move(inputs)), ...);
    return expression;
}

NodePtr both(NodePtr a, NodePtr b) {
    return operation(Op::And, ElementaryType::Bool, std::move(a), std::move(b));
}

NodePtr either(NodePtr a, NodePtr b) {
    return operation(Op::Or, ElementaryType::Bool, std::move(a), std::move(b));
}

NodePtr inverse(NodePtr a) {
    return operation(Op::Not, ElementaryType::Bool, std::move(a));
}

Statement store(Slot slot, NodePtr value, SourcePos pos) {
    Statement statement;
    statement.pos = pos;
    statement.slot = slot;
    statement.value = std::move(value);
    return statement;
}

Statement when(NodePtr condition, Statements body, SourcePos pos, Statements otherwise = {}) {
    Statement statement;
    statement.kind = Statement::Kind::If;
    statement.pos = pos;
    statement.value = std::move(condition);
    statement.body = std::move(body);
    statement.otherwise = std::move(otherwise);
    return statement;
}

Statements list(Statement statement) {
    Statements statements;
    statements.push_back(std::move(statement));
    return statements;
}

// A value before its type is final. A number by itself takes the type of whatever it is
// used with, so it is kept as text.
struct Operand {
    TypedValue value;          // What the checks know about it.
    NodePtr expression;  // Null for a number.

    bool isNumber() const { return value.constant.has_value(); }
};

// ---------------------------------------------------------------------------

class Lowering {
public:
    Lowering(const Program& program, ir::Module& module)
        : source_(program), module_(module), index_(static_cast<int>(module.programs.size())) {}

    void run() {
        ir::Program result;
        result.name = source_.name;
        module_.programs.push_back(std::move(result));
        declare();
        Statements statements;
        for (const Body& body : source_.bodies) {
            std::visit([&](const auto& node) { lower(node, statements); }, body);
        }
        module_.programs.back().statements = std::move(statements);
    }

private:
    // ----- Variables

    Slot add(const std::string& name, ElementaryType type, Variable::Role role) {
        Variable variable;
        variable.name = name;
        variable.type = type;
        variable.role = role;
        variable.program = index_;
        module_.variables.push_back(std::move(variable));
        const Slot slot = static_cast<Slot>(module_.variables.size()) - 1;
        if (role != Variable::Role::Hidden) slots_[toUpper(name)] = slot;
        return slot;
    }

    Slot hidden(ElementaryType type = ElementaryType::Bool) {
        return add("", type, Variable::Role::Hidden);
    }

    void declare() {
        const std::set<std::string> written = writtenVariables(source_);
        for (const Declaration& declaration : source_.declarations) {
            ElementaryType type{};
            const bool isElementary = findElementaryType(declaration.typeName, type);
            for (const Reference& name : declaration.names) {
                if (!isElementary) {
                    declareBlock(name.name, *findStandardFunctionBlock(declaration.typeName));
                    continue;
                }
                const Slot slot = add(name.name, type, Variable::Role::Declared);
                Variable& variable = at(slot);
                variable.isWritten = written.count(toUpper(name.name)) != 0;
                if (declaration.initialValue) {
                    variable.initial = cellOf(*declaration.initialValue, type);
                }
            }
        }
        for (const Body& body : source_.bodies) {
            const auto* chart = std::get_if<SfcBody>(&body);
            if (chart == nullptr) continue;
            for (const SfcStep& step : chart->steps) {
                add(step.name + ".X", ElementaryType::Bool, Variable::Role::Step);
                add(step.name + ".T", ElementaryType::Time, Variable::Role::Step);
            }
        }
    }

    void declareBlock(const std::string& name, const StandardFunctionBlock& type) {
        ir::Block block;
        block.type = std::string(type.type);
        block.firstPin = static_cast<Slot>(module_.variables.size());
        const auto pin = [&](const Pin& source) {
            add(name + "." + std::string(source.name), source.type, Variable::Role::Pin);
        };
        pin(type.powerInput);
        for (const Pin& parameter : type.parameters) pin(parameter);
        for (const Pin& output : type.outputs) pin(output);
        blocks_[toUpper(name)] = static_cast<int>(module_.blocks.size());
        module_.blocks.push_back(std::move(block));
    }

    Variable& at(Slot slot) { return module_.variables[static_cast<std::size_t>(slot)]; }

    Slot find(const std::string& name) const {
        const std::string key = toUpper(name);
        const auto wire = wires_.find(key);
        return wire != wires_.end() ? wire->second : slots_.at(key);
    }

    NodePtr load(Slot slot) {
        auto expression = std::make_unique<Node>();
        expression->kind = Node::Kind::Load;
        expression->type = at(slot).type;
        expression->slot = slot;
        return expression;
    }

    void probe(SourcePos pos, int pin, Slot slot) {
        module_.programs.back().probes.push_back({pos, pin, slot});
    }

    // ----- Values and functions

    Operand operandOf(const Value& value) {
        Operand operand;
        operand.value.isKnown = true;
        if (const auto* number = std::get_if<NumberLiteral>(&value)) {
            operand.value.constant = *number;
            operand.value.type = typeOfNumber(number->text);
        } else if (const auto* reference = std::get_if<Reference>(&value)) {
            return known(load(find(reference->name)));
        } else {
            const ElementaryType type = std::holds_alternative<TimeLiteral>(value)
                                            ? ElementaryType::Time
                                            : ElementaryType::Bool;
            return known(constant(type, cellOf(value, type)));
        }
        return operand;
    }

    static Operand known(NodePtr expression) {
        Operand operand;
        operand.value.isKnown = true;
        operand.value.type = expression->type;
        operand.expression = std::move(expression);
        return operand;
    }

    static NodePtr as(Operand operand, ElementaryType type) {
        if (operand.isNumber()) return constant(type, cellOf(*operand.value.constant, type));
        if (operand.expression->type == type) return std::move(operand.expression);
        return operation(Op::Convert, type, std::move(operand.expression));
    }

    static ElementaryType commonTypeOf(const std::vector<Operand>& operands, std::size_t from = 0) {
        std::vector<TypedValue> values;
        for (std::size_t i = from; i < operands.size(); ++i) values.push_back(operands[i].value);
        std::vector<Problem> unused;
        return unify(values, "", unused).value_or(ElementaryType::Bool);
    }

    // Joins any number of inputs from left to right: ((a + b) + c).
    static NodePtr join(Op op, ElementaryType type, std::vector<Operand> operands) {
        NodePtr result = as(std::move(operands.front()), type);
        for (std::size_t i = 1; i < operands.size(); ++i) {
            result = operation(op, type, std::move(result), as(std::move(operands[i]), type));
        }
        return result;
    }

    // The rules for types are those of callFunction in functions.cpp.
    static NodePtr call(const std::string& name, std::vector<Operand> inputs) {
        static const std::map<std::string, Op> logic = {
            {"AND", Op::And}, {"OR", Op::Or}, {"XOR", Op::Xor}};
        static const std::map<std::string, Op> comparisons = {
            {"GT", Op::Greater}, {"GE", Op::GreaterEqual}, {"EQ", Op::Equal},
            {"LE", Op::LessEqual}, {"LT", Op::Less}, {"NE", Op::NotEqual}};
        static const std::map<std::string, Op> arithmetic = {
            {"ADD", Op::Add}, {"SUB", Op::Subtract}, {"MUL", Op::Multiply}, {"DIV", Op::Divide},
            {"MOD", Op::Modulo}, {"MIN", Op::Minimum}, {"MAX", Op::Maximum}};
        static const std::map<std::string, Op> real = {
            {"SQRT", Op::SquareRoot}, {"LN", Op::Ln}, {"LOG", Op::Log}, {"EXP", Op::Exp},
            {"EXPT", Op::Power}, {"SIN", Op::Sin}, {"COS", Op::Cos}, {"TAN", Op::Tan},
            {"ASIN", Op::Asin}, {"ACOS", Op::Acos}, {"ATAN", Op::Atan}};

        if (const auto found = logic.find(name); found != logic.end()) {
            return join(found->second, ElementaryType::Bool, std::move(inputs));
        }
        if (const auto found = comparisons.find(name); found != comparisons.end()) {
            const ElementaryType type = commonTypeOf(inputs);
            return operation(found->second, ElementaryType::Bool, as(std::move(inputs[0]), type),
                             as(std::move(inputs[1]), type));
        }
        if (name == "SEL") {
            const ElementaryType type = commonTypeOf(inputs, 1);
            return operation(Op::Select, type, as(std::move(inputs[0]), ElementaryType::Bool),
                             as(std::move(inputs[1]), type), as(std::move(inputs[2]), type));
        }
        if (const auto found = real.find(name); found != real.end()) {
            ElementaryType type = ElementaryType::Real;
            for (const Operand& input : inputs) {
                if (!input.isNumber() && !convertsTo(input.value.type, type)) {
                    type = ElementaryType::Lreal;
                }
            }
            auto result = operation(found->second, type);
            for (Operand& input : inputs) result->inputs.push_back(as(std::move(input), type));
            return result;
        }
        if (name == "TRUNC") {
            return operation(Op::Truncate, ElementaryType::Dint,
                             as(std::move(inputs[0]), ElementaryType::Lreal));
        }
        if (const std::size_t middle = name.find("_TO_"); middle != std::string::npos) {
            ElementaryType from{};
            ElementaryType to{};
            findElementaryType(name.substr(0, middle), from);
            findElementaryType(name.substr(middle + 4), to);
            NodePtr input = as(std::move(inputs[0]), from);
            return from == to ? std::move(input)
                              : operation(Op::Convert, to, std::move(input));
        }
        const ElementaryType type = commonTypeOf(inputs);
        if (name == "ABS") {
            return operation(Op::Absolute, type, as(std::move(inputs[0]), type));
        }
        if (name == "LIMIT") {
            NodePtr low = operation(Op::Maximum, type, as(std::move(inputs[1]), type),
                                          as(std::move(inputs[0]), type));
            return operation(Op::Minimum, type, std::move(low), as(std::move(inputs[2]), type));
        }
        return join(arithmetic.at(name), type, std::move(inputs));
    }

    Statement assign(const std::string& name, Operand value, SourcePos pos) {
        const Slot slot = find(name);
        return store(slot, as(std::move(value), at(slot).type), pos);
    }

    Statement runBlock(const std::string& instance, SourcePos pos) {
        Statement statement;
        statement.kind = Statement::Kind::Block;
        statement.pos = pos;
        statement.index = blocks_.at(toUpper(instance));
        return statement;
    }

    // ----- Ladder

    // Where power comes from: the left rail, or any of these elements.
    struct Power {
        bool isRail = false;
        std::vector<Slot> from;
    };

    NodePtr read(const Power& power) {
        if (power.isRail) return truth(true);
        NodePtr result;
        for (Slot slot : power.from) {
            result = result ? either(std::move(result), load(slot)) : load(slot);
        }
        return result;
    }

    void lower(const LadderBody& body, Statements& to) {
        for (const Rung& rung : body.rungs) {
            const Power power = lower(*rung.condition, Power{true, {}}, to);
            for (const Target& target : rung.targets) lower(target, power, to);
        }
    }

    // Follows the power through a condition (spec/ladder.md 4.6). Each element stores
    // whether power leaves it, which is also what a live drawing shows.
    Power lower(const Expression& expression, const Power& in, Statements& to) {
        if (const auto* chain = std::get_if<Chain>(&expression.node)) {
            Power soFar = lower(*chain->first, in, to);
            for (const Link& link : chain->links) {
                if (link.kind == Link::Kind::Series) {
                    soFar = lower(*link.term, soFar, to);
                } else {
                    const Power branch = lower(*link.term, in, to);
                    soFar.isRail = soFar.isRail || branch.isRail;
                    soFar.from.insert(soFar.from.end(), branch.from.begin(), branch.from.end());
                }
            }
            return soFar;
        }
        const Slot out = hidden();
        probe(expression.pos, 0, out);
        if (const auto* contact = std::get_if<Contact>(&expression.node)) {
            NodePtr passes = load(find(contact->variable.name));
            if (contact->normallyClosed) passes = inverse(std::move(passes));
            to.push_back(store(out, both(read(in), std::move(passes)), expression.pos));
        } else if (const auto* comparison = std::get_if<Comparison>(&expression.node)) {
            std::vector<Operand> inputs;
            inputs.push_back(operandOf(comparison->left));
            inputs.push_back(operandOf(comparison->right));
            to.push_back(store(out, both(read(in), call(comparison->name, std::move(inputs))),
                               expression.pos));
        } else {
            const auto& block = std::get<FunctionBlockCall>(expression.node);
            const Slot output = lowerCall(block, in, to);
            to.push_back(store(out, load(output), expression.pos));
        }
        return Power{false, {out}};
    }

    // Returns the pin that continues the rung.
    Slot lowerCall(const FunctionBlockCall& call, const Power& in, Statements& to) {
        const StandardFunctionBlock& type = *findStandardFunctionBlock(call.type);
        const std::string prefix = call.instance + ".";
        to.push_back(store(find(prefix + std::string(type.powerInput.name)), read(in), call.pos));
        for (const Parameter& parameter : call.parameters) {
            to.push_back(assign(prefix + parameter.name, operandOf(parameter.value), call.pos));
        }
        to.push_back(runBlock(call.instance, call.pos));
        return find(prefix + std::string(type.powerOutput().name));
    }

    void lower(const Target& target, const Power& power, Statements& to) {
        if (const auto* call = std::get_if<FunctionBlockCall>(&target)) {
            lowerCall(*call, power, to);
        } else if (const auto* move = std::get_if<MoveAction>(&target)) {
            to.push_back(when(read(power),
                              list(assign(move->destination.name, operandOf(move->source),
                                          move->pos)),
                              move->pos));
        } else {
            const auto& coil = std::get<Coil>(target);
            const Slot slot = find(coil.variable.name);
            const SourcePos pos = coil.variable.pos;
            if (coil.kind == Coil::Kind::Normal) {
                to.push_back(store(slot, read(power), pos));
            } else {
                const bool value = coil.kind == Coil::Kind::Set;
                to.push_back(when(read(power), list(store(slot, truth(value), pos)), pos));
            }
        }
    }

    // A condition without function blocks, as a plain expression.
    NodePtr conditionOf(const Expression& expression) {
        if (const auto* chain = std::get_if<Chain>(&expression.node)) {
            NodePtr result = conditionOf(*chain->first);
            for (const Link& link : chain->links) {
                NodePtr term = conditionOf(*link.term);
                result = link.kind == Link::Kind::Series
                             ? both(std::move(result), std::move(term))
                             : either(std::move(result), std::move(term));
            }
            return result;
        }
        if (const auto* contact = std::get_if<Contact>(&expression.node)) {
            NodePtr passes = load(find(contact->variable.name));
            return contact->normallyClosed ? inverse(std::move(passes)) : std::move(passes);
        }
        const auto& comparison = std::get<Comparison>(expression.node);
        std::vector<Operand> inputs;
        inputs.push_back(operandOf(comparison.left));
        inputs.push_back(operandOf(comparison.right));
        return call(comparison.name, std::move(inputs));
    }

    // ----- Function Block Diagram

    void lower(const FbdBody& body, Statements& to) {
        for (const FbdNetwork& network : body.networks) {
            for (const FbdStatement& statement : network.statements) {
                std::visit([&](const auto& node) { lowerBox(node, statement.pos, to); },
                           statement.node);
            }
            wires_.clear();
        }
    }

    Operand inputOf(const FbdInput& input) {
        Operand operand = operandOf(input.value);
        if (!input.inverted) return operand;
        return known(inverse(std::move(operand.expression)));
    }

    Slot lowerFunction(const FbdFunction& function, SourcePos pos, Statements& to) {
        std::vector<Operand> inputs;
        for (const FbdInput& input : function.inputs) inputs.push_back(inputOf(input));
        NodePtr value = call(function.name, std::move(inputs));
        const Slot slot = hidden(value->type);
        to.push_back(store(slot, std::move(value), function.pos));
        probe(pos, 0, slot);
        return slot;
    }

    void lowerBox(const FbdWire& wire, SourcePos pos, Statements& to) {
        const Slot slot = lowerFunction(wire.function, pos, to);
        wires_[toUpper(wire.name)] = slot;
    }

    void lowerBox(const FbdBlock& block, SourcePos pos, Statements& to) {
        const std::string prefix = block.instance + ".";
        for (const FbdPin& pin : block.pins) {
            to.push_back(assign(prefix + pin.name, inputOf(pin.input), pin.pos));
        }
        to.push_back(runBlock(block.instance, pos));
        int number = 0;
        for (const Pin& output : findStandardFunctionBlock(block.type)->outputs) {
            probe(pos, number++, find(prefix + std::string(output.name)));
        }
    }

    void lowerBox(const FbdOutput& output, SourcePos pos, Statements& to) {
        if (const auto* function = std::get_if<FbdFunction>(&output.source)) {
            const Slot slot = lowerFunction(*function, pos, to);
            for (const Reference& target : output.targets) {
                to.push_back(assign(target.name, known(load(slot)), target.pos));
            }
            return;
        }
        for (const Reference& target : output.targets) {
            to.push_back(
                assign(target.name, inputOf(std::get<FbdInput>(output.source)), target.pos));
        }
    }

    // ----- Structured Text

    void lower(const StBody& body, Statements& to) { lower(body.statements, to); }

    void lower(const StStatements& statements, Statements& to) {
        for (const auto& statement : statements) {
            std::visit([&](const auto& node) { lowerSt(node, statement->pos, to); },
                       statement->node);
        }
    }

    Statements nested(const StStatements& statements) {
        Statements result;
        lower(statements, result);
        return result;
    }

    Operand valueOf(const StExpression& expression) {
        if (const auto* value = std::get_if<Value>(&expression.node)) return operandOf(*value);
        if (const auto* negation = std::get_if<StNegation>(&expression.node)) {
            Operand operand = valueOf(*negation->operand);
            if (negation->kind == StNegation::Kind::Not) {
                return known(inverse(std::move(operand.expression)));
            }
            if (operand.isNumber()) {
                std::string& text = operand.value.constant->text;
                if (text[0] == '-') text.erase(0, 1);
                else text.insert(0, "-");
                operand.value.type = typeOfNumber(text);
                return operand;
            }
            const ElementaryType type = operand.expression->type;
            return known(operation(Op::Negate, type, std::move(operand.expression)));
        }
        if (const auto* function = std::get_if<StFunctionCall>(&expression.node)) {
            std::vector<Operand> inputs;
            for (const StExpressionPtr& argument : function->arguments) {
                inputs.push_back(valueOf(*argument));
            }
            return known(call(function->name, std::move(inputs)));
        }
        static const std::map<std::string, std::string> functions = {
            {"+", "ADD"}, {"-", "SUB"}, {"*", "MUL"}, {"/", "DIV"}, {"MOD", "MOD"},
            {"<", "LT"},  {"<=", "LE"}, {">", "GT"},  {">=", "GE"}, {"=", "EQ"},
            {"<>", "NE"}, {"AND", "AND"}, {"OR", "OR"}, {"XOR", "XOR"}};
        const auto& operation = std::get<StOperation>(expression.node);
        Operand left = valueOf(*operation.first);
        for (const StOperationStep& step : operation.steps) {
            Operand right = valueOf(*step.operand);
            const bool isArithmetic = step.op == "+" || step.op == "-" || step.op == "*" ||
                                      step.op == "/" || step.op == "MOD";
            if (isArithmetic && left.isNumber() && right.isNumber()) {
                std::string& text = left.value.constant->text;
                text = foldConstants(step.op, text, right.value.constant->text).text;
                left.value.type = typeOfNumber(text);
                continue;
            }
            std::vector<Operand> inputs;
            inputs.push_back(std::move(left));
            inputs.push_back(std::move(right));
            left = known(call(functions.at(step.op), std::move(inputs)));
        }
        return left;
    }

    NodePtr boolOf(const StExpression& expression) {
        return as(valueOf(expression), ElementaryType::Bool);
    }

    void lowerSt(const StAssignment& node, SourcePos pos, Statements& to) {
        to.push_back(assign(node.target.name, valueOf(*node.value), pos));
    }

    void lowerSt(const StBlockCall& node, SourcePos pos, Statements& to) {
        for (const StParameter& parameter : node.parameters) {
            to.push_back(
                assign(node.instance + "." + parameter.name, valueOf(*parameter.value), pos));
        }
        to.push_back(runBlock(node.instance, pos));
    }

    static Statement choose(Statements choices, Statements otherwise, SourcePos pos) {
        if (!otherwise.empty()) choices.push_back(when(truth(true), std::move(otherwise), pos));
        Statement statement;
        statement.kind = Statement::Kind::Choose;
        statement.pos = pos;
        statement.body = std::move(choices);
        return statement;
    }

    void lowerSt(const StIf& node, SourcePos pos, Statements& to) {
        Statements choices;
        for (const auto& branch : node.branches) {
            choices.push_back(when(boolOf(*branch.condition), nested(branch.statements),
                                   branch.condition->pos));
        }
        to.push_back(choose(std::move(choices), nested(node.otherwise), pos));
    }

    void lowerSt(const StCase& node, SourcePos pos, Statements& to) {
        Operand value = valueOf(*node.selector);
        const ElementaryType type = value.isNumber() ? ElementaryType::Lint : value.value.type;
        const Slot selector = hidden(type);
        to.push_back(store(selector, as(std::move(value), type), pos));

        const auto compare = [&](Op op, const NumberLiteral& label) {
            return operation(op, ElementaryType::Bool, load(selector),
                             constant(type, cellOf(label, type)));
        };
        Statements choices;
        for (const auto& branch : node.branches) {
            NodePtr matches;
            for (const StCase::Label& label : branch.labels) {
                NodePtr one = label.low.text == label.high.text
                                  ? compare(Op::Equal, label.low)
                                  : both(compare(Op::GreaterEqual, label.low),
                                         compare(Op::LessEqual, label.high));
                matches = matches ? either(std::move(matches), std::move(one)) : std::move(one);
            }
            if (matches) {
                choices.push_back(when(std::move(matches), nested(branch.statements), pos));
            }
        }
        to.push_back(choose(std::move(choices), nested(node.otherwise), pos));
    }

    void lowerSt(const StFor& node, SourcePos pos, Statements& to) {
        Statement statement;
        statement.kind = Statement::Kind::For;
        statement.pos = pos;
        statement.slot = find(node.variable.name);
        const ElementaryType type = at(statement.slot).type;
        statement.value = as(valueOf(*node.from), type);
        statement.limit = as(valueOf(*node.to), type);
        if (node.by) {
            // The checks have made sure that this is a constant other than 0.
            statement.step = cellOf(*valueOf(*node.by).value.constant, ElementaryType::Lint).whole;
        }
        statement.body = nested(node.statements);
        to.push_back(std::move(statement));
    }

    void lowerSt(const StWhile& node, SourcePos pos, Statements& to) {
        Statement statement = when(boolOf(*node.condition), nested(node.statements), pos);
        statement.kind = Statement::Kind::While;
        to.push_back(std::move(statement));
    }

    void lowerSt(const StRepeat& node, SourcePos pos, Statements& to) {
        Statement statement = when(boolOf(*node.until), nested(node.statements), pos);
        statement.kind = Statement::Kind::Repeat;
        to.push_back(std::move(statement));
    }

    void lowerSt(const StExit&, SourcePos pos, Statements& to) {
        to.emplace_back();
        to.back().kind = Statement::Kind::Exit;
        to.back().pos = pos;
    }

    void lowerSt(const StContinue&, SourcePos pos, Statements& to) {
        to.emplace_back();
        to.back().kind = Statement::Kind::Continue;
        to.back().pos = pos;
    }

    // ----- Sequential Function Chart (spec/sequential-function-chart.md section 6)

    struct Step {
        const SfcStep* source;
        Slot active;    // Name.X
        Slot time;      // Name.T
        Slot leaving;   // These two last for one scan.
        Slot entering;
    };

    struct Action {
        int routine;
        Slot hasRun;  // In this part of the scan, because another step asked for it too.
    };

    struct Chart {
        std::vector<Step> steps;
        std::map<std::string, std::size_t> stepIndex;
        std::map<std::string, Action> actions;
        SourcePos pos;
    };

    void lower(const SfcBody& body, Statements& to) {
        Chart chart;
        chart.pos = body.pos;
        const SourcePos pos = body.pos;
        for (const SfcStep& step : body.steps) {
            chart.stepIndex[toUpper(step.name)] = chart.steps.size();
            chart.steps.push_back({&step, find(step.name + ".X"), find(step.name + ".T"), hidden(),
                                   hidden()});
        }
        for (const SfcAction& action : body.actions) {
            Statements logic;
            std::visit([&](const auto& node) { lower(node, logic); }, action.logic);
            chart.actions[toUpper(action.name)] = {static_cast<int>(module_.routines.size()),
                                                   hidden()};
            module_.routines.push_back(std::move(logic));
        }

        const Slot started = hidden();
        const Slot wasReset = hidden();
        const auto condition = [&](const std::unique_ptr<Expression>& source) {
            const Slot slot = hidden();
            if (source) to.push_back(store(slot, conditionOf(*source), source->pos));
            return slot;
        };
        const Slot reset = condition(body.reset);
        const Slot clear = condition(body.clear);
        const Slot hold = condition(body.hold);
        // The drawing shows which of them is keeping the chart from moving.
        probe(pos, 0, reset);
        probe(pos, 1, clear);
        probe(pos, 2, hold);
        const Slot isResetting = hidden();
        to.push_back(store(isResetting, either(load(reset), load(clear)), pos));
        const Slot isRunning = hidden();
        to.push_back(store(isRunning,
                           both(load(started),
                                inverse(either(load(isResetting), load(hold)))),
                           pos));

        // The time of a step stands still while the chart is held.
        for (const Step& step : chart.steps) {
            to.push_back(store(step.leaving, truth(false), pos));
            to.push_back(store(step.entering, truth(false), pos));
            to.push_back(when(both(either(load(isRunning), load(isResetting)), load(step.active)),
                              list(addTime(step, pos)), pos));
        }
        // All of them, before anything changes. The drawing shows them too.
        std::vector<Slot> conditions;
        for (const SfcTransition& transition : body.transitions) {
            conditions.push_back(hidden());
            to.push_back(store(conditions.back(), conditionOf(*transition.condition),
                               transition.pos));
            probe(transition.pos, 0, conditions.back());
        }

        // RESET or CLEAR: back to the start, once, and then stay there.
        const Step& initial = initialStep(chart);
        Statements restart;
        for (const Step& step : chart.steps) {
            restart.push_back(store(step.active, truth(false), pos));
        }
        for (Statement& statement : enter(initial, pos)) restart.push_back(std::move(statement));
        restart.push_back(store(initial.entering, truth(true), pos));
        restart.push_back(store(started, truth(true), pos));

        Statements resetting;
        resetting.push_back(when(either(inverse(load(wasReset)), inverse(load(started))),
                                 std::move(restart), pos));
        resetting.push_back(store(wasReset, truth(true), pos));
        Statements clearing;
        for (Slot slot : latched(chart)) clearing.push_back(store(slot, truth(false), pos));
        resetting.push_back(when(load(clear), std::move(clearing), pos));
        addOutputs(chart, resetting);
        addActions(chart, resetting);

        // Otherwise, unless it is held, move on.
        Statements moving;
        Statements begin = enter(initial, pos);
        begin.push_back(store(initial.entering, truth(true), pos));
        begin.push_back(store(started, truth(true), pos));
        Statements advance;
        addTransitions(body, chart, conditions, advance);
        moving.push_back(when(load(started), std::move(advance), pos, std::move(begin)));
        addOutputs(chart, moving);
        addActions(chart, moving);

        Statements holding;
        for (Slot slot : plainOutputs(chart)) holding.push_back(store(slot, truth(false), pos));

        Statements normal;
        normal.push_back(store(wasReset, truth(false), pos));
        normal.push_back(when(load(hold), std::move(holding), pos, std::move(moving)));
        to.push_back(when(load(isResetting), std::move(resetting), pos, std::move(normal)));
    }

    Statement addTime(const Step& step, SourcePos pos) {
        return store(step.time,
                     operation(Op::Add, ElementaryType::Time, load(step.time),
                               load(module_.elapsed)),
                     pos);
    }

    static const Step& initialStep(const Chart& chart) {
        for (const Step& step : chart.steps) {
            if (step.source->initial) return step;
        }
        return chart.steps.front();
    }

    Statements enter(const Step& step, SourcePos pos) {
        Statements statements;
        statements.push_back(store(step.active, truth(true), pos));
        statements.push_back(store(step.time, constant(ElementaryType::Time, {}), pos));
        return statements;
    }

    void addTransitions(const SfcBody& body, const Chart& chart,
                        const std::vector<Slot>& conditions, Statements& to) {
        const auto find = [&chart](const Reference& name) -> const Step& {
            return chart.steps[chart.stepIndex.at(toUpper(name.name))];
        };
        for (std::size_t i = 0; i < body.transitions.size(); ++i) {
            const SfcTransition& transition = body.transitions[i];
            NodePtr fires = load(conditions[i]);
            Statements marks;
            for (const Reference& from : transition.from) {
                const Step& step = find(from);
                fires = both(std::move(fires),
                             both(load(step.active), inverse(load(step.leaving))));
                marks.push_back(store(step.leaving, truth(true), transition.pos));
            }
            for (const Reference& target : transition.to) {
                marks.push_back(store(find(target).entering, truth(true), transition.pos));
            }
            to.push_back(when(std::move(fires), std::move(marks), transition.pos));
        }
        addRuns(chart, SfcRun::When::Exit, to);
        for (const Step& step : chart.steps) {
            to.push_back(when(load(step.leaving), list(store(step.active, truth(false), chart.pos)),
                              chart.pos));
        }
        for (const Step& step : chart.steps) {
            to.push_back(when(load(step.entering), enter(step, chart.pos), chart.pos));
        }
    }

    std::vector<Slot> plainOutputs(const Chart& chart) { return drivenBy(chart, Coil::Kind::Normal); }
    std::vector<Slot> latched(const Chart& chart) { return drivenBy(chart, Coil::Kind::Set); }

    // Each variable once, in the order that they first appear.
    std::vector<Slot> drivenBy(const Chart& chart, Coil::Kind kind) {
        std::vector<Slot> slots;
        std::set<Slot> seen;
        for (const Step& step : chart.steps) {
            for (const auto& item : step.source->items) {
                const auto* coil = std::get_if<Coil>(&item);
                if (coil == nullptr || coil->kind != kind) continue;
                const Slot slot = find(coil->variable.name);
                if (seen.insert(slot).second) slots.push_back(slot);
            }
        }
        return slots;
    }

    void addOutputs(const Chart& chart, Statements& to) {
        for (Slot slot : plainOutputs(chart)) {
            NodePtr isOn;
            for (const Step& step : chart.steps) {
                for (const auto& item : step.source->items) {
                    const auto* coil = std::get_if<Coil>(&item);
                    if (coil == nullptr || coil->kind != Coil::Kind::Normal ||
                        find(coil->variable.name) != slot) {
                        continue;
                    }
                    isOn = isOn ? either(std::move(isOn), load(step.active)) : load(step.active);
                    break;
                }
            }
            to.push_back(store(slot, std::move(isOn), chart.pos));
        }
        for (const Step& step : chart.steps) {
            for (const auto& item : step.source->items) {
                const auto* coil = std::get_if<Coil>(&item);
                if (coil == nullptr || coil->kind == Coil::Kind::Normal) continue;
                const bool value = coil->kind == Coil::Kind::Set;
                const SourcePos pos = coil->variable.pos;
                to.push_back(when(load(step.active),
                                  list(store(find(coil->variable.name), truth(value), pos)), pos));
            }
        }
    }

    void addActions(const Chart& chart, Statements& to) {
        addRuns(chart, SfcRun::When::Entry, to);
        addRuns(chart, SfcRun::When::WhileActive, to);
    }

    // An action that several steps ask for runs once.
    void addRuns(const Chart& chart, SfcRun::When moment, Statements& to) {
        Statements resets;
        Statements runs;
        std::set<Slot> isReset;
        for (const Step& step : chart.steps) {
            for (const auto& item : step.source->items) {
                const auto* run = std::get_if<SfcRun>(&item);
                if (run == nullptr || run->when != moment) continue;
                const Action& action = chart.actions.at(toUpper(run->action.name));
                const SourcePos pos = run->action.pos;
                if (isReset.insert(action.hasRun).second) {
                    resets.push_back(store(action.hasRun, truth(false), pos));
                }
                const Slot when_ = moment == SfcRun::When::Entry  ? step.entering
                                   : moment == SfcRun::When::Exit ? step.leaving
                                                                  : step.active;
                Statements body;
                body.push_back(store(action.hasRun, truth(true), pos));
                body.emplace_back();
                body.back().kind = Statement::Kind::Routine;
                body.back().pos = pos;
                body.back().index = action.routine;
                runs.push_back(when(both(load(when_), inverse(load(action.hasRun))),
                                    std::move(body), pos));
            }
        }
        for (Statement& statement : resets) to.push_back(std::move(statement));
        for (Statement& statement : runs) to.push_back(std::move(statement));
    }

    const Program& source_;
    ir::Module& module_;
    int index_;
    std::map<std::string, Slot> slots_;  // Of variables and members, by upper-case name.
    std::map<std::string, Slot> wires_;  // Of the current FBD network.
    std::map<std::string, int> blocks_;  // Instances.
};

}  // namespace

void lowerProgram(const Program& program, ir::Module& module) { Lowering(program, module).run(); }

}  // namespace atropos
