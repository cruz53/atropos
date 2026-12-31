#include "functions.h"

#include <cstdlib>
#include <limits>
#include <locale>
#include <map>
#include <set>
#include <sstream>

#include "catalog.h"

namespace atropos {

namespace {

// How many inputs a function takes. max is 0 when there is no limit.
struct Arity {
    std::size_t min;
    std::size_t max;
};

// Functions of both languages.
const std::map<std::string, Arity>& sharedFunctions() {
    static const std::map<std::string, Arity> table = {
        {"ABS", {1, 1}},   {"MIN", {2, 0}},  {"MAX", {2, 0}},  {"LIMIT", {3, 3}}, {"SEL", {3, 3}},
        {"TRUNC", {1, 1}}, {"SQRT", {1, 1}}, {"LN", {1, 1}},   {"LOG", {1, 1}},   {"EXP", {1, 1}},
        {"EXPT", {2, 2}},  {"SIN", {1, 1}},  {"COS", {1, 1}},  {"TAN", {1, 1}},   {"ASIN", {1, 1}},
        {"ACOS", {1, 1}},  {"ATAN", {1, 1}},
    };
    return table;
}

// Boxes that Structured Text writes as operators instead.
const std::map<std::string, Arity>& operatorBoxes() {
    static const std::map<std::string, Arity> table = {
        {"AND", {2, 0}}, {"OR", {2, 0}},  {"XOR", {2, 0}}, {"GT", {2, 2}},  {"GE", {2, 2}},
        {"EQ", {2, 2}},  {"LE", {2, 2}},  {"LT", {2, 2}},  {"NE", {2, 2}},  {"ADD", {2, 0}},
        {"MUL", {2, 0}}, {"SUB", {2, 2}}, {"DIV", {2, 2}}, {"MOD", {2, 2}},
    };
    return table;
}

const std::map<std::string, std::string>& operatorFor() {
    static const std::map<std::string, std::string> table = {
        {"AND", "AND"}, {"OR", "OR"}, {"XOR", "XOR"}, {"GT", ">"},  {"GE", ">="},
        {"EQ", "="},    {"LE", "<="}, {"LT", "<"},    {"NE", "<>"}, {"ADD", "+"},
        {"MUL", "*"},   {"SUB", "-"}, {"DIV", "/"},   {"MOD", "MOD"},
    };
    return table;
}

// INT_TO_REAL and the like: any two numeric types.
bool findConversion(const std::string& name, ElementaryType& from, ElementaryType& to) {
    const std::size_t middle = name.find("_TO_");
    return middle != std::string::npos && findElementaryType(name.substr(0, middle), from) &&
           findElementaryType(name.substr(middle + 4), to) && isNumber(from) && isNumber(to);
}

std::string plural(std::size_t count) {
    return std::to_string(count) + (count == 1 ? " input" : " inputs");
}

TypedValue result(ElementaryType type, SourcePos pos, const std::string& name) {
    TypedValue value;
    value.isKnown = true;
    value.type = type;
    value.pos = pos;
    value.description = "the result of " + name;
    return value;
}

// Reports it if the value cannot be used as this type.
void require(const TypedValue& value, ElementaryType type, const std::string& use,
             std::vector<Problem>& problems) {
    if (!value.isKnown) return;
    if (value.constant) {
        const LiteralProblem problem = checkLiteral(Value(*value.constant), type);
        if (!problem.id.empty()) problems.push_back({value.pos, problem.id, problem.message});
    } else if (!convertsTo(value.type, type)) {
        problems.push_back({value.pos, "ATP0404",
                            use + " needs " + std::string(nameOf(type)) + ", but " +
                                value.description + " is " + std::string(nameOf(value.type))});
    }
}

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

}  // namespace

FoldedConstant foldConstants(const std::string& op, const std::string& a, const std::string& b) {
    if (isWholeNumber(a) && isWholeNumber(b)) {
        if ((op == "/" || op == "MOD") && b.find_first_not_of("-0") == std::string::npos) {
            return {"", "ATP0417", "division by zero"};
        }
        long long result = 0;
        const bool fits = checkLiteral(NumberLiteral{a, {}}, ElementaryType::Lint).id.empty() &&
                          checkLiteral(NumberLiteral{b, {}}, ElementaryType::Lint).id.empty();
        if (!fits || !foldWhole(op, std::strtoll(a.c_str(), nullptr, 10),
                                std::strtoll(b.c_str(), nullptr, 10), result)) {
            return {"", "ATP0405", "the result of this constant is too large"};
        }
        return {std::to_string(result), "", ""};
    }
    if (op == "MOD") return {"", "ATP0404", "MOD needs whole numbers"};
    const double x = toDouble(a);
    const double y = toDouble(b);
    const double result = op == "+" ? x + y : op == "-" ? x - y : op == "*" ? x * y : x / y;
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream.precision(std::numeric_limits<double>::max_digits10);
    stream << result;
    std::string text = stream.str();
    if (text.find_first_not_of("0123456789-+.eE") != std::string::npos) {
        return {"", "ATP0405", "the result of this constant is not a number"};
    }
    if (isWholeNumber(text)) text += ".0";
    return {text, "", ""};
}

ElementaryType typeOfNumber(const std::string& text) {
    const Value literal = NumberLiteral{text, {}};
    if (!isWholeNumber(text)) {
        return checkLiteral(literal, ElementaryType::Real).id.empty() ? ElementaryType::Real
                                                                      : ElementaryType::Lreal;
    }
    for (ElementaryType type : {ElementaryType::Int, ElementaryType::Dint, ElementaryType::Lint}) {
        if (checkLiteral(literal, type).id.empty()) return type;
    }
    return ElementaryType::Ulint;
}

std::optional<ElementaryType> unify(const std::vector<TypedValue>& values, const std::string& use,
                                    std::vector<Problem>& problems) {
    std::optional<ElementaryType> type;
    const TypedValue* first = nullptr;
    for (const TypedValue& value : values) {
        if (!value.isKnown) return std::nullopt;
        if (value.constant) continue;
        if (!type) {
            type = value.type;
            first = &value;
            continue;
        }
        const std::optional<ElementaryType> common = commonType(*type, value.type);
        if (!common) {
            problems.push_back({value.pos, "ATP0404",
                                use + " cannot combine " + first->description + ", which is " +
                                    std::string(nameOf(first->type)) + ", with " +
                                    value.description + ", which is " +
                                    std::string(nameOf(value.type))});
            return std::nullopt;
        }
        type = common;
    }
    if (!type) {
        // Only constants: use the largest of their own types.
        type = values.front().type;
        for (const TypedValue& value : values) {
            const std::optional<ElementaryType> common = commonType(*type, value.type);
            type = common ? *common : ElementaryType::Lreal;
        }
    }
    bool isFine = true;
    for (const TypedValue& value : values) {
        if (!value.constant) continue;
        const LiteralProblem problem = checkLiteral(Value(*value.constant), *type);
        if (problem.id.empty()) continue;
        problems.push_back({value.pos, problem.id, problem.message});
        isFine = false;
    }
    return isFine ? type : std::nullopt;
}

TypedValue callFunction(const std::string& name, SourcePos pos,
                        const std::vector<TypedValue>& inputs, bool isFbd,
                        std::vector<Problem>& problems) {
    ElementaryType from{};
    ElementaryType to{};
    const bool isConversion = findConversion(name, from, to);

    Arity arity{1, 1};
    if (!isConversion) {
        const auto shared = sharedFunctions().find(name);
        const auto box = operatorBoxes().find(name);
        if (shared != sharedFunctions().end()) {
            arity = shared->second;
        } else if (box != operatorBoxes().end() && isFbd) {
            arity = box->second;
        } else if (box != operatorBoxes().end()) {
            problems.push_back({pos, "ATP0414",
                                "Structured Text writes " + name + "(a, b) as a " +
                                    operatorFor().at(name) + " b"});
            return {};
        } else {
            std::string hint;
            if (isFbd && name == "NOT") hint = "; put '!' in front of the input instead";
            if (findStandardFunctionBlock(name) != nullptr) {
                hint = "; it is a function block, which needs a declared instance";
            }
            problems.push_back({pos, "ATP0414", "'" + name + "' is not a standard function" + hint});
            return {};
        }
    }
    if (inputs.size() < arity.min || (arity.max != 0 && inputs.size() > arity.max)) {
        problems.push_back({pos, "ATP0414",
                            name + " takes " + (arity.max == 0 ? "at least " : "") +
                                plural(arity.min) + ", not " + std::to_string(inputs.size())});
        return {};
    }

    if (isConversion) {
        require(inputs[0], from, name, problems);
        return result(to, pos, name);
    }

    if (name == "AND" || name == "OR" || name == "XOR") {
        for (const TypedValue& input : inputs) require(input, ElementaryType::Bool, name, problems);
        return result(ElementaryType::Bool, pos, name);
    }

    static const std::set<std::string> comparisons = {"GT", "GE", "EQ", "LE", "LT", "NE"};
    if (comparisons.count(name) != 0) {
        const std::optional<ElementaryType> type = unify(inputs, name, problems);
        if (type == ElementaryType::Bool && name != "EQ" && name != "NE") {
            problems.push_back({pos, "ATP0404", name + " cannot compare two BOOL values"});
        }
        return result(ElementaryType::Bool, pos, name);
    }

    if (name == "SEL") {
        require(inputs[0], ElementaryType::Bool, "the first input of SEL", problems);
        const std::optional<ElementaryType> type = unify({inputs[1], inputs[2]}, name, problems);
        return type ? result(*type, pos, name) : TypedValue{};
    }

    static const std::set<std::string> realFunctions = {"SQRT", "LN",  "LOG",  "EXP",  "EXPT", "SIN",
                                                        "COS",  "TAN", "ASIN", "ACOS", "ATAN"};
    if (realFunctions.count(name) != 0) {
        ElementaryType type = ElementaryType::Real;
        for (const TypedValue& input : inputs) {
            const bool needsLreal =
                input.isKnown && isNumber(input.type) && !input.constant && !convertsTo(input.type, ElementaryType::Real);
            if (needsLreal) type = ElementaryType::Lreal;
        }
        const std::size_t before = problems.size();
        for (const TypedValue& input : inputs) require(input, type, name, problems);
        return problems.size() == before ? result(type, pos, name) : TypedValue{};
    }

    if (name == "TRUNC") {
        require(inputs[0], ElementaryType::Lreal, name, problems);
        return result(ElementaryType::Dint, pos, name);
    }

    // What is left works on numbers and gives a number: ABS, MIN, MAX, LIMIT, and the
    // arithmetic boxes. MIN, MAX, LIMIT, ADD, and SUB also work on times.
    const std::optional<ElementaryType> type = unify(inputs, name, problems);
    if (!type) return {};
    static const std::set<std::string> timeFunctions = {"MIN", "MAX", "LIMIT", "ADD", "SUB"};
    const bool isTime = *type == ElementaryType::Time && timeFunctions.count(name) != 0;
    if (!isTime && !isNumber(*type)) {
        problems.push_back(
            {pos, "ATP0404", name + " cannot be used with " + std::string(nameOf(*type))});
        return {};
    }
    if (name == "MOD" && !isInteger(*type)) {
        problems.push_back({pos, "ATP0404", "MOD needs whole numbers"});
        return {};
    }
    if ((name == "DIV" || name == "MOD") && isInteger(*type) && inputs[1].constant &&
        inputs[1].constant->text.find_first_not_of("-0") == std::string::npos) {
        problems.push_back({inputs[1].pos, "ATP0417", "division by zero"});
    }
    TypedValue value = result(*type, pos, name);
    value.mayOverflow =
        isInteger(*type) && (name == "ADD" || name == "SUB" || name == "MUL");
    return value;
}

std::vector<std::string> inputLabels(const std::string& name) {
    if (name == "LIMIT") return {"MN", "IN", "MX"};
    if (name == "SEL") return {"G", "IN0", "IN1"};
    return {};
}

}  // namespace atropos
