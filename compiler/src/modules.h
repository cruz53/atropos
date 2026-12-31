// I/O modules that are known by their part number (spec/hardware.md section 4.4).
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace atropos {

struct ModulePart {
    std::string name;     // UR20-16DI-P
    std::string type;     // The kind of MODULE. Empty if there is none for it yet.
    int channels = 0;
    bool isCurrentOnly = false;  // An analog module that only takes milliamps.
    std::string reason;   // Why there is no kind for it.
};

const std::vector<ModulePart>& moduleParts();
const ModulePart* findModulePart(std::string_view name);  // Or nullptr.

// The controller that takes the parts whose number starts like this one, or "".
std::string_view targetOfPart(std::string_view name);

}  // namespace atropos
