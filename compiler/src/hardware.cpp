#include "hardware.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>

#include "check.h"
#include "hardware_parser.h"
#include "semantics.h"
#include "modules.h"
#include "text.h"

namespace atropos {

// ---------------------------------------------------------------------------
// Targets

const std::vector<HardwareTarget>& hardwareTargets() {
    // Prefix, first, last, then: digital in, digital out, analog in, analog out.
    static const std::vector<ChannelRange> kUnoPins = {
        {"D", 0, 13, true, true, false, false},
        {"A", 0, 1, true, true, true, true},
        {"A", 2, 5, true, true, true, false},
        {"LED3_R", 0, -1, false, true, false, false},
        {"LED3_G", 0, -1, false, true, false, false},
        {"LED3_B", 0, -1, false, true, false, false},
    };
    static const char* const kUnoNotes =
        "D0 to D13 are digital pins, and A0 to A5 can also be analog inputs, 0 to 3.3 V.\n"
        "A0 and A1 can be analog outputs instead. LED3_R, LED3_G, and LED3_B are the red, green,\n"
        "and blue of the light marked 3 on the board, so a program can be tried without any\n"
        "wiring. Light 4 shows whether the program runs.\n"
        "These are 3.3 V pins on a circuit board, not PLC terminals. 24 V will destroy them:\n"
        "use interface modules. A0 and A1 do not tolerate 5 V either.";
    static const std::vector<HardwareTarget> table = {
        {"SIMULATOR", "Simulator (no hardware)",
         {{"I", 1, 32, true, false, false, false},
          {"Q", 1, 32, false, true, false, false},
          {"AI", 1, 8, false, false, true, false},
          {"AQ", 1, 8, false, false, false, true}},
         true,
         "I1 to I32 are digital inputs and Q1 to Q32 digital outputs.\n"
         "AI1 to AI8 are analog inputs and AQ1 to AQ8 analog outputs."},
        {"ARDUINO_OPTA", "Arduino Opta",
         {{"I", 1, 8, true, false, true, false}, {"Q", 1, 4, false, true, false, false}},
         true,
         "I1 to I8 are the input terminals. Each is digital if it is linked to a BOOL, and\n"
         "0 to 10 V if it is linked to a REAL.\n"
         "Q1 to Q4 are the relays. Their contacts are normally open."},
        {"ARDUINO_UNO_Q", "Arduino UNO Q", kUnoPins, false, kUnoNotes},
        {"ARDUINO_VENTUNO_Q", "Arduino VENTUNO Q", kUnoPins, false, kUnoNotes},
        {"REVOLUTION_PI", "Revolution Pi", {}, true,
         "The controller has no I/O of its own. Add a MODULE for each I/O module."},
        {"WEIDMULLER_UC20", "Weidm\u00FCller u-control", {}, true,
         "The controller has no I/O of its own. Add a MODULE for each I/O module, with SLOT 1\n"
         "next to the controller."},
        {"WAGO_CC100", "WAGO Compact Controller 100",
         {{"I", 1, 8, true, false, false, false},
          {"Q", 1, 4, false, true, false, false},
          {"AI", 1, 2, false, false, true, false},
          {"AQ", 1, 2, false, false, false, true},
          {"RTD", 1, 2, false, false, true, false}},
         false,
         "I1 to I8 are digital inputs and Q1 to Q4 digital outputs.\n"
         "AI1, AI2, AQ1, and AQ2 are 0 to 10 V. RTD1 and RTD2 are temperatures in degrees C."},
        {"WAGO_PFC", "WAGO PFC", {}, true,
         "The controller has no I/O of its own. Add a MODULE for each I/O module, with SLOT 1\n"
         "next to the controller."},
    };
    return table;
}

const HardwareTarget* findHardwareTarget(std::string_view name) {
    for (const HardwareTarget& target : hardwareTargets()) {
        if (sameName(target.name, name)) return &target;
    }
    return nullptr;
}

namespace {

// ---------------------------------------------------------------------------
// What can be written in each section

struct SettingRule {
    enum class Kind { Time, Whole, Address, Host, Text, Bool, Choice, SerialPort };
    const char* name;
    Kind kind;
    bool isRequired;
    long low = 0;  // Of a whole number.
    long high = 0;
    std::vector<const char*> choices = {};
};

struct SectionRule {
    const char* keyword;
    const char* type;  // "" if this section has no type.
    std::vector<SettingRule> settings;
};

const std::vector<SectionRule>& sectionRules() {
    using Kind = SettingRule::Kind;
    static const std::vector<SettingRule> kDigital = {
        {"SLOT", Kind::Whole, true, 1, 255},
        {"CHANNELS", Kind::Whole, true, 1, 64},
        {"PART", Kind::Text, false},
    };
    static const std::vector<SettingRule> kAnalog = {
        {"SLOT", Kind::Whole, true, 1, 255},
        {"CHANNELS", Kind::Whole, true, 1, 64},
        {"RANGE", Kind::Choice, true, 0, 0,
         {"V_0_10", "V_10_10", "MA_0_20", "MA_4_20"}},
        {"PART", Kind::Text, false},
    };
    static const std::vector<SettingRule> kTemperature = {
        {"SLOT", Kind::Whole, true, 1, 255},
        {"CHANNELS", Kind::Whole, true, 1, 64},
        {"SENSOR", Kind::Choice, true, 0, 0,
         {"PT100", "PT1000", "NI100", "NI1000", "TC_B", "TC_E", "TC_J", "TC_K", "TC_N", "TC_R",
          "TC_S", "TC_T"}},
        {"PART", Kind::Text, false},
    };
    static const std::vector<SectionRule> table = {
        {"TASK", "",
         {{"EVERY", Kind::Time, true}, {"WATCHDOG", Kind::Time, false}}},
        {"ETHERNET", "",
         {{"DHCP", Kind::Bool, false},
          {"ADDRESS", Kind::Address, false},
          {"SUBNET", Kind::Address, false},
          {"GATEWAY", Kind::Address, false}}},
        {"SERIAL", "",
         {{"BAUD", Kind::Whole, true, 300, 1000000},
          {"PARITY", Kind::Choice, false, 0, 0, {"NONE", "EVEN", "ODD"}},
          {"STOP_BITS", Kind::Whole, false, 1, 2}}},
        {"MODULE", "DIGITAL_IN", kDigital},
        {"MODULE", "DIGITAL_OUT", kDigital},
        {"MODULE", "DIGITAL_IO", kDigital},
        {"MODULE", "ANALOG_IN", kAnalog},
        {"MODULE", "ANALOG_OUT", kAnalog},
        {"MODULE", "TEMPERATURE_IN", kTemperature},
        {"DEVICE", "MODBUS_TCP",
         {{"ADDRESS", Kind::Host, true},
          {"PORT", Kind::Whole, false, 1, 65535},
          {"UNIT", Kind::Whole, false, 0, 255},
          {"EVERY", Kind::Time, true},
          {"TIMEOUT", Kind::Time, true},
          {"WORD_ORDER", Kind::Choice, false, 0, 0, {"HIGH_FIRST", "LOW_FIRST"}}}},
        {"DEVICE", "MODBUS_RTU",
         {{"PORT", Kind::SerialPort, true},
          {"UNIT", Kind::Whole, true, 1, 247},
          {"EVERY", Kind::Time, true},
          {"TIMEOUT", Kind::Time, true},
          {"WORD_ORDER", Kind::Choice, false, 0, 0, {"HIGH_FIRST", "LOW_FIRST"}}}},
    };
    return table;
}

std::string joined(const std::vector<std::string>& items) {
    std::string result;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i > 0) result += i + 1 == items.size() ? " or " : ", ";
        result += items[i];
    }
    return result;
}

