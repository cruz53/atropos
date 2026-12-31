#include "modules.h"

#include "text.h"

namespace atropos {

namespace {

// The names in a group are separated by spaces.
void add(std::vector<ModulePart>& parts, const char* type, int channels, const char* names,
         bool isCurrentOnly = false, const char* reason = "") {
    const std::string list = std::string(names) + " ";
    std::size_t start = 0;
    for (std::size_t end = list.find(' '); end != std::string::npos; end = list.find(' ', start)) {
        parts.push_back({"UR20-" + list.substr(start, end - start), type, channels, isCurrentOnly,
                         reason});
        start = end + 1;
    }
}

}  // namespace

// Weidmueller u-remote, from the maker's own table of modules, dated March 2025. The
// names and channel counts are facts about the products. Nothing is copied from the
// maker's device files.
const std::vector<ModulePart>& moduleParts() {
    static const std::vector<ModulePart> table = [] {
        std::vector<ModulePart> parts;
        add(parts, "DIGITAL_IN", 2, "2DI-P-TS");
        add(parts, "DIGITAL_IN", 4, "4DI-P 4DI-P-3W 4DI-P-TS 4DI-P-TS-V2 4DI-N 4DI-2W-230V-AC");
        add(parts, "DIGITAL_IN", 8, "8DI-P-2W 8DI-P-3W 8DI-P-3W-HD 8DI-N-3W 8DI-ISO-2W");
        add(parts, "DIGITAL_IN", 16, "16DI-P 16DI-P-PLC-INT 16DI-N 16DI-N-PLC-INT");
        add(parts, "DIGITAL_OUT", 4,
            "4DO-P 4DO-P-2A 4DO-PN-2A 4DO-N 4DO-N-2A 4DO-ISO-4A 4RO-SSR-255 4RO-CO-255");
        add(parts, "DIGITAL_OUT", 8, "8DO-P 8DO-P-2W-HD 8DO-N");
        add(parts, "DIGITAL_OUT", 16, "16DO-P 16DO-P-PLC-INT 16DO-N 16DO-N-PLC-INT");
        add(parts, "DIGITAL_IO", 8, "8DIO-P-3W-DIAG");
        add(parts, "ANALOG_IN", 2, "2AI-UI-16 2AI-UI-16-DIAG");
        add(parts, "ANALOG_IN", 4,
            "4AI-UI-12 4AI-UI-16 4AI-UI-16-DIAG 4AI-UI-16-HD 4AI-UI-16-DIAG-HD "
            "4AI-UI-DIF-16-DIAG 4AI-UI-DIF-32-DIAG 4AI-UI-ISO-16-DIAG");
        add(parts, "ANALOG_IN", 4, "4AI-I-HART-16-DIAG 4AI-I-HART-ISO-16", true);
        add(parts, "ANALOG_IN", 8, "8AI-I-16-HD 8AI-I-16-DIAG-HD 8AI-I-PLC-INT", true);
        add(parts, "ANALOG_OUT", 2, "2AO-UI-16 2AO-UI-16-DIAG 2AO-UI-ISO-16-DIAG");
        add(parts, "ANALOG_OUT", 4,
            "4AO-UI-16 4AO-UI-16-DIAG 4AO-UI-16-M 4AO-UI-16-M-DIAG 4AO-UI-16-HD "
            "4AO-UI-16-DIAG-HD");
        add(parts, "TEMPERATURE_IN", 4, "4AI-RTD-DIAG 4AI-RTD-HP-DIAG 4AI-TC-DIAG");
        add(parts, "TEMPERATURE_IN", 8, "8AI-RTD-DIAG-2W");

        const auto later = [&parts](const char* names, const char* reason) {
            add(parts, "", 0, names, false, reason);
        };
        later("2AI-SG-24-DIAG 4AI-R-HS-16-DIAG",
              "strain gauges and resistance are not supported yet");
        later("1CNT-100-1DO 1CNT-500 2CNT-100 2FCNT-100 1SSI",
              "counters and encoders are not supported yet");
        later("2PWM-PN-0.5A 2PWM-PN-0.5A-V2 2PWM-PN-2A 2PWM-PN-2A-V2 2PWM-I-2.5A-2DI-P "
              "1SM-50W-6DI2DO-P",
              "pulse outputs and motors are not supported yet");
        later("3EM-230V-AC 3EM-400V-AC-CT1A 3EM-400V-AC-CT5A 3EM-400V-AC-RC 3EM-400V-AC-333MV",
              "power meters are not supported yet");
        later("1COM-232-485-422 1COM-232-485-422-V2 1COM-SAI-PRO 1COM-CANOPEN 1COM-CAN "
              "4COM-IO-LINK 4COM-IO-LINK-V2",
              "communication modules are not supported yet");
        later("4DI-4DO-PN-FSOE 4DI-4DO-PN-FSOE-V2 8DI-PN-FSOE 8DI-PN-FSOE-V2 4DI-4DO-PN-FSPS "
              "4DI-4DO-PN-FSPS-V2 8DI-PN-FSPS 8DI-PN-FSPS-V2 4DI-4DO-PN-FSCC 8DI-PN-FSCC "
              "PF-O-1DI-SIL PF-O-2DI-SIL PF-O-2DI-DELAY-SIL",
              "Atropos is not for safety functions");
        later("PF-I PF-O 16AUX-I 16AUX-O 16AUX-FE 16AUX-GND-I 16AUX-GND-O AUX-VSYS ES",
              "it has no inputs or outputs, so it needs no MODULE");
        return parts;
    }();
    return table;
}

const ModulePart* findModulePart(std::string_view name) {
    for (const ModulePart& part : moduleParts()) {
        if (sameName(part.name, name)) return &part;
    }
    return nullptr;
}

std::string_view targetOfPart(std::string_view name) {
    return sameName(name.substr(0, 5), "UR20-") ? "WEIDMULLER_UC20" : "";
}

}  // namespace atropos
