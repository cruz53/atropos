// The hardware file: which controller a project runs on, how it is set up, and which
// variable each input and output belongs to (spec/hardware.md).
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "ast.h"
#include "diagnostic.h"
#include "types.h"

namespace atropos {

constexpr std::string_view kHardwareExtension = "hardware";

// ---------------------------------------------------------------------------
// Syntax tree

struct TextLiteral {
    std::string text;  // Without the quotes.
    SourcePos pos;
    bool isClosed = true;  // If not, that is already reported.
};

// ADDRESS := '192.168.1.20';   A Reference is a word, such as EVEN, or a name.
struct HardwareSetting {
    std::string name;  // Upper case.
    SourcePos pos;
    std::variant<TextLiteral, Value> value;
};

// IN ValveOpen : BOOL AT DISCRETE_INPUT 0;
struct HardwarePoint {
    std::string name;
    SourcePos pos;
    bool isOutput = false;
    std::string typeName;
    SourcePos typePos;
    std::string area;  // Upper case.
    SourcePos areaPos;
    NumberLiteral address;
};

// TASK, ETHERNET, SERIAL, MODULE, or DEVICE.
struct HardwareSection {
    std::string keyword;  // Upper case.
    std::string name;
    SourcePos pos;
    std::string type;  // Upper case. Only a MODULE or DEVICE has one.
    SourcePos typePos;
    std::vector<HardwareSetting> settings;
    std::vector<Reference> programs;    // Of a TASK, in the order they run.
    std::vector<HardwarePoint> points;  // Of a DEVICE.
};

// SCALE 0.0..10.0 TO 0.0..250.0
struct HardwareScale {
    SourcePos pos;
    NumberLiteral fromLow, fromHigh, toLow, toHigh;
};

// StartPB <- Local.I1;   or   Motor -> Local.Q1;
struct HardwareLink {
    Reference variable;
    Reference channel;
    bool isOutput = false;
    bool isInverted = false;
    std::optional<HardwareScale> scale;
    std::optional<Value> fallback;  // After ELSE.
};

// The same, after checking: with the names as declared, and the type on the wire.
struct ResolvedLink {
    std::string program;
    std::string variable;
    std::string channel;  // Local.I1
    ElementaryType channelType = ElementaryType::Bool;
    HardwareLink source;
};

struct HardwareIo {
    Reference program;
    std::vector<HardwareLink> links;
};

struct HardwareFile {
    std::string name;
    SourcePos pos;
    std::string target;  // Upper case.
    SourcePos targetPos;
    std::vector<HardwareSection> sections;
    std::vector<HardwareIo> io;
    std::vector<ResolvedLink> links;  // Only those without mistakes.
};

// ---------------------------------------------------------------------------
// Targets

// A run of channels with the same abilities: I1 to I8.
// D0 to D13. If 'last' is less than 'first', the prefix is the whole name of one channel.
struct ChannelRange {
    const char* prefix;
    int first;
    int last;
    bool digitalIn;
    bool digitalOut;
    bool analogIn;
    bool analogOut;
};

struct HardwareTarget {
    const char* name;   // As written after HARDWARE Name :
    const char* title;  // For menus.
    std::vector<ChannelRange> channels;  // Built in, and read through Local.
    bool hasModules;                     // I/O modules can be added.
    const char* notes;                   // For the template: lines about wiring.
};

const std::vector<HardwareTarget>& hardwareTargets();
const HardwareTarget* findHardwareTarget(std::string_view name);

// ---------------------------------------------------------------------------
// Checks and templates

// What a hardware file needs to know about a Program.
struct ProgramInterface {
    struct Variable {
        std::string name;  // As declared.
        ElementaryType type;
        bool isWritten = false;  // Somewhere in the Program.
    };
    std::string name;
    std::string fileName;
    std::vector<Variable> variables;  // Not function blocks.
};

std::vector<ProgramInterface> programInterfaces(const SourceFile& file,
                                                const std::string& fileName);

// Parses and checks. If 'programs' is null, they are not known, and names are not
// checked against them.
HardwareFile analyzeHardware(std::string_view source,
                             const std::vector<ProgramInterface>* programs,
                             Diagnostics& diagnostics);

// A hardware file to start from. It runs every Program, and suggests a channel for each
// variable in a comment. Nothing is connected until the user removes the "//".
std::string hardwareTemplate(const HardwareTarget& target, const std::string& name,
                             const std::vector<ProgramInterface>& programs);

}  // namespace atropos