// Four numbers from 0 to 255 with dots between them.
bool isIpAddress(const std::string& text) {
    int parts = 1;
    int value = -1;
    for (char c : text) {
        if (c >= '0' && c <= '9') {
            value = std::max(value, 0) * 10 + (c - '0');
            if (value > 255) return false;
        } else if (c == '.' && value >= 0) {
            ++parts;
            value = -1;
        } else {
            return false;
        }
    }
    return parts == 4 && value >= 0;
}

// An address, or a name such as press-3.local.
bool isHost(const std::string& text) {
    if (isIpAddress(text)) return true;
    bool hasLetter = false;
    for (char c : text) {
        const bool isLetter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        hasLetter = hasLetter || isLetter;
        if (!isLetter && !(c >= '0' && c <= '9') && c != '-' && c != '.') return false;
    }
    return hasLetter && text.front() != '-' && text.front() != '.' && text.size() <= 253;
}

// ---------------------------------------------------------------------------

// Something that can be linked to a variable.
struct Channel {
    std::string name;  // As written in the file: Remote.ValveOpen
    bool canRead = false;
    bool canWrite = false;
    // Which types it has. A terminal may be both digital and analog.
    bool isBool = false;
    std::optional<ElementaryType> number;
};

class HardwareChecker {
public:
    HardwareChecker(const HardwareFile& file, const std::vector<ProgramInterface>* programs,
                    Diagnostics& diagnostics)
        : file_(file), programs_(programs), diagnostics_(diagnostics) {}

    void check() {
        target_ = findHardwareTarget(file_.target);
        if (target_ == nullptr && !file_.target.empty()) {
            std::vector<std::string> names;
            for (const HardwareTarget& target : hardwareTargets()) names.push_back(target.name);
            error(file_.targetPos, "ATP0702",
                  "'" + file_.target + "' is not a known controller; use " + joined(names));
        }
        checkNames();
        for (const HardwareSection& section : file_.sections) checkSection(section);
        checkTasks();
        for (const HardwareIo& io : file_.io) checkIo(io);
    }

    std::vector<ResolvedLink> takeLinks() { return std::move(links_); }

private:
    void error(SourcePos pos, const std::string& id, const std::string& message) {
        diagnostics_.error(pos, id, message);
    }

    void checkNames() {
        UniqueNames names("name", diagnostics_);
        for (const HardwareSection& section : file_.sections) {
            if (section.name.empty()) continue;
            names.add(section.name, section.pos);
            if (sameName(section.name, "Local")) {
                error(section.pos, "ATP0703", "'Local' is the controller itself; use another name");
            }
        }
    }

    // ----- Sections

