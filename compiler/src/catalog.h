// Standard elements known to the ladder language (spec/ladder.md 4.6 and 4.8).
// Lookups ignore case.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace atropos {

struct StandardFunctionBlock {
    std::string_view type;
    std::string_view powerInput;   // Driven by the rung.
    std::string_view powerOutput;  // Continues the rung.
    std::vector<std::string_view> parameters;  // Every other input.
};

// Returns nullptr if the type is not a standard function block.
const StandardFunctionBlock* findStandardFunctionBlock(std::string_view type);

bool isComparisonName(std::string_view name);  // GT, GE, EQ, LE, LT, NE
bool isActionName(std::string_view name);      // MOVE

}  // namespace atropos
