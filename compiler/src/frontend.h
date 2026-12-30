// The whole front end in one call: parse, then check.
#pragma once

#include <string_view>

#include "ast.h"
#include "diagnostic.h"

namespace atropos {

SourceFile analyze(std::string_view source, Diagnostics& diagnostics);

}  // namespace atropos
