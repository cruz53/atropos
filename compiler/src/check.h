// Checks the meaning of a parsed file: names, types, and block inputs.
#pragma once

#include <set>
#include <string>

#include "ast.h"
#include "diagnostic.h"

namespace atropos {

void check(const SourceFile& file, Diagnostics& diagnostics);

// Every variable that something in the Program writes to, in upper case.
std::set<std::string> writtenVariables(const Program& program);

}  // namespace atropos
