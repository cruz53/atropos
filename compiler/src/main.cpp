// atroposc: the Atropos command-line compiler.
//
//   atroposc check FILE   report errors and warnings
//   atroposc ast FILE     print the syntax tree as JSON
//   atroposc hardware TARGET FOLDER   print a hardware file for the programs in a folder
//   atroposc build FILE   write C++ for the controller of a hardware file
//
// Settings come from the nearest atropos.project file, in the folder of FILE or above.
//
// Exit code: 0 success (warnings allowed), 1 errors in the source or the settings,
// 2 bad command line or unreadable file.
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "ast_json.h"
#include "frontend.h"
#include "generate.h"
#include "hardware.h"
#include "project.h"
#include "settings.h"

namespace {

bool readFile(const std::string& name, std::string& text) {
    std::ifstream input(name, std::ios::binary);
    if (!input) {
        std::cerr << "atroposc: cannot open '" << name << "'\n";
        return false;
    }
    text.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    if (input.bad()) {
        std::cerr << "atroposc: cannot read '" << name << "'\n";
        return false;
    }
    return true;
}

void print(const std::string& fileName, const atropos::Diagnostics& diagnostics) {
    for (const atropos::Diagnostic& diagnostic : diagnostics.sorted()) {
        std::cerr << atropos::format(fileName, diagnostic) << "\n";
    }
}

int printTemplate(const std::string& targetName, const std::string& folder) {
    const atropos::HardwareTarget* target = atropos::findHardwareTarget(targetName);
    if (target == nullptr) {
        std::cerr << "atroposc: '" << targetName << "' is not a known controller; use one of:\n";
        for (const atropos::HardwareTarget& known : atropos::hardwareTargets()) {
            std::cerr << "  " << known.name << "\n";
        }
        return 2;
    }
    std::cout << atropos::hardwareTemplate(*target, "Machine",
                                           atropos::readProjectPrograms(folder).programs);
    return 0;
}

// A hardware file with the programs beside it.
struct Project {
    atropos::HardwareFile hardware;
    atropos::ProjectPrograms programs;
};

// Returns false if one of the programs has errors.
bool readProject(const std::string& fileName, const std::string& source, Project& result,
                 atropos::Diagnostics& diagnostics) {
    result.programs = atropos::readProjectPrograms(atropos::folderOf(fileName));
    const atropos::ProjectPrograms& project = result.programs;
    result.hardware = atropos::analyzeHardware(source, &project.programs, diagnostics);
    for (const auto& problem : project.problems) {
        std::cerr << "atroposc: check " << problem.fileName << " first: " << problem.message
                  << "\n";
    }
    return project.problems.empty();
}

// Writes the code to a folder named "generated" beside the hardware file.
int writeCode(const std::string& fileName, const Project& project,
              const atropos::ProjectSettings& settings) {
    std::vector<const atropos::SourceFile*> files;
    for (const auto& source : project.programs.sources) files.push_back(&source.file);
    const atropos::GeneratedProject code =
        atropos::generateProject(files, project.hardware, settings);
    for (const auto& problem : code.problems) {
        std::cerr << fileName << ":" << problem.pos.line << ":" << problem.pos.column
                  << ": error: " << problem.message << "\n";
    }
    if (!code.problems.empty()) return 1;
    std::string folder;
    const std::string problem = atropos::writeProject(code, atropos::folderOf(fileName), folder);
    if (!problem.empty()) {
        std::cerr << "atroposc: " << problem << "\n";
        return 2;
    }
    std::cout << folder << "\n";
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 4 && std::string(argv[1]) == "hardware") return printTemplate(argv[2], argv[3]);
    const std::string command = argc == 3 ? argv[1] : "";
    if (command != "check" && command != "ast" && command != "build") {
        std::cerr << "usage: atroposc check FILE\n"
                     "       atroposc ast FILE\n"
                     "       atroposc hardware TARGET FOLDER\n"
                     "       atroposc build FILE.hardware\n";
        return 2;
    }

    const std::string fileName = argv[2];
    std::string source;
    if (!readFile(fileName, source)) return 2;

    atropos::Diagnostics settingsDiagnostics;
    atropos::ProjectSettings projectSettings;
    const std::string projectFile = atropos::findProjectFile(fileName);
    if (!projectFile.empty()) {
        std::string settings;
        if (!readFile(projectFile, settings)) return 2;
        projectSettings = atropos::parseSettings(settings, settingsDiagnostics);
        print(projectFile, settingsDiagnostics);
    }

    atropos::Diagnostics diagnostics;
    const bool isHardware = atropos::isHardwareFile(fileName);
    if (isHardware && command == "ast") {
        std::cerr << "atroposc: a hardware file has no syntax tree to print\n";
        return 2;
    }
    if (!isHardware && command == "build") {
        std::cerr << "atroposc: build needs a hardware file, which says what the controller is\n";
        return 2;
    }
    atropos::SourceFile file;
    Project project;
    if (isHardware) {
        if (!readProject(fileName, source, project, diagnostics)) return 1;
    } else {
        file = atropos::analyze(source, diagnostics);
    }
    print(fileName, diagnostics);

    const int errors = diagnostics.errorCount() + settingsDiagnostics.errorCount();
    if (errors > 0) {
        std::cerr << errors << " error(s), " << diagnostics.warningCount() << " warning(s)\n";
        return 1;
    }
    if (command == "ast") std::cout << atropos::toJson(file);
    if (command == "build") return writeCode(fileName, project, projectSettings);
    return 0;
}
