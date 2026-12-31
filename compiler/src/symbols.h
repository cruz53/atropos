// Symbol table: the variables declared in one Program, and what a name refers to.
#pragma once

#include <map>
#include <set>
#include <string>

#include "ast.h"
#include "catalog.h"
#include "diagnostic.h"
#include "types.h"

namespace atropos {

// The type of a variable, a block instance, or a block pin.
struct Type {
    enum class Kind {
        Unknown,  // Already reported, so later checks stay quiet about it.
        Elementary,
        Block,
    };
    Kind kind = Kind::Unknown;
    ElementaryType elementary = ElementaryType::Bool;
    const StandardFunctionBlock* block = nullptr;

    bool isUnknown() const { return kind == Kind::Unknown; }
    bool isBlock() const { return kind == Kind::Block; }
    bool isElementary() const { return kind == Kind::Elementary; }
};

std::string nameOf(const Type& type);

// For messages: "a TON", "an INT", "an R_TRIG".
std::string withArticle(const std::string& typeName);

class SymbolTable {
public:
    // Reads the declarations, reporting duplicates, unknown types, and bad
    // initial values.
    SymbolTable(const Program& program, Diagnostics& diagnostics);

    // The type a reference has. Reports a problem and returns Unknown if it has none.
    Type resolve(const Reference& reference);

private:
    struct Symbol {
        std::string name;  // As declared.
        SourcePos pos;
        Type type;
    };

    void declare(const Declaration& declaration);
    Type declaredType(const Declaration& declaration);
    std::string suggestionFor(const std::string& name) const;

    Diagnostics& diagnostics_;
    std::map<std::string, Symbol> symbols_;  // Keyed by upper-case name.
    std::set<std::string> reported_;         // Undeclared names already reported.
};

}  // namespace atropos
