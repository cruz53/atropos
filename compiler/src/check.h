// Checks the meaning of a parsed file: names, types, and block inputs.
#pragma once

#include "ast.h"
#include "diagnostic.h"

namespace atropos {

void check(const SourceFile& file, Diagnostics& diagnostics);

}  // namespace atropos
