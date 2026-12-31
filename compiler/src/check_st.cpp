// Structured Text checks (spec/structured-text.md).
#include <cstdlib>
#include <limits>
#include <set>
#include <sstream>

#include "semantics.h"
#include "text.h"

namespace atropos {

namespace {

// Works out whole-number arithmetic on constants. Returns false if it does not fit.
bool foldWhole(const std::string& op, long long a, long long b, long long& result) {
    if (op == "+") return !__builtin_add_overflow(a, b, &result);
    if (op == "-") return !__builtin_sub_overflow(a, b, &result);
    if (op == "*") return !__builtin_mul_overflow(a, b, &result);
    if (b == 0 || (a == std::numeric_limits<long long>::min() && b == -1)) return false;
    result = op == "/" ? a / b : a % b;
    return true;
}

double toDouble(const std::string& text) {
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());
    double value = 0;
    stream >> value;
    return value;
}

class StChecker {
public:
    explicit StChecker(Semantics& semantics)
        : semantics_(semantics), diagnostics_(semantics.diagnostics) {}

    void check(const StStatements& statements) {
        for (const auto& statement : statements) {
            pos_ = statement->pos;
            std::visit(*this, statement->node);
        }
    }

    // One overload for each kind of statement; std::visit picks the right one.

    void operator()(const StAssignment& assignment) {
        const TypedValue value = typeOf(*assignment.value);
        if (!semantics_.requireWritable(assignment.target)) return;
        const std::string key = toUpper(assignment.target.name);
        if (loopVariables_.count(key) != 0) {
            diagnostics_.error(assignment.target.pos, "ATP0418",
                               "'" + assignment.target.name +
                                   "' is the variable of a FOR loop and cannot be assigned "
                                   "inside it");
        }
        semantics_.noteWrite(assignment.target, Semantics::Write::Other);
        semantics_.checkStore(value, semantics_.symbols.resolve(assignment.target).elementary,
                              "'" + assignment.target.name + "'");
    }

    void operator()(const StBlockCall& call) {
        const SourcePos pos = pos_;
        const Type type = semantics_.symbols.resolve(Reference{call.instance, pos});
        if (!type.isBlock()) {
            for (const StParameter& parameter : call.parameters) typeOf(*parameter.value);
            if (type.isUnknown()) return;
            diagnostics_.error(pos, "ATP0407",
                               "'" + call.instance + "' is " + withArticle(nameOf(type)) +
                                   ", not a function block, so it cannot be called");
            return;
        }
        semantics_.checkInstance(call.instance, pos, *type.block);
        const bool isTimer =
            type.block->type == "TON" || type.block->type == "TOF" || type.block->type == "TP";
        if (isTimer && depth_ > 0) {
            diagnostics_.warning(pos, "ATP0412",
                                 "timer '" + call.instance +
                                     "' is called inside a conditional block, so it stops timing "
                                     "on scans that skip it");
        }
        std::set<std::string> assigned;
        for (const StParameter& parameter : call.parameters) {
            const TypedValue value = typeOf(*parameter.value);
            const Pin* pin =
                semantics_.findInput(*type.block, parameter.name, parameter.pos, true);
            if (pin == nullptr) continue;
            if (!assigned.insert(parameter.name).second) {
                diagnostics_.error(parameter.pos, "ATP0301",
                                   "input " + parameter.name + " is assigned more than once");
                continue;
            }
            semantics_.checkStore(value, pin->type, "input " + parameter.name);
        }
    }

    void operator()(const StIf& statement) {
        for (const StIf::Branch& branch : statement.branches) {
            requireBool(branch.condition, "a condition");
            checkNested(branch.statements);
        }
        checkNested(statement.otherwise);
    }

    void operator()(const StCase& statement) {
        TypedValue selector;
        if (statement.selector) selector = typeOf(*statement.selector);
        if (selector.isKnown && !isInteger(selector.type)) {
            diagnostics_.error(selector.pos, "ATP0404",
                               "CASE needs a whole number, but " + selector.description + " is " +
                                   withArticle(std::string(nameOf(selector.type))));
            selector.isKnown = false;
        }
        struct Range {
            long long low;
            long long high;
            int line;
        };
        std::vector<Range> used;
        for (const StCase::Branch& branch : statement.branches) {
            for (const StCase::Label& label : branch.labels) {
                if (!checkLabel(label.low, selector) || !checkLabel(label.high, selector)) continue;
                const Range range{std::strtoll(label.low.text.c_str(), nullptr, 10),
                                  std::strtoll(label.high.text.c_str(), nullptr, 10),
                                  label.low.pos.line};
                if (range.low > range.high) {
                    diagnostics_.error(label.low.pos, "ATP0419",
                                       "the range " + label.low.text + ".." + label.high.text +
                                           " is backwards");
                    continue;
                }
                for (const Range& other : used) {
                    if (range.low > other.high || other.low > range.high) continue;
                    diagnostics_.error(label.low.pos, "ATP0419",
                                       "this label repeats a value from line " +
                                           std::to_string(other.line));
                    break;
                }
                used.push_back(range);
            }
            checkNested(branch.statements);
        }
        checkNested(statement.otherwise);
    }

