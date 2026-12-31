// Project settings: choices that change how a program behaves
// (spec/project-settings.md). They are kept in a text file with the source, so that
// they are reviewed and versioned like the rest of the program.
#pragma once

#include <string>
#include <string_view>

#include "diagnostic.h"

namespace atropos {

// The name of the settings file. It applies to the sources in its folder and below.
constexpr std::string_view kProjectFileName = "atropos.project";

// What happens when a whole number goes past the end of its type.
enum class IntegerOverflow {
    Wrap,   // It wraps around, and a fault is recorded.
    Hold,   // It stays at the limit, and a fault is recorded.
    Fault,  // The program stops with a fault.
};

struct ProjectSettings {
    IntegerOverflow integerOverflow = IntegerOverflow::Wrap;
};

std::string_view nameOf(IntegerOverflow value);  // As written in the file: "wrap".

// Settings that are missing or wrong keep their defaults.
ProjectSettings parseSettings(const std::string& text, Diagnostics& diagnostics);

// Returns the text of the file with one setting changed or added. Everything else in
// it, comments included, stays as it is.
std::string withSetting(const std::string& text, const std::string& section,
                        const std::string& key, const std::string& value);

// Looks in the folder of a source file, and then in each folder above it. Returns an
// empty string if there is no settings file.
std::string findProjectFile(const std::string& sourcePath);

}  // namespace atropos
