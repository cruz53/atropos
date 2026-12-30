// atroposc: the Atropos command-line compiler.
//
//   atroposc check FILE   report errors and warnings
//   atroposc ast FILE     print the syntax tree as JSON
//
// Exit code: 0 success (warnings allowed), 1 errors in the source,
// 2 bad command line or unreadable file.
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "ast_json.h"
#include "frontend.h"

int main(int argc, char** argv) {
    const std::string command = argc == 3 ? argv[1] : "";
    if (command != "check" && command != "ast") {
        std::cerr << "usage: atroposc check FILE\n"
                     "       atroposc ast FILE\n";
        return 2;
    }

    const std::string fileName = argv[2];
    std::ifstream input(fileName, std::ios::binary);
    if (!input) {
        std::cerr << "atroposc: cannot open '" << fileName << "'\n";
        return 2;
    }
    const std::string source{std::istreambuf_iterator<char>(input),
                             std::istreambuf_iterator<char>()};
    if (input.bad()) {
        std::cerr << "atroposc: cannot read '" << fileName << "'\n";
        return 2;
    }

    atropos::Diagnostics diagnostics;
    const atropos::SourceFile file = atropos::analyze(source, diagnostics);
    for (const atropos::Diagnostic& diagnostic : diagnostics.sorted()) {
        std::cerr << atropos::format(fileName, diagnostic) << "\n";
    }
    if (diagnostics.hasErrors()) {
        std::cerr << diagnostics.errorCount() << " error(s), " << diagnostics.warningCount()
                  << " warning(s)\n";
        return 1;
    }
    if (command == "ast") std::cout << atropos::toJson(file);
    return 0;
}
