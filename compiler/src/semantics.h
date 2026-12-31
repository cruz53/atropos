// What the checks of all four languages share: the names of one Program, and the
// rules for using them. Each language has its own check_*.cpp file.
#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

#include "ast.h"
#include "diagnostic.h"
#include "functions.h"
#include "symbols.h"

namespace atropos {

// Reports the second and later use of a name within one scope.
class UniqueNames {
public:
    UniqueNames(std::string what, Diagnostics& diagnostics);
    void add(const std::string& name, SourcePos pos);

private:
    std::string what_;
    Diagnostics& diagnostics_;
    std::map<std::string, SourcePos> seen_;
};

class Semantics {
public:
    Semantics(const Program& program, Diagnostics& diagnostics)
        : symbols(program, diagnostics), diagnostics(diagnostics) {}

    SymbolTable symbols;
    Diagnostics& diagnostics;

    // Logic inside a chart action or an ST condition does not run on every scan.
    bool isConditional = false;

    std::set<std::string> written;  // Every variable written so far, in upper case.

    // ----- Reading

    TypedValue read(const Value& value);
    void requireBool(const Reference& variable, const std::string& use);

    // ----- Writing

    // How a language writes a variable. Decides which double writes are suspicious.
    enum class Write {
        EveryScan,  // A normal coil, an FBD output, or the '->' of a chart step.
        Latch,      // A set or reset coil.
        Other,      // An assignment or MOVE, or anything conditional.
    };
    // False, after reporting it, if this is not a variable that can be written.
    bool requireWritable(const Reference& variable);
    void noteWrite(const Reference& variable, Write write);
    // Can the value be stored in something of this type?
    void checkStore(const TypedValue& value, ElementaryType to, const std::string& destination);

    // ----- Function blocks

    // Checks the type name. Null, after reporting it, if it is not a known block.
    const StandardFunctionBlock* findBlock(const std::string& type, SourcePos pos);
    void checkInstance(const std::string& instance, SourcePos pos,
                       const StandardFunctionBlock& block);
    // The type of an input, or null after reporting that there is no such input.
    const Pin* findInput(const StandardFunctionBlock& block, const std::string& name,
                         SourcePos pos, bool includePowerInput);

    void report(const std::vector<Problem>& problems);

private:
    struct WriteUse {
        SourcePos pos;        // The first write that matters.
        bool anyEveryScan;
    };
    std::map<std::string, WriteUse> writes_;  // Keyed by upper-case name.
    std::map<std::string, SourcePos> calls_;  // Keyed by upper-case instance name.
};

void checkLadder(const LadderBody& body, Semantics& semantics);
void checkStructuredText(const StBody& body, Semantics& semantics);
void checkFunctionBlockDiagram(const FbdBody& body, Semantics& semantics);
void checkSequentialFunctionChart(const SfcBody& body, Semantics& semantics);

// A contact expression that is not in a rung: a transition or reset condition.
void checkCondition(const Expression& expression, Semantics& semantics);

}  // namespace atropos
