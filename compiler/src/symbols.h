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

// The type of a variable, a block instance, a chart step, or a member of one.
struct Type {
    enum class Kind {
        Unknown,  // Already reported, so later checks stay quiet about it.
        Elementary,
        Block,
        Step,
    };
    Kind kind = Kind::Unknown;
    ElementaryType elementary = ElementaryType::Bool;
    const StandardFunctionBlock* block = nullptr;

    bool isUnknown() const { return kind == Kind::Unknown; }
    bool isBlock() const { return kind == Kind::Block; }
    bool isStep() const { return kind == Kind::Step; }
    bool isBool() const { return isElementary() && elementary == ElementaryType::Bool; }
    bool isElementary() const { return kind == Kind::Elementary; }
};

Type elementaryType(ElementaryType type);

std::string nameOf(const Type& type);

// For messages: "a TON", "an INT", "an R_TRIG".
std::string withArticle(const std::string& typeName);

class SymbolTable {
public:
    // Reads the declarations and the chart steps, reporting duplicates, unknown
    // types, and bad initial values.
    SymbolTable(const Program& program, Diagnostics& diagnostics);

    // The type a reference has. Reports a problem and returns Unknown if it has none.
    Type resolve(const Reference& reference);

    // Wires exist only inside one FBD network, below the line that creates them.
    void beginNetwork(const FbdNetwork& network);
    void addWire(const std::string& name, SourcePos pos, const Type& type);
    void endNetwork();
    bool isWire(const std::string& name) const;

private:
    struct Symbol {
        std::string name;  // As declared.
        SourcePos pos;
        Type type;
        bool isWire = false;
    };

    void declare(const Declaration& declaration);
    Type declaredType(const Declaration& declaration);
    std::string suggestionFor(const std::string& name) const;

    Diagnostics& diagnostics_;
    std::map<std::string, Symbol> symbols_;  // Keyed by upper-case name.
    std::set<std::string> reported_;         // Undeclared names already reported.
    std::map<std::string, int> comingWires_;  // Wires of this network and their lines.
};

}  // namespace atropos
