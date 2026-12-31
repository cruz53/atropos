// atroposc: the Atropos command-line compiler.
//
//   atroposc check FILE   report errors and warnings
//   atroposc ast FILE     print the syntax tree as JSON
//   atroposc hardware TARGET FOLDER   print a hardware file for the programs in a folder
//
// Settings come from the nearest atropos.project file, in the folder of FILE or above.
//
// Exit code: 0 success (warnings allowed), 1 errors in the source or the settings,
// 2 bad command line or unreadable file.
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "ast_json.h"
#include "frontend.h"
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

// Checks a hardware file against the programs beside it. Returns false if one of them
// has errors.
bool checkHardware(const std::string& fileName, const std::string& source,
                   atropos::Diagnostics& diagnostics) {
    const atropos::ProjectPrograms project =
        atropos::readProjectPrograms(atropos::folderOf(fileName));
    atropos::analyzeHardware(source, &project.programs, diagnostics);
    for (const auto& problem : project.problems) {
        std::cerr << "atroposc: check " << problem.fileName << " first: " << problem.message
                  << "\n";
    }
    return project.problems.empty();
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 4 && std::string(argv[1]) == "hardware") return printTemplate(argv[2], argv[3]);
    const std::string command = argc == 3 ? argv[1] : "";
    if (command != "check" && command != "ast") {
        std::cerr << "usage: atroposc check FILE\n"
                     "       atroposc ast FILE\n"
                     "       atroposc hardware TARGET FOLDER\n";
        return 2;
    }

    const std::string fileName = argv[2];
    std::string source;
    if (!readFile(fileName, source)) return 2;

    atropos::Diagnostics settingsDiagnostics;
    const std::string projectFile = atropos::findProjectFile(fileName);
    if (!projectFile.empty()) {
        std::string settings;
        if (!readFile(projectFile, settings)) return 2;
        atropos::parseSettings(settings, settingsDiagnostics);
        print(projectFile, settingsDiagnostics);
    }

    atropos::Diagnostics diagnostics;
    const bool isHardware = atropos::isHardwareFile(fileName);
    if (isHardware && command == "ast") {
        std::cerr << "atroposc: a hardware file has no syntax tree to print\n";
        return 2;
    }
    atropos::SourceFile file;
    if (isHardware) {
        if (!checkHardware(fileName, source, diagnostics)) return 1;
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
    return 0;
}