    const SectionRule* findRule(const HardwareSection& section) {
        std::vector<std::string> types;
        for (const SectionRule& rule : sectionRules()) {
            if (section.keyword != rule.keyword) continue;
            if (section.type == rule.type) return &rule;
            types.push_back(rule.type);
        }
        if (!section.type.empty()) {
            error(section.typePos, "ATP0702",
                  "'" + section.type + "' is not a known kind of " +
                      (section.keyword == "MODULE" ? "module" : "device") + "; use " +
                      joined(types));
        }
        return nullptr;
    }

    void checkSection(const HardwareSection& section) {
        if (section.keyword == "MODULE" && target_ != nullptr && !target_->hasModules) {
            error(section.pos, "ATP0702",
                  std::string(target_->title) + " does not take I/O modules; use a DEVICE");
        }
        const SectionRule* rule = findRule(section);
        if (rule == nullptr) return;
        std::set<std::string> seen;
        for (const HardwareSetting& setting : section.settings) {
            if (!seen.insert(setting.name).second) {
                error(setting.pos, "ATP0703", setting.name + " is already set above");
            }
            checkSetting(*rule, setting);
        }
        for (const SettingRule& needed : rule->settings) {
            // A known part already says how many channels there are.
            if (std::string_view(needed.name) == "CHANNELS" && partOf(section) != nullptr) continue;
            if (needed.isRequired && seen.count(needed.name) == 0 && !section.name.empty()) {
                error(section.pos, "ATP0705",
                      "'" + section.name + "' needs a " + needed.name + " setting");
            }
        }
        if (section.keyword == "ETHERNET") checkEthernet(section, seen);
        if (section.keyword == "MODULE") addModule(section);
        if (section.keyword == "DEVICE") addDevice(section);
    }

    static const HardwareSetting* find(const HardwareSection& section, std::string_view name) {
        for (const HardwareSetting& setting : section.settings) {
            if (setting.name == name) return &setting;
        }
        return nullptr;
    }

    void checkSetting(const SectionRule& rule, const HardwareSetting& setting) {
        using Kind = SettingRule::Kind;
        const SettingRule* known = nullptr;
        std::vector<std::string> names;
        for (const SettingRule& candidate : rule.settings) {
            names.push_back(candidate.name);
            if (setting.name == candidate.name) known = &candidate;
        }
        const std::string kind = *rule.type ? rule.type : rule.keyword;
        if (known == nullptr) {
            error(setting.pos, "ATP0703",
                  kind + " has no setting named '" + setting.name + "'; it has " + joined(names));
            return;
        }
        const auto* text = std::get_if<TextLiteral>(&setting.value);
        const auto* value = std::get_if<Value>(&setting.value);
        const auto* number = value ? std::get_if<NumberLiteral>(value) : nullptr;
        const auto* time = value ? std::get_if<TimeLiteral>(value) : nullptr;
        const auto* word = value ? std::get_if<Reference>(value) : nullptr;
        if (text != nullptr && !text->isClosed) return;
        const SourcePos pos = text ? text->pos : positionOf(*value);
        std::string expected;
        switch (known->kind) {
            case Kind::Time:
                if (time == nullptr || time->nanoseconds <= 0) expected = "a time, such as T#10ms";
                break;
            case Kind::Whole: {
                const bool isWhole = number != nullptr && isWholeNumber(number->text) &&
                                     number->text.size() < 10;
                const long amount = isWhole ? std::strtol(number->text.c_str(), nullptr, 10) : 0;
                if (!isWhole || amount < known->low || amount > known->high) {
                    expected = "a whole number from " + std::to_string(known->low) + " to " +
                               std::to_string(known->high);
                }
                break;
            }
            case Kind::Address:
                if (text == nullptr || !isIpAddress(text->text)) {
                    expected = "an address in quotes, such as '192.168.1.10'";
                }
                break;
            case Kind::Host:
                if (text == nullptr || text->text.empty() || !isHost(text->text)) {
                    expected = "an address or host name in quotes, such as '192.168.1.20'";
                }
                break;
            case Kind::Text:
                if (text == nullptr) expected = "text in quotes";
                break;
            case Kind::Bool:
                if (value == nullptr || !std::holds_alternative<BoolLiteral>(*value)) {
                    expected = "TRUE or FALSE";
                }
                break;
            case Kind::Choice: {
                const auto isWord = [word](const char* choice) {
                    return word != nullptr && sameName(word->name, choice);
                };
                if (std::none_of(known->choices.begin(), known->choices.end(), isWord)) {
                    expected = joined({known->choices.begin(), known->choices.end()});
                }
                break;
            }
            case Kind::SerialPort: {
                const bool isPort = std::any_of(
                    file_.sections.begin(), file_.sections.end(),
                    [word](const HardwareSection& section) {
                        return word != nullptr && section.keyword == "SERIAL" &&
                               sameName(section.name, word->name);
                    });
                if (!isPort) expected = "the name of a SERIAL section in this file";
                break;
            }
        }
        if (!expected.empty()) {
            error(pos, "ATP0704", std::string(known->name) + " must be " + expected);
        }
    }

    void checkEthernet(const HardwareSection& section, const std::set<std::string>& seen) {
        bool usesDhcp = false;
        if (const HardwareSetting* dhcp = find(section, "DHCP")) {
            const auto* value = std::get_if<Value>(&dhcp->value);
            const auto* flag = value ? std::get_if<BoolLiteral>(value) : nullptr;
            usesDhcp = flag != nullptr && flag->value;
        }
        const bool hasAddress = seen.count("ADDRESS") != 0;
        if (usesDhcp && hasAddress) {
            error(section.pos, "ATP0705", "use either DHCP or ADDRESS, not both");
        } else if (!usesDhcp && (!hasAddress || seen.count("SUBNET") == 0)) {
            error(section.pos, "ATP0705",
                  "'" + section.name + "' needs ADDRESS and SUBNET, or DHCP := TRUE");
        }
    }