    void operator()(const StFor& loop) {
        const std::string key = toUpper(loop.variable.name);
        std::vector<TypedValue> values;
        for (const StExpressionPtr* value : {&loop.from, &loop.to, &loop.by}) {
            values.push_back(*value ? typeOf(**value) : TypedValue{});
        }
        if (loop.from && semantics_.requireWritable(loop.variable)) {
            const Type type = semantics_.symbols.resolve(loop.variable);
            if (!isInteger(type.elementary)) {
                diagnostics_.error(loop.variable.pos, "ATP0404",
                                   "a loop variable must be a whole number, but '" +
                                       loop.variable.name + "' is " + withArticle(nameOf(type)));
            } else {
                for (const TypedValue& value : values) {
                    semantics_.checkStore(value, type.elementary, "'" + loop.variable.name + "'");
                }
            }
        }
        if (loop.by && values[2].isKnown) {
            const bool isZero =
                values[2].constant &&
                values[2].constant->text.find_first_not_of("-0.") == std::string::npos;
            if (!values[2].constant || isZero) {
                diagnostics_.error(values[2].pos, "ATP0418",
                                   "BY must be a constant other than 0");
            }
        }
        const bool isNew = !key.empty() && loopVariables_.insert(key).second;
        if (!isNew && !key.empty()) {
            diagnostics_.error(loop.variable.pos, "ATP0418",
                               "'" + loop.variable.name + "' is already used by an outer loop");
        }
        ++loopDepth_;
        checkNested(loop.statements);
        --loopDepth_;
        if (isNew) loopVariables_.erase(key);
    }

    void operator()(const StWhile& loop) {
        requireBool(loop.condition, "a condition");
        ++loopDepth_;
        checkNested(loop.statements);
        --loopDepth_;
    }

    void operator()(const StRepeat& loop) {
        ++loopDepth_;
        checkNested(loop.statements);
        --loopDepth_;
        requireBool(loop.until, "a condition");
    }

    void operator()(const StExit&) { requireLoop("EXIT"); }
    void operator()(const StContinue&) { requireLoop("CONTINUE"); }

private:
    void checkNested(const StStatements& statements) {
        ++depth_;
        check(statements);
        --depth_;
    }

    void requireLoop(const std::string& word) {
        if (loopDepth_ == 0) {
            diagnostics_.error(pos_, "ATP0420", word + " can only be used inside a loop");
        }
    }

    void requireBool(const StExpressionPtr& expression, const std::string& use) {
        if (expression) requireBool(typeOf(*expression), use);
    }

    void requireBool(const TypedValue& value, const std::string& use) {
        if (!value.isKnown || value.type == ElementaryType::Bool) return;
        diagnostics_.error(value.pos, "ATP0403",
                           use + " needs a BOOL, but " + value.description + " is " +
                               withArticle(std::string(nameOf(value.type))));
    }

    // Returns false, after reporting it, if the label cannot match the selector.
    bool checkLabel(const NumberLiteral& label, const TypedValue& selector) {
        const ElementaryType type =
            selector.isKnown && !selector.constant ? selector.type : ElementaryType::Lint;
        const LiteralProblem problem = checkLiteral(Value(label), type);
        if (problem.id.empty()) return true;
        diagnostics_.error(label.pos, problem.id, problem.message);
        return false;
    }

    TypedValue typeOf(const StExpression& expression) {
        TypedValue value;
        if (const auto* literal = std::get_if<Value>(&expression.node)) {
            value = semantics_.read(*literal);
        } else if (const auto* negation = std::get_if<StNegation>(&expression.node)) {
            value = typeOfNegation(*negation);
        } else if (const auto* operation = std::get_if<StOperation>(&expression.node)) {
            value = typeOfOperation(*operation);
        } else {
            const auto& call = std::get<StFunctionCall>(expression.node);
            std::vector<TypedValue> arguments;
            for (const StExpressionPtr& argument : call.arguments) {
                arguments.push_back(typeOf(*argument));
            }
            std::vector<Problem> problems;
            value = callFunction(call.name, expression.pos, arguments, false, problems);
            semantics_.report(problems);
        }
        value.pos = expression.pos;
        return value;
    }

