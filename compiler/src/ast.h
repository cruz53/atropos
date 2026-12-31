// Syntax tree: the structure of a source file after parsing.
//
// The tree records what a rung contains and how it is connected. Parentheses are
// not stored, because the shape of the tree already says what they said.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "diagnostic.h"

namespace atropos {

// A variable or a member of one: Motor, Timer1.Q
struct Reference {
    std::string name;  // Full dotted name, with the case used in the source.
    SourcePos pos;
};

struct NumberLiteral {
    std::string text;  // Kept as written; the type system will decide its type.
    SourcePos pos;
};

struct TimeLiteral {
    std::string text;
    std::int64_t nanoseconds = 0;
    SourcePos pos;
};

struct BoolLiteral {
    bool value = false;
    SourcePos pos;
};

using Value = std::variant<Reference, NumberLiteral, TimeLiteral, BoolLiteral>;

inline SourcePos positionOf(const Value& value) {
    return std::visit([](const auto& node) { return node.pos; }, value);
}

// PT := T#3s
struct Parameter {
    std::string name;  // Upper case.
    SourcePos pos;
    Value value;
};

// Timer1:TON(PT := T#3s)
struct FunctionBlockCall {
    std::string instance;
    std::string type;  // Upper case.
    SourcePos pos;
    SourcePos typePos;
    std::vector<Parameter> parameters;
};

// Var is normally open, !Var is normally closed.
struct Contact {
    Reference variable;
    bool normallyClosed = false;
};

// GT(TankTemp, 80.0)
struct Comparison {
    std::string name;  // Upper case.
    SourcePos pos;
    Value left;
    Value right;
};

struct Expression;

// One step of a chain: a term joined to everything before it.
struct Link {
    enum class Kind { Series, Parallel };  // & or |
    Kind kind;
    std::unique_ptr<Expression> term;
};

// A & B | C is a chain: first A, then "series B", then "parallel C". Each link
// applies to the whole structure built so far (spec/ladder.md 4.1).
//
// A chain is a flat list, so a long rung does not make a deep tree. Only
// parentheses add depth.
struct Chain {
    std::unique_ptr<Expression> first;
    std::vector<Link> links;  // Never empty.
};

struct Expression {
    std::variant<Contact, Comparison, FunctionBlockCall, Chain> node;
};

struct Coil {
    enum class Kind { Normal, Set, Reset };
    Reference variable;
    Kind kind = Kind::Normal;
};

// MOVE(FlowTotal, HMI_Display)
struct MoveAction {
    SourcePos pos;
    Value source;
    Reference destination;
};

using Target = std::variant<Coil, MoveAction, FunctionBlockCall>;

struct Rung {
    std::string name;
    SourcePos pos;
    SourcePos end;  // Just past the ';'.
    // Null if the rung has a syntax error. The rung is kept so that tools can still
    // show where it is.
    std::unique_ptr<Expression> condition;
    std::vector<Target> targets;
};

struct LadderBody {
    std::string name;
    SourcePos pos;
    std::vector<Rung> rungs;
};

// StartPB, StopPB : BOOL;   or   Speed : INT := 100;
struct Declaration {
    std::vector<Reference> names;
    std::string typeName;  // With the case used in the source.
    SourcePos typePos;
    std::optional<Value> initialValue;  // Always a literal.
};

struct Program {
    std::string name;
    SourcePos pos;
    std::vector<Declaration> declarations;
    std::vector<LadderBody> bodies;  // In execution order.
};

struct SourceFile {
    std::vector<Program> programs;
};

}  // namespace atropos