    // The value of a whole-number setting, or 0 if it is missing or wrong.
    static int numberOf(const HardwareSection& section, std::string_view name) {
        const HardwareSetting* setting = find(section, name);
        const auto* value = setting ? std::get_if<Value>(&setting->value) : nullptr;
        const auto* number = value ? std::get_if<NumberLiteral>(value) : nullptr;
        return number != nullptr && number->text.size() < 10 ? std::atoi(number->text.c_str()) : 0;
    }

    void addStatus(const HardwareSection& section, const char* bit) {
        Channel channel;
        channel.canRead = true;
        channel.isBool = true;
        addChannel(section.name, bit, channel);
    }

    void addChannel(const std::string& owner, const std::string& name, Channel channel) {
        channel.name = owner + "." + name;
        channels_.emplace(toUpper(channel.name), channel);
    }

    static const TextLiteral* partText(const HardwareSection& section) {
        const HardwareSetting* setting = find(section, "PART");
        return setting ? std::get_if<TextLiteral>(&setting->value) : nullptr;
    }

    static const ModulePart* partOf(const HardwareSection& section) {
        const TextLiteral* text = section.keyword == "MODULE" ? partText(section) : nullptr;
        return text ? findModulePart(text->text) : nullptr;
    }

    // Compares a module with what is known about its part number.
    void checkPart(const HardwareSection& section) {
        const TextLiteral* text = partText(section);
        if (text == nullptr) return;
        const std::string_view maker = targetOfPart(text->text);
        if (maker.empty()) return;  // Any other text is only a note.
        const ModulePart* part = partOf(section);
        if (part == nullptr) {
            diagnostics_.warning(text->pos, "ATP0719",
                                 "'" + text->text + "' is not in the list of modules, so nothing "
                                 "else about it is checked");
            return;
        }
        if (target_ != nullptr && maker != target_->name) {
            error(text->pos, "ATP0718",
                  part->name + " is a module for " + std::string(maker) + ", not " + target_->name);
        } else if (part->type.empty()) {
            error(text->pos, "ATP0718", part->name + ": " + part->reason);
        } else if (part->type != section.type) {
            error(section.typePos, "ATP0718", part->name + " is a " + part->type + " module");
        } else if (find(section, "CHANNELS") != nullptr &&
                   numberOf(section, "CHANNELS") != part->channels) {
            error(find(section, "CHANNELS")->pos, "ATP0718",
                  part->name + " has " + std::to_string(part->channels) + " channels");
        }
        const HardwareSetting* range = find(section, "RANGE");
        const auto* value = range ? std::get_if<Value>(&range->value) : nullptr;
        const auto* word = value ? std::get_if<Reference>(value) : nullptr;
        if (part->isCurrentOnly && word != nullptr && toUpper(word->name).rfind("V_", 0) == 0) {
            error(word->pos, "ATP0718",
                  part->name + " takes only a current; use MA_0_20 or MA_4_20");
        }
    }

    void addModule(const HardwareSection& section) {
        checkPart(section);
        const int slot = numberOf(section, "SLOT");
        if (slot > 0) {
            const auto [other, isNew] = slots_.emplace(slot, section.name);
            if (!isNew) {
                error(section.pos, "ATP0706",
                      "slot " + std::to_string(slot) + " is already used by '" + other->second +
                          "'");
            }
        }
        const bool isOutput = section.type == "DIGITAL_OUT" || section.type == "ANALOG_OUT";
        const bool isBoth = section.type == "DIGITAL_IO";  // Each terminal can be either.
        const bool isAnalog = section.type.rfind("DIGITAL", 0) != 0;
        const std::string prefix =
            isBoth ? "IO" : std::string(isAnalog ? "A" : "") + (isOutput ? "Q" : "I");
        const ModulePart* part = partOf(section);
        const int count = part != nullptr && !part->type.empty() ? part->channels
                                                                 : numberOf(section, "CHANNELS");
        for (int i = 1; i <= std::min(count, 64); ++i) {
            Channel channel;
            channel.canRead = !isOutput;
            channel.canWrite = isOutput || isBoth;
            channel.isBool = !isAnalog;
            if (isAnalog) channel.number = ElementaryType::Real;
            addChannel(section.name, prefix + std::to_string(i), channel);
        }
        for (const char* bit : {"OK", "FAULT"}) addStatus(section, bit);
    }

    void addDevice(const HardwareSection& section) {
        UniqueNames names("point name", diagnostics_);
        for (const HardwarePoint& point : section.points) {
            names.add(point.name, point.pos);
            for (const char* bit : {"OK", "NO_REPLY", "REJECTED"}) {
                if (sameName(point.name, bit)) {
                    error(point.pos, "ATP0703",
                          "'" + point.name + "' is a status bit that every device has");
                }
            }
            addPoint(section, point);
        }
        for (const char* bit : {"OK", "NO_REPLY", "REJECTED"}) addStatus(section, bit);
    }

