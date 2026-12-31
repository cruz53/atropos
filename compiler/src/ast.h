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
    // Where a single element is in the source, or a whole condition. Not set for a
    // group in parentheses.
    SourcePos pos;
    SourcePos end;  // Just past the last character.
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

// ---------------------------------------------------------------------------
// Structured Text

struct StExpression;
using StExpressionPtr = std::unique_ptr<StExpression>;

// -Speed or NOT Running
struct StNegation {
    enum class Kind { Minus, Not };
    Kind kind;
    StExpressionPtr operand;
};

struct StOperationStep {
    std::string op;  // Upper case: "+", "MOD", "<=", "AND".
    SourcePos pos;
    StExpressionPtr operand;
};

// A + B - C: the first operand, then each step in turn, left to right. All the
// steps have the same precedence. Like a ladder chain, this is a flat list, so a
// long sum does not make a deep tree.
struct StOperation {
    StExpressionPtr first;
    std::vector<StOperationStep> steps;  // Never empty.
};

// MAX(A, B)
struct StFunctionCall {
    std::string name;  // Upper case.
    std::vector<StExpressionPtr> arguments;
};

struct StExpression {
    SourcePos pos;
    std::variant<Value, StNegation, StOperation, StFunctionCall> node;
};

struct StStatement;
using StStatements = std::vector<std::unique_ptr<StStatement>>;

struct StAssignment {
    Reference target;
    StExpressionPtr value;
};

struct StParameter {
    std::string name;  // Upper case.
    SourcePos pos;
    StExpressionPtr value;
};

// Timer1(IN := Run, PT := T#3s);
struct StBlockCall {
    std::string instance;
    std::vector<StParameter> parameters;
};

struct StIf {
    struct Branch {
        StExpressionPtr condition;  // Null if it has a syntax error.
        StStatements statements;
    };
    std::vector<Branch> branches;  // IF, then each ELSIF.
    StStatements otherwise;
};

struct StCase {
    struct Label {
        NumberLiteral low;
        NumberLiteral high;  // The same as low, unless it is a range.
    };
    struct Branch {
        std::vector<Label> labels;
        StStatements statements;
    };
    StExpressionPtr selector;  // Null if it has a syntax error.
    std::vector<Branch> branches;
    StStatements otherwise;
};

struct StFor {
    Reference variable;
    StExpressionPtr from;  // Null, like the next two, if there is a syntax error.
    StExpressionPtr to;
    StExpressionPtr by;    // Also null if there is no BY.
    StStatements statements;
};

struct StWhile {
    StExpressionPtr condition;  // Null if it has a syntax error.
    StStatements statements;
};

struct StRepeat {
    StStatements statements;
    StExpressionPtr until;  // Null if it has a syntax error.
};

struct StExit {};
struct StContinue {};

struct StStatement {
    SourcePos pos;
    std::variant<StAssignment, StBlockCall, StIf, StCase, StFor, StWhile, StRepeat, StExit,
                 StContinue>
        node;
};

struct StBody {
    std::string name;
    SourcePos pos;
    StStatements statements;
};

// ---------------------------------------------------------------------------
// Function Block Diagram

// One input of a box. '!' draws as a circle on the pin.
struct FbdInput {
    bool inverted = false;
    Value value;
};

// GT(TankTemp, 80.0)
struct FbdFunction {
    std::string name;  // Upper case.
    SourcePos pos;
    std::vector<FbdInput> inputs;
};

// WIRE TooHot := GT(TankTemp, 80.0);
struct FbdWire {
    std::string name;
    FbdFunction function;
};

struct FbdPin {
    std::string name;  // Upper case.
    SourcePos pos;
    FbdInput input;
};

// AlarmDelay:TON(IN := TooHot, PT := T#3s);
struct FbdBlock {
    std::string instance;
    std::string type;  // Upper case.
    SourcePos typePos;
    std::vector<FbdPin> pins;
};

// AND(A, B) -> Alarm;   or   AlarmDelay.Q -> Alarm;
struct FbdOutput {
    std::variant<FbdFunction, FbdInput> source;
    std::vector<Reference> targets;  // Never empty.
};

struct FbdStatement {
    SourcePos pos;
    SourcePos end;
    std::variant<FbdWire, FbdBlock, FbdOutput> node;
};

struct FbdNetwork {
    std::string name;
    SourcePos pos;
    SourcePos end;
    bool damaged = false;  // Some statement has a syntax error and is missing.
    std::vector<FbdStatement> statements;
};

struct FbdBody {
    std::string name;
    SourcePos pos;
    std::vector<FbdNetwork> networks;
};

// ---------------------------------------------------------------------------
// Sequential Function Chart

// DO CountBatch(ENTRY);
struct SfcRun {
    enum class When { WhileActive, Entry, Exit };
    Reference action;
    When when = When::WhileActive;
};

struct SfcStep {
    std::string name;
    SourcePos pos;
    SourcePos end;
    bool initial = false;
    std::vector<std::variant<Coil, SfcRun>> items;  // What the step drives and runs.
};

struct SfcTransition {
    std::string name;
    SourcePos pos;
    SourcePos end;
    std::vector<Reference> from;  // More than one joins parallel paths.
    std::vector<Reference> to;    // More than one starts parallel paths.
    std::unique_ptr<Expression> condition;
};

struct SfcAction {
    std::string name;
    SourcePos pos;
    std::variant<StBody, LadderBody, FbdBody> logic;
};

struct SfcBody {
    std::string name;
    SourcePos pos;
    std::unique_ptr<Expression> reset;  // RESET WHEN. Null if there is none.
    std::unique_ptr<Expression> clear;  // CLEAR WHEN. Null if there is none.
    std::unique_ptr<Expression> hold;   // HOLD WHEN. Null if there is none.
    std::vector<SfcStep> steps;
    std::vector<SfcTransition> transitions;
    std::vector<SfcAction> actions;
};

// ---------------------------------------------------------------------------

using Body = std::variant<LadderBody, StBody, FbdBody, SfcBody>;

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
    std::vector<Body> bodies;  // In execution order.
};

struct SourceFile {
    std::vector<Program> programs;
};

}  // namespace atropos
