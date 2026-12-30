// Checks that go beyond syntax but do not need declared variables or types.
#pragma once

#include "ast.h"
#include "diagnostic.h"

namespace atropos {

void check(const SourceFile& file, Diagnostics& diagnostics);

}  // namespace atropos