    void addPoint(const HardwareSection& section, const HardwarePoint& point) {
        const bool isBit = point.area == "COIL" || point.area == "DISCRETE_INPUT";
        const bool isRegister = point.area == "HOLDING_REGISTER" || point.area == "INPUT_REGISTER";
        if (!isBit && !isRegister) {
            error(point.areaPos, "ATP0704",
                  "a Modbus point is AT COIL, DISCRETE_INPUT, HOLDING_REGISTER, or "
                  "INPUT_REGISTER");
            return;
        }
        if (point.isOutput && (point.area == "DISCRETE_INPUT" || point.area == "INPUT_REGISTER")) {
            error(point.areaPos, "ATP0708", point.area + " can only be read");
            return;
        }
        ElementaryType type{};
        const bool isKnown = findElementaryType(point.typeName, type);
        const int size = type == ElementaryType::Int || type == ElementaryType::Uint ? 1 : 2;
        const bool fits = isBit ? type == ElementaryType::Bool
                                : size == 1 || type == ElementaryType::Dint ||
                                      type == ElementaryType::Udint || type == ElementaryType::Real;
        if (!isKnown || !fits) {
            error(point.typePos, "ATP0710",
                  isBit ? "a " + point.area + " is a BOOL"
                        : "a register holds an INT or UINT, and two hold a DINT, UDINT, or REAL");
            return;
        }
        const std::string& digits = point.address.text;
        const long address = isWholeNumber(digits) && digits.size() < 10
                                 ? std::strtol(digits.c_str(), nullptr, 10)
                                 : -1;
        const int length = isBit ? 1 : size;
        if (address < 0 || address + length > 65536) {
            error(point.address.pos, "ATP0704", "a Modbus address is a number from 0 to 65535");
            return;
        }
        if (point.isOutput) {
            // Two outputs at one address would fight over it.
            for (long i = address; i < address + length; ++i) {
                const std::string key =
                    toUpper(section.name) + " " + point.area + " " + std::to_string(i);
                const auto [other, isNew] = outputs_.emplace(key, point.name);
                if (isNew) continue;
                error(point.address.pos, "ATP0706",
                      point.area + " " + std::to_string(i) + " is already written by '" +
                          other->second + "'");
                break;
            }
        }
        Channel channel;
        channel.canRead = !point.isOutput;
        channel.canWrite = point.isOutput;
        channel.isBool = isBit;
        if (isRegister) channel.number = type;
        addChannel(section.name, point.name, channel);
    }

    // ----- Tasks and Programs

    const ProgramInterface* findProgram(const std::string& name) const {
        for (const ProgramInterface& program : *programs_) {
            if (sameName(program.name, name)) return &program;
        }
        return nullptr;
    }

    void checkTasks() {
        if (programs_ != nullptr) {
            std::map<std::string, std::string> files;
            for (const ProgramInterface& program : *programs_) {
                const auto [other, isNew] = files.emplace(toUpper(program.name), program.fileName);
                if (isNew) continue;
                error(file_.pos, "ATP0711",
                      "PROGRAM " + program.name + " is in both " + other->second + " and " +
                          program.fileName);
            }
        }
        const HardwareSection* first = nullptr;
        std::map<std::string, SourcePos> run;
        for (const HardwareSection& section : file_.sections) {
            if (section.keyword != "TASK") continue;
            if (first != nullptr) {
                error(section.pos, "ATP0716", "only one TASK is supported for now");
            }
            first = &section;
            for (const Reference& program : section.programs) {
                if (!run.emplace(toUpper(program.name), program.pos).second) {
                    error(program.pos, "ATP0716", "'" + program.name + "' is already run above");
                }
                if (programs_ != nullptr && findProgram(program.name) == nullptr) {
                    error(program.pos, "ATP0711", noSuchProgram(program.name));
                }
            }
        }
        if (first == nullptr && !file_.name.empty()) {
            error(file_.pos, "ATP0716", "add a TASK, so that something runs");
        }
        if (programs_ == nullptr) return;
        for (const ProgramInterface& program : *programs_) {
            if (run.count(toUpper(program.name)) != 0) continue;
            diagnostics_.warning(first ? first->pos : file_.pos, "ATP0717",
                                 "no task runs '" + program.name + "' in " + program.fileName);
        }
    }

    std::string noSuchProgram(const std::string& name) const {
        std::vector<std::string> names;
        for (const ProgramInterface& program : *programs_) names.push_back(program.name);
        return "there is no PROGRAM named '" + name + "' in this folder" +
               (names.empty() ? "" : "; it has " + joined(names));
    }

    // ----- I/O

    void checkIo(const HardwareIo& io) {
        const ProgramInterface* program = nullptr;
        if (programs_ != nullptr && !io.program.name.empty()) {
            program = findProgram(io.program.name);
            if (program == nullptr) error(io.program.pos, "ATP0711", noSuchProgram(io.program.name));
        }
        for (const HardwareLink& link : io.links) checkLink(io, program, link);
    }

