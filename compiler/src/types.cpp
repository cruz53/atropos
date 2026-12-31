#include "types.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <locale>
#include <sstream>

#include "text.h"

namespace atropos {

namespace {

enum class Family { Bool, Signed, Unsigned, Real, Time };

struct TypeInfo {
    ElementaryType type;
    std::string_view name;
    Family family;
    // Binary digits of an exactly held whole number, not counting the sign.
    int digits;
};

constexpr TypeInfo kTypes[] = {
    {ElementaryType::Bool, "BOOL", Family::Bool, 1},
    {ElementaryType::Sint, "SINT", Family::Signed, 7},
    {ElementaryType::Int, "INT", Family::Signed, 15},
    {ElementaryType::Dint, "DINT", Family::Signed, 31},
    {ElementaryType::Lint, "LINT", Family::Signed, 63},
    {ElementaryType::Usint, "USINT", Family::Unsigned, 8},
    {ElementaryType::Uint, "UINT", Family::Unsigned, 16},
    {ElementaryType::Udint, "UDINT", Family::Unsigned, 32},
    {ElementaryType::Ulint, "ULINT", Family::Unsigned, 64},
    {ElementaryType::Real, "REAL", Family::Real, 24},
    {ElementaryType::Lreal, "LREAL", Family::Real, 53},
    {ElementaryType::Time, "TIME", Family::Time, 63},
};

const TypeInfo& infoOf(ElementaryType type) {
    for (const TypeInfo& info : kTypes) {
        if (info.type == type) return info;
    }
    return kTypes[0];  // Not reached: the table lists every type.
}

bool wholeNumberFits(const std::string& text, const TypeInfo& info) {
    const bool negative = text[0] == '-';
    std::uint64_t magnitude = 0;
    for (char c : negative ? text.substr(1) : text) {
        const auto digit = static_cast<std::uint64_t>(c - '0');
        if (magnitude > (std::numeric_limits<std::uint64_t>::max() - digit) / 10) return false;
        magnitude = magnitude * 10 + digit;
    }
    const std::uint64_t max = std::numeric_limits<std::uint64_t>::max() >> (64 - info.digits);
    if (!negative) return magnitude <= max;
    if (info.family == Family::Unsigned) return magnitude == 0;
    return magnitude <= max + 1;  // Two's complement reaches one further below zero.
}

bool realNumberFits(const std::string& text, ElementaryType type) {
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());  // Always '.', whatever the PC's region.
    double value = 0;
    stream >> value;
    if (stream.fail()) return std::abs(value) < 1;  // Too large fails; too small is zero.
    const double max = type == ElementaryType::Real ? std::numeric_limits<float>::max()
                                                    : std::numeric_limits<double>::max();
    return std::abs(value) <= max;
}

}  // namespace

bool findElementaryType(std::string_view name, ElementaryType& result) {
    for (const TypeInfo& info : kTypes) {
        if (sameName(info.name, name)) {
            result = info.type;
            return true;
        }
    }
    return false;
}

std::string_view nameOf(ElementaryType type) { return infoOf(type).name; }

bool convertsTo(ElementaryType from, ElementaryType to) {
    if (from == to) return true;
    const TypeInfo& a = infoOf(from);
    const TypeInfo& b = infoOf(to);
    const bool aIsNumber = a.family != Family::Bool && a.family != Family::Time;
    const bool bIsNumber = b.family != Family::Bool && b.family != Family::Time;
    if (!aIsNumber || !bIsNumber || a.digits > b.digits) return false;
    // A real never becomes an integer, and a signed value never becomes unsigned.
    if (a.family == Family::Real) return b.family == Family::Real;
    if (a.family == Family::Signed) return b.family != Family::Unsigned;
    return true;
}

std::optional<ElementaryType> commonType(ElementaryType a, ElementaryType b) {
    if (a == b) return a;
    // Smallest first.
    for (ElementaryType type :
         {ElementaryType::Sint, ElementaryType::Usint, ElementaryType::Int, ElementaryType::Uint,
          ElementaryType::Dint, ElementaryType::Udint, ElementaryType::Lint, ElementaryType::Ulint,
          ElementaryType::Real, ElementaryType::Lreal}) {
        if (convertsTo(a, type) && convertsTo(b, type)) return type;
    }
    return std::nullopt;
}

bool isInteger(ElementaryType type) {
    const Family family = infoOf(type).family;
    return family == Family::Signed || family == Family::Unsigned;
}

bool isReal(ElementaryType type) { return infoOf(type).family == Family::Real; }

bool isNumber(ElementaryType type) { return isInteger(type) || isReal(type); }

bool isWholeNumber(const std::string& text) {
    return text.find_first_of(".eE") == std::string::npos;
}

LiteralProblem checkLiteral(const Value& literal, ElementaryType type) {
    const TypeInfo& info = infoOf(type);
    const std::string typeName(info.name);

    if (const auto* number = std::get_if<NumberLiteral>(&literal)) {
        const std::string& text = number->text;
        if (info.family == Family::Bool) {
            return {"ATP0404", text + " is not a BOOL; write TRUE or FALSE"};
        }
        if (info.family == Family::Time) {
            return {"ATP0404", text + " is not a TIME; write a time like T#3s"};
        }
        if (info.family == Family::Real) {
            if (realNumberFits(text, type)) return {};
            return {"ATP0405", text + " is out of range for " + typeName};
        }
        if (!isWholeNumber(text)) {
            return {"ATP0404", text + " is not a whole number, so it cannot be used as " + typeName};
        }
        if (wholeNumberFits(text, info)) return {};
        return {"ATP0405", text + " is out of range for " + typeName};
    }
    if (const auto* time = std::get_if<TimeLiteral>(&literal)) {
        if (type == ElementaryType::Time) return {};
        return {"ATP0404", time->text + " is a TIME and cannot be used as " + typeName};
    }
    if (type == ElementaryType::Bool) return {};
    return {"ATP0404", "TRUE and FALSE cannot be used as " + typeName};
}

}  // namespace atropos
