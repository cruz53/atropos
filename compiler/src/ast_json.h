// Writes the syntax tree as JSON, for tools and for inspection.
#pragma once

#include <string>

#include "ast.h"

namespace atropos {

std::string toJson(const SourceFile& file);

}  // namespace atropos