    // Finds what a link is connected to, after reporting it if there is nothing.
    std::optional<Channel> findChannel(const HardwareLink& link) {
        const std::string& name = link.channel.name;
        const std::size_t dot = name.find('.');
        if (dot == std::string::npos) {
            error(link.channel.pos, "ATP0707",
                  "write where the channel is as well, such as Local." + name);
            return std::nullopt;
        }
        const std::string owner = name.substr(0, dot);
        if (sameName(owner, "Local")) return findLocal(link, toUpper(name.substr(dot + 1)));
        const auto found = channels_.find(toUpper(name));
        if (found != channels_.end()) return found->second;
        for (const HardwareSection& section : file_.sections) {
            if (!sameName(section.name, owner)) continue;
            if (section.keyword != "MODULE" && section.keyword != "DEVICE") break;
            // If the section has a mistake, the channel may be missing because of it.
            if (hasPoint(section, name.substr(dot + 1))) {
                return std::nullopt;
            }
            error(link.channel.pos, "ATP0707",
                  "'" + section.name + "' has no channel named '" + name.substr(dot + 1) + "'" +
                      channelsOf(owner));
            return std::nullopt;
        }
        error(link.channel.pos, "ATP0707",
              "there is no MODULE or DEVICE named '" + owner + "'");
        return std::nullopt;
    }

    static bool hasPoint(const HardwareSection& section, const std::string& point) {
        return std::any_of(section.points.begin(), section.points.end(),
                           [&](const HardwarePoint& p) { return sameName(p.name, point); });
    }

    std::string channelsOf(const std::string& owner) const {
        std::vector<std::string> names;
        for (const auto& [key, channel] : channels_) {
            if (key.compare(0, owner.size() + 1, toUpper(owner) + ".") == 0) {
                names.push_back(channel.name.substr(owner.size() + 1));
            }
        }
        if (names.empty() || names.size() > 12) return "";
        return "; it has " + joined(names);
    }

    std::optional<Channel> findLocal(const HardwareLink& link, const std::string& name) {
        if (target_ == nullptr) return std::nullopt;
        for (const ChannelRange& range : target_->channels) {
            const std::string prefix = range.prefix;
            if (name.compare(0, prefix.size(), prefix) != 0) continue;
            const std::string digits = name.substr(prefix.size());
            const bool isSingle = range.last < range.first;
            if (isSingle && !digits.empty()) continue;
            const bool isNumber = !digits.empty() && digits.size() <= 3 &&
                                  digits.find_first_not_of("0123456789") == std::string::npos &&
                                  (digits.size() == 1 || digits[0] != '0');
            if (!isSingle && !isNumber) continue;
            const int number = std::atoi(digits.c_str());
            if (!isSingle && (number < range.first || number > range.last)) continue;
            Channel channel;
            channel.name = "Local." + name;
            channel.canRead = range.digitalIn || range.analogIn;
            channel.canWrite = range.digitalOut || range.analogOut;
            channel.isBool = range.digitalIn || range.digitalOut;
            // A pin that can do both is analog only as an input.
            if (link.isOutput ? range.analogOut : range.analogIn) {
                channel.number = ElementaryType::Real;
            }
            return channel;
        }
        std::vector<std::string> names;
        for (const ChannelRange& range : target_->channels) {
            names.push_back(range.last < range.first
                                ? std::string(range.prefix)
                                : range.prefix + std::to_string(range.first) + " to " +
                                      range.prefix + std::to_string(range.last));
        }
        error(link.channel.pos, "ATP0707",
              names.empty() ? std::string(target_->title) +
                                  " has no I/O of its own; add a MODULE or DEVICE"
                            : std::string(target_->title) + " has " + joined(names));
        return std::nullopt;
    }

    void checkLink(const HardwareIo& io, const ProgramInterface* program,
                   const HardwareLink& link) {
        const std::string& variableName = link.variable.name;
        const std::optional<Channel> channel = findChannel(link);
        if (channel) {
            if (!(link.isOutput ? channel->canWrite : channel->canRead)) {
                error(link.channel.pos, "ATP0708",
                      "'" + channel->name + "' is an " +
                          (link.isOutput ? "input; use '<-'" : "output; use '->'"));
                return;
            }
            checkSharing(io, link, *channel);
        }

        const ProgramInterface::Variable* variable = nullptr;
        if (program != nullptr) {
            for (const auto& candidate : program->variables) {
                if (sameName(candidate.name, variableName)) variable = &candidate;
            }
            if (variable == nullptr) {
                error(link.variable.pos, "ATP0712",
                      "'" + variableName + "' is not a variable of " + program->name);
            }
        }
        if (variable != nullptr) {
            if (!link.isOutput && variable->isWritten) {
                error(link.variable.pos, "ATP0714",
                      "'" + variableName + "' comes from an input, but " + program->name +
                          " also writes to it");
            }
            if (link.isOutput && !variable->isWritten) {
                diagnostics_.warning(link.variable.pos, "ATP0715",
                                     "nothing in " + program->name + " writes to '" +
                                         variableName + "', so this output never changes");
            }
        }
        checkTypes(io, link, variable, channel);
    }

    void checkSharing(const HardwareIo& io, const HardwareLink& link, const Channel& channel) {
        const std::string key = toUpper(channel.name);
        if (link.isOutput) {
            const auto [other, isNew] = drivers_.emplace(key, link.variable);
            if (!isNew) {
                error(link.channel.pos, "ATP0709",
                      "'" + channel.name + "' is already driven by '" + other->second.name +
                          "' on line " + std::to_string(other->second.pos.line));
            }
        } else {
            const std::string fed = toUpper(io.program.name + "." + link.variable.name);
            const auto [other, isNew] = fed_.emplace(fed, link.variable.pos);
            if (!isNew) {
                error(link.variable.pos, "ATP0709",
                      "'" + link.variable.name + "' already gets its value on line " +
                          std::to_string(other->second.line));
            }
        }
        // A pin can be an input or an output, but not both.
        const auto [use, isFirst] = directions_.emplace(key, link.isOutput);
        if (!isFirst && use->second != link.isOutput) {
            error(link.channel.pos, "ATP0709",
                  "'" + channel.name + "' is used as both an input and an output");
        }
    }

