#include "frontend.h"

#include "check.h"
#include "parser.h"

namespace atropos {

SourceFile analyze(std::string_view source, Diagnostics& diagnostics) {
    Parser parser(source, diagnostics);
    SourceFile file = parser.parseFile();
    check(file, diagnostics);  // Also runs after syntax errors, on what did parse.
    return file;
}

}  // namespace atropos
