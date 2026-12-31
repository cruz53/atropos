// Standard functions, shared by Structured Text and Function Block Diagram
// (spec/structured-text.md section 7, spec/function-block-diagram.md section 3.3).
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "types.h"

namespace atropos {

// A value whose type is known: a variable, a constant, or a result.
struct TypedValue {
    bool isKnown = false;  // False if a problem was already reported.
    ElementaryType type = ElementaryType::Bool;
    // A numeric constant takes the type of whatever it is used with, so for these
    // 'type' is only what it would be by itself.
    std::optional<NumberLiteral> constant;
    SourcePos pos;
    std::string description;  // For messages: "'Speed'", "80.0", or "this value".
    // The result of adding, subtracting, or multiplying whole numbers. It may have
    // overflowed before it reaches a wider destination.
    bool mayOverflow = false;
};

struct Problem {
    SourcePos pos;
    std::string id;
    std::string message;
};

// The type of a number by itself: the smallest of INT, DINT, LINT, and ULINT that it
// fits, or REAL or LREAL.
ElementaryType typeOfNumber(const std::string& text);

// Arithmetic on two constants gives a constant: "+", "-", "*", "/", or "MOD". If it
// cannot be worked out, the ID and message say why.
struct FoldedConstant {
    std::string text;
    std::string id;
    std::string message;
};
FoldedConstant foldConstants(const std::string& op, const std::string& a, const std::string& b);

// Finds the one type that all the values can be converted to.
std::optional<ElementaryType> unify(const std::vector<TypedValue>& values, const std::string& use,
                                    std::vector<Problem>& problems);

// Checks the inputs of a function and works out the type of its result.
TypedValue callFunction(const std::string& name, SourcePos pos,
                        const std::vector<TypedValue>& inputs, bool isFbd,
                        std::vector<Problem>& problems);

// Labels for the inputs of functions whose order is easy to get wrong. Empty for others.
std::vector<std::string> inputLabels(const std::string& functionName);

}  // namespace atropos