    // Notes the link if there is nothing wrong with it.
    void checkTypes(const HardwareIo& io, const HardwareLink& link,
                    const ProgramInterface::Variable* variable,
                    const std::optional<Channel>& channel) {
        if (link.scale) {
            const HardwareScale& scale = *link.scale;
            if (std::strtod(scale.fromLow.text.c_str(), nullptr) ==
                std::strtod(scale.fromHigh.text.c_str(), nullptr)) {
                error(scale.fromLow.pos, "ATP0704", "the first range of SCALE is empty");
            }
        }
        if (!channel) return;
        // What is really on the wire: a terminal that can be both follows the variable.
        const bool wantsBool = variable != nullptr ? variable->type == ElementaryType::Bool
                                                   : !channel->number.has_value();
        const bool isBool = channel->isBool && (wantsBool || !channel->number);
        const ElementaryType wire = isBool ? ElementaryType::Bool : *channel->number;
        if (link.isInverted && !isBool) {
            error(link.channel.pos, "ATP0710", "'!' is only for a BOOL");
            return;
        }
        if (link.scale && isBool) {
            error(link.scale->pos, "ATP0710", "SCALE is only for numbers");
            return;
        }
        if (variable != nullptr) {
            const ElementaryType from = link.isOutput ? variable->type : wire;
            const ElementaryType to = link.isOutput ? wire : variable->type;
            // SCALE works in REAL and rounds, so any two types of number will do.
            const bool fits = link.scale ? isNumber(from) && isNumber(to) : convertsTo(from, to);
            if (!fits) {
                std::string message = "'" + variable->name + "' is " +
                                      std::string(nameOf(variable->type)) + ", but '" +
                                      channel->name + "' is " + std::string(nameOf(wire));
                if (isNumber(from) && isNumber(to)) message += "; add SCALE to convert it";
                error(link.variable.pos, "ATP0710", message);
                return;
            }
        }
        if (link.fallback) {
            // Inputs fall back to a value of the variable, and outputs to one on the wire.
            if (std::holds_alternative<Reference>(*link.fallback)) {
                error(positionOf(*link.fallback), "ATP0704",
                      "ELSE needs a constant, such as 0 or FALSE");
            } else if (link.isOutput || variable != nullptr) {
                const LiteralProblem problem =
                    checkLiteral(*link.fallback, link.isOutput ? wire : variable->type);
                if (!problem.id.empty()) {
                    error(positionOf(*link.fallback), problem.id, problem.message);
                }
            }
        }
        if (variable != nullptr) {
            links_.push_back({io.program.name, variable->name, channel->name, wire, link});
        }
    }

    const HardwareFile& file_;
    const std::vector<ProgramInterface>* programs_;
    Diagnostics& diagnostics_;
    const HardwareTarget* target_ = nullptr;
    std::map<std::string, Channel> channels_;     // Of modules and devices, by upper-case name.
    std::map<int, std::string> slots_;            // The module in each slot.
    std::map<std::string, std::string> outputs_;  // Which point writes a Modbus address.
    std::map<std::string, Reference> drivers_;    // Which variable drives an output channel.
    std::map<std::string, SourcePos> fed_;        // Variables that come from an input.
    std::map<std::string, bool> directions_;      // Whether a channel is used as an output.
    std::vector<ResolvedLink> links_;
};

}  // namespace

// ---------------------------------------------------------------------------

std::vector<ProgramInterface> programInterfaces(const SourceFile& file,
                                                const std::string& fileName) {
    std::vector<ProgramInterface> result;
    for (const Program& program : file.programs) {
        if (program.name.empty()) continue;
        const std::set<std::string> written = writtenVariables(program);
        ProgramInterface interface{program.name, fileName, {}};
        for (const Declaration& declaration : program.declarations) {
            ElementaryType type{};
            if (!findElementaryType(declaration.typeName, type)) continue;
            for (const Reference& name : declaration.names) {
                interface.variables.push_back(
                    {name.name, type, written.count(toUpper(name.name)) != 0});
            }
        }
        result.push_back(std::move(interface));
    }
    return result;
}

HardwareFile analyzeHardware(std::string_view source,
                             const std::vector<ProgramInterface>* programs,
                             Diagnostics& diagnostics) {
    HardwareFile file = HardwareParser(source, diagnostics).parse();
    HardwareChecker checker(file, programs, diagnostics);
    checker.check();
    file.links = checker.takeLinks();
    return file;
}

// ---------------------------------------------------------------------------
// Templates