    TypedValue typeOfNegation(const StNegation& negation) {
        TypedValue value = typeOf(*negation.operand);
        if (!value.isKnown) return value;
        if (negation.kind == StNegation::Kind::Not) {
            requireBool(value, "NOT");
            value.type = ElementaryType::Bool;
            value.constant.reset();
        } else if (value.constant) {
            std::string& text = value.constant->text;
            if (text[0] == '-') text.erase(0, 1);
            else text.insert(0, "-");
            value.type = typeOfNumber(text);
            value.description = text;
            return value;
        } else if (!isNumber(value.type) && value.type != ElementaryType::Time) {
            diagnostics_.error(value.pos, "ATP0404",
                               "'-' needs a number, but " + value.description + " is " +
                                   withArticle(std::string(nameOf(value.type))));
            return {};
        }
        value.description = "this value";
        return value;
    }

    TypedValue typeOfOperation(const StOperation& operation) {
        TypedValue left = typeOf(*operation.first);
        for (const StOperationStep& step : operation.steps) {
            const SourcePos start = left.pos;
            left = combine(left, step, typeOf(*step.operand));
            left.pos = start;
            if (left.isKnown && !left.constant) left.description = "this value";
        }
        return left;
    }

    TypedValue combine(const TypedValue& left, const StOperationStep& step,
                       const TypedValue& right) {
        const std::string& op = step.op;
        if (op == "AND" || op == "OR" || op == "XOR") {
            requireBool(left, op);
            requireBool(right, op);
            TypedValue result;
            result.isKnown = true;
            return result;
        }
        if (left.constant && right.constant && isArithmetic(op)) return fold(left, step, right);

        static const std::map<std::string, std::string> functions = {
            {"+", "ADD"}, {"-", "SUB"}, {"*", "MUL"}, {"/", "DIV"},  {"MOD", "MOD"}, {"<", "LT"},
            {"<=", "LE"}, {">", "GT"},  {">=", "GE"}, {"=", "EQ"}, {"<>", "NE"},
        };
        std::vector<Problem> problems;
        TypedValue result =
            callFunction(functions.at(op), step.pos, {left, right}, true, problems);
        // Name the operator that was written, not the box it is equal to.
        for (Problem& problem : problems) {
            const std::string& name = functions.at(op);
            if (problem.message.compare(0, name.size() + 1, name + " ") == 0 && op != "MOD") {
                problem.message.replace(0, name.size(), "'" + op + "'");
            }
        }
        semantics_.report(problems);
        return result;
    }

    static bool isArithmetic(const std::string& op) {
        return op == "+" || op == "-" || op == "*" || op == "/" || op == "MOD";
    }

    // Arithmetic on constants alone gives a constant.
    TypedValue fold(const TypedValue& left, const StOperationStep& step, const TypedValue& right) {
        const std::string& a = left.constant->text;
        const std::string& b = right.constant->text;
        const std::string& op = step.op;
        std::string text;
        if (isWholeNumber(a) && isWholeNumber(b)) {
            if ((op == "/" || op == "MOD") && b.find_first_not_of("-0") == std::string::npos) {
                diagnostics_.error(right.pos, "ATP0417", "division by zero");
                return {};
            }
            long long result = 0;
            const bool fits = checkLiteral(Value(*left.constant), ElementaryType::Lint).id.empty() &&
                              checkLiteral(Value(*right.constant), ElementaryType::Lint).id.empty();
            if (!fits || !foldWhole(op, std::strtoll(a.c_str(), nullptr, 10),
                                    std::strtoll(b.c_str(), nullptr, 10), result)) {
                diagnostics_.error(step.pos, "ATP0405", "the result of this constant is too large");
                return {};
            }
            text = std::to_string(result);
        } else {
            if (op == "MOD") {
                diagnostics_.error(step.pos, "ATP0404", "MOD needs whole numbers");
                return {};
            }
            const double x = toDouble(a);
            const double y = toDouble(b);
            const double result = op == "+" ? x + y : op == "-" ? x - y : op == "*" ? x * y : x / y;
            std::ostringstream stream;
            stream.imbue(std::locale::classic());
            stream.precision(std::numeric_limits<double>::max_digits10);
            stream << result;
            text = stream.str();
            if (text.find_first_not_of("0123456789-+.eE") != std::string::npos) {
                diagnostics_.error(step.pos, "ATP0405", "the result of this constant is not a number");
                return {};
            }
            if (isWholeNumber(text)) text += ".0";
        }
        TypedValue value = left;
        value.constant->text = text;
        value.type = typeOfNumber(text);
        value.description = text;
        return value;
    }

    Semantics& semantics_;
    Diagnostics& diagnostics_;
    SourcePos pos_;       // Of the current statement.
    int depth_ = 0;       // IF, CASE, and loops around it.
    int loopDepth_ = 0;
    std::set<std::string> loopVariables_;  // Upper case.
};

}  // namespace

void checkStructuredText(const StBody& body, Semantics& semantics) {
    StChecker(semantics).check(body.statements);
}

}  // namespace atropos
