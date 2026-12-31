#include "catalog.h"

#include <set>

#include "text.h"

namespace atropos {

namespace {

const Pin* findIn(const std::vector<Pin>& pins, std::string_view name) {
    for (const Pin& pin : pins) {
        if (sameName(pin.name, name)) return &pin;
    }
    return nullptr;
}

}  // namespace

const Pin* StandardFunctionBlock::findParameter(std::string_view name) const {
    return findIn(parameters, name);
}

const Pin* StandardFunctionBlock::findPin(std::string_view name) const {
    if (sameName(powerInput.name, name)) return &powerInput;
    if (const Pin* pin = findIn(parameters, name)) return pin;
    return findIn(outputs, name);
}

const StandardFunctionBlock* findStandardFunctionBlock(std::string_view type) {
    constexpr auto Bool = ElementaryType::Bool;
    constexpr auto Int = ElementaryType::Int;
    constexpr auto Time = ElementaryType::Time;
    // Type, power input, other inputs, outputs.
    static const std::vector<StandardFunctionBlock> table = {
        {"TON", {"IN", Bool}, {{"PT", Time}}, {{"Q", Bool}, {"ET", Time}}},
        {"TOF", {"IN", Bool}, {{"PT", Time}}, {{"Q", Bool}, {"ET", Time}}},
        {"TP", {"IN", Bool}, {{"PT", Time}}, {{"Q", Bool}, {"ET", Time}}},
        {"R_TRIG", {"CLK", Bool}, {}, {{"Q", Bool}}},
        {"F_TRIG", {"CLK", Bool}, {}, {{"Q", Bool}}},
        {"CTU", {"CU", Bool}, {{"R", Bool}, {"PV", Int}}, {{"Q", Bool}, {"CV", Int}}},
        {"CTD", {"CD", Bool}, {{"LD", Bool}, {"PV", Int}}, {{"Q", Bool}, {"CV", Int}}},
        {"CTUD",
         {"CU", Bool},
         {{"CD", Bool}, {"R", Bool}, {"LD", Bool}, {"PV", Int}},
         {{"QU", Bool}, {"QD", Bool}, {"CV", Int}}},
        {"SR", {"S1", Bool}, {{"R", Bool}}, {{"Q1", Bool}}},
        {"RS", {"S", Bool}, {{"R1", Bool}}, {{"Q1", Bool}}},
    };
    for (const StandardFunctionBlock& block : table) {
        if (sameName(block.type, type)) return &block;
    }
    return nullptr;
}

bool isComparisonName(std::string_view name) {
    const std::string upper = toUpper(name);
    return upper == "GT" || upper == "GE" || upper == "EQ" || upper == "LE" || upper == "LT" ||
           upper == "NE";
}

bool isActionName(std::string_view name) { return sameName(name, "MOVE"); }

bool isReservedWord(std::string_view name) {
    static const std::set<std::string> words = {
        "IF",     "THEN",  "ELSIF", "ELSE", "CASE",     "OF",  "FOR", "TO",
        "BY",     "DO",    "WHILE", "REPEAT", "UNTIL",  "EXIT", "CONTINUE",
        "RETURN", "AND",   "OR",    "XOR",  "NOT",      "MOD",
    };
    return words.count(toUpper(name)) != 0 || isClosingWord(name);
}

bool isClosingWord(std::string_view name) {
    static const std::set<std::string> words = {
        "END_PROGRAM", "END_VAR",  "END_LADDER", "END_ST",     "END_FBD",  "END_SFC",
        "END_IF",      "END_CASE", "END_FOR",    "END_WHILE",  "END_REPEAT",
        "END_STEP",    "END_ACTION",
    };
    return words.count(toUpper(name)) != 0;
}

}  // namespace atropos