namespace {

// Hands out the channels of a target in order.
class ChannelPicker {
public:
    explicit ChannelPicker(const HardwareTarget& target) {
        const auto add = [this](const std::string& owner, const ChannelRange& range) {
            if (range.last < range.first) free_.push_back({owner + "." + range.prefix, range});
            for (int i = range.first; i <= range.last; ++i) {
                free_.push_back({owner + "." + range.prefix + std::to_string(i), range});
            }
        };
        for (const ChannelRange& range : target.channels) add("Local", range);
        if (!target.channels.empty()) return;
        // The modules that the template adds.
        add("DigitalIn", {"I", 1, 8, true, false, false, false});
        add("DigitalOut", {"Q", 1, 8, false, true, false, false});
        add("AnalogIn", {"AI", 1, 4, false, false, true, false});
        add("AnalogOut", {"AQ", 1, 4, false, false, false, true});
    }

    // Returns "" if none is left.
    std::string take(bool isOutput, bool isAnalog) {
        for (auto channel = free_.begin(); channel != free_.end(); ++channel) {
            const ChannelRange& range = channel->range;
            const bool fits = isOutput ? (isAnalog ? range.analogOut : range.digitalOut)
                                       : (isAnalog ? range.analogIn : range.digitalIn);
            if (!fits) continue;
            const std::string name = channel->name;
            free_.erase(channel);
            return name;
        }
        return "";
    }

private:
    struct Free {
        std::string name;
        ChannelRange range;
    };
    std::vector<Free> free_;
};

std::string comment(const std::string& text) {
    std::string result = "    // ";
    for (char c : text) result += c == '\n' ? std::string("\n    // ") : std::string(1, c);
    return result + "\n";
}

// "StartPB   " so that the arrows line up.
std::string padded(const std::string& text, std::size_t width) {
    return text + std::string(width > text.size() ? width - text.size() : 0, ' ');
}

}  // namespace

std::string hardwareTemplate(const HardwareTarget& target, const std::string& name,
                             const std::vector<ProgramInterface>& programs) {
    std::string text = "// Hardware for " + std::string(target.title) +
                       ". Programs stay the same on every controller;\n"
                       "// everything about this one goes here (spec/hardware.md).\n\n"
                       "HARDWARE " +
                       name + " : " + target.name + "\n\n" + comment(target.notes) + "\n";

    text += "    TASK MainTask\n"
            "        EVERY    := T#10ms;\n"
            "        WATCHDOG := T#100ms;\n";
    for (const ProgramInterface& program : programs) text += "        RUN " + program.name + ";\n";
    text += "    END_TASK\n\n";

    if (std::string(target.name) != "SIMULATOR") {
        text += "    // Remove the \"//\" to set the network address.\n"
                "    // ETHERNET Lan\n"
                "    //     ADDRESS := '192.168.1.10';\n"
                "    //     SUBNET  := '255.255.255.0';\n"
                "    //     GATEWAY := '192.168.1.1';\n"
                "    // END_ETHERNET\n\n";
    }
    if (target.channels.empty()) {
        text += "    // Change these to match the rack.\n";
        const bool hasParts = targetOfPart("UR20-") == target.name;
        struct Suggestion {
            const char* name;
            const char* type;
            const char* part;
            const char* setting;
        };
        constexpr Suggestion modules[] = {
            {"DigitalIn", "DIGITAL_IN", "UR20-8DI-P-2W", ""},
            {"DigitalOut", "DIGITAL_OUT", "UR20-8DO-P", ""},
            {"AnalogIn", "ANALOG_IN", "UR20-4AI-UI-16", "        RANGE    := MA_4_20;\n"},
            {"AnalogOut", "ANALOG_OUT", "UR20-4AO-UI-16", "        RANGE    := MA_4_20;\n"}};
        int slot = 0;
        for (const Suggestion& module : modules) {
            const std::string part = module.part;
            text += "    MODULE " + std::string(module.name) + " : " + module.type +
                    "\n        SLOT     := " + std::to_string(++slot) + ";\n" +
                    (hasParts ? "        PART     := '" + part + "';\n"
                              : "        CHANNELS := " + std::string(1, part[5]) + ";\n") +
                    module.setting + "    END_MODULE\n\n";
        }
    }

    ChannelPicker channels(target);
    for (const ProgramInterface& program : programs) {
        text += "    // Suggestions only. Check each one against the drawings, then remove its "
                "\"//\".\n"
                "    // Variables that are not inputs or outputs can be deleted from this list.\n"
                "    IO " +
                program.name + "\n";
        std::size_t width = 0;
        for (const auto& variable : program.variables) {
            width = std::max(width, variable.name.size());
        }
        for (bool isOutput : {false, true}) {
            for (const auto& variable : program.variables) {
                if (variable.isWritten != isOutput || variable.type == ElementaryType::Time) {
                    continue;
                }
                const bool isAnalog = variable.type != ElementaryType::Bool;
                const std::string channel = channels.take(isOutput, isAnalog);
                text += "        // " + padded(variable.name, width) + (isOutput ? " -> " : " <- ");
                if (channel.empty()) {
                    text += "?;  // No channel of this kind is left.\n";
                    continue;
                }
                // Terminals are in volts or milliamps, as REAL.
                const bool needsScale = isAnalog && (isOutput || !isReal(variable.type));
                text += channel;
                if (needsScale) {
                    text += isOutput ? " SCALE 0..100 TO 0.0..10.0" : " SCALE 0.0..10.0 TO 0..100";
                }
                text += ";\n";
            }
        }
        text += "    END_IO\n\n";
    }
    return text + "END_HARDWARE\n";
}

}  // namespace atropos
