// Standard elements known to the ladder language (spec/ladder.md 4.6 and 4.8,
// spec/type-system.md section 5). Lookups ignore case.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "types.h"

namespace atropos {

struct Pin {
    std::string_view name;
    ElementaryType type;
};

struct StandardFunctionBlock {
    std::string_view type;
    Pin powerInput;                // Driven by the rung.
    std::vector<Pin> parameters;   // Every other input.
    std::vector<Pin> outputs;      // The first one continues the rung.

    const Pin& powerOutput() const { return outputs.front(); }

    // Any input or output, or nullptr if there is none with this name.
    const Pin* findPin(std::string_view name) const;
    // An input that a call may assign, or nullptr.
    const Pin* findParameter(std::string_view name) const;
};

// Returns nullptr if the type is not a standard function block.
const StandardFunctionBlock* findStandardFunctionBlock(std::string_view type);

bool isComparisonName(std::string_view name);  // GT, GE, EQ, LE, LT, NE
bool isActionName(std::string_view name);      // MOVE

// Words that no language allows as a name: IF, AND, TO, END_IF, and so on.
bool isReservedWord(std::string_view name);
// Only the words that close something. END_SWITCH and the like are ordinary names.
bool isClosingWord(std::string_view name);

}  // namespace atropos
