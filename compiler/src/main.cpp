// atroposc: the Atropos command-line compiler.
//
//   atroposc check FILE   report errors and warnings
//   atroposc ast FILE     print the syntax tree as JSON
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

}  // namespace

int main(int argc, char** argv) {
    const std::string command = argc == 3 ? argv[1] : "";
    if (command != "check" && command != "ast") {
        std::cerr << "usage: atroposc check FILE\n"
                     "       atroposc ast FILE\n";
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
    const atropos::SourceFile file = atropos::analyze(source, diagnostics);
    print(fileName, diagnostics);

    const int errors = diagnostics.errorCount() + settingsDiagnostics.errorCount();
    if (errors > 0) {
        std::cerr << errors << " error(s), " << diagnostics.warningCount() << " warning(s)\n";
        return 1;
    }
    if (command == "ast") std::cout << atropos::toJson(file);
    return 0;
}
