#include "catalog.h"

#include "text.h"

namespace atropos {

const StandardFunctionBlock* findStandardFunctionBlock(std::string_view type) {
    static const std::vector<StandardFunctionBlock> table = {
        {"TON", "IN", "Q", {"PT"}},
        {"TOF", "IN", "Q", {"PT"}},
        {"TP", "IN", "Q", {"PT"}},
        {"R_TRIG", "CLK", "Q", {}},
        {"F_TRIG", "CLK", "Q", {}},
        {"CTU", "CU", "Q", {"R", "PV"}},
        {"CTD", "CD", "Q", {"LD", "PV"}},
        {"CTUD", "CU", "QU", {"CD", "R", "LD", "PV"}},
        {"SR", "S1", "Q1", {"R"}},
        {"RS", "S", "Q1", {"R1"}},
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

}  // namespace atropos
