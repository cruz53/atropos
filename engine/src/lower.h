// Turns syntax trees into the common form.
#pragma once

#include "ast.h"
#include "ir.h"

namespace atropos {

// The Program must have no errors.
void lowerProgram(const Program& program, ir::Module& module);

ir::Module makeModule();  // Empty, apart from the slot for the time.

// A literal as a value of a type. It must fit, which the checks have made sure of.
ir::Cell cellOf(const Value& literal, ElementaryType type);

}  // namespace atropos
