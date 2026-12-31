// Elementary data types (spec/type-system.md section 2).
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "ast.h"

namespace atropos {

enum class ElementaryType {
    Bool,
    Sint, Int, Dint, Lint,
    Usint, Uint, Udint, Ulint,
    Real, Lreal,
    Time,
};

// Looks up a type by name, ignoring case. Returns false if there is none.
bool findElementaryType(std::string_view name, ElementaryType& result);

std::string_view nameOf(ElementaryType type);

// True if every value of 'from' can be held exactly by 'to'. These are the only
// conversions the language makes by itself (spec/type-system.md section 4).
bool convertsTo(ElementaryType from, ElementaryType to);

// The smallest type that can hold every value of both exactly, if there is one.
std::optional<ElementaryType> commonType(ElementaryType a, ElementaryType b);

bool isInteger(ElementaryType type);
bool isReal(ElementaryType type);
bool isNumber(ElementaryType type);  // Integer or real.

// True for 24, false for 24.0 and 2e3.
bool isWholeNumber(const std::string& text);

// The reason a literal cannot be used as the given type. The ID is empty if it can.
struct LiteralProblem {
    std::string id;
    std::string message;
};
LiteralProblem checkLiteral(const Value& literal, ElementaryType type);

}  // namespace atropos
