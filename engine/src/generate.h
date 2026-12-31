// Writes a project as C++ for a controller (spec/code-generation.md).
#pragma once

#include <string>
#include <vector>

#include "ast.h"
#include "hardware.h"
#include "atropos/arithmetic.h"
#include "ir.h"
#include "settings.h"

namespace atropos {

struct GeneratedFile {
    std::string path;  // Inside the folder of the project, with '/' between the parts.
    std::string text;
};

struct GeneratedProject {
    std::string folder;                 // Its name, not a path.
    std::vector<GeneratedFile> files;   // Empty if there are problems.
    struct Problem {
        SourcePos pos;  // In the hardware file. Line 0 if it is about the whole project.
        std::string message;
    };
    std::vector<Problem> problems;
};

// The controllers that code can be made for so far.
bool canGenerateFor(const std::string& target);

// The files must have no errors.
GeneratedProject generateProject(const std::vector<const SourceFile*>& files,
                                 const HardwareFile& hardware, const ProjectSettings& settings);

// Writes the files to generated/Name beside the hardware file, and gives the path of that
// folder. Returns why it did not work, or nothing. Files that are already right are left
// alone, and nothing else in the folder is touched.
std::string writeProject(const GeneratedProject& project, const std::string& parentFolder,
                         std::string& folder);

// The logic by itself: the variables, a function for each Program, and the runner. This is
// the part that does not depend on the controller.
std::string generateLogic(const ir::Module& module, runtime::Overflow overflow);

// What a variable is called in that code: Tank_.StartPB_
std::string cppNameOf(const ir::Module& module, ir::Slot slot);

}  // namespace atropos
