// The common form that every language is turned into (spec/language.md section 11). The
// simulator runs it, and the C++ generator will be written from it, so that both do the
// same thing.
//
// It is deliberately small. Every value has a slot, every type is written out, and the
// four languages are gone: a rung is a list of assignments, and a chart is a set of IFs.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "diagnostic.h"
#include "types.h"

namespace atropos::ir {

// The value of a variable. Only one part is used, depending on its type. A BOOL is 0 or
// 1, a TIME is in nanoseconds, and a ULINT keeps its bits.
struct Cell {
    std::int64_t whole = 0;
    double real = 0;
};

using Slot = int;

enum class Op {
    // Of BOOL. The right side is not worked out if the left decides.
    And, Or, Xor, Not,
    // Of two values of one type; the result is BOOL.
    Less, LessEqual, Greater, GreaterEqual, Equal, NotEqual,
    // Of numbers, and some also of TIME.
    Add, Subtract, Multiply, Divide, Modulo, Negate, Absolute, Minimum, Maximum,
    Select,    // Condition, value if FALSE, value if TRUE.
    Convert,   // To the type of the expression.
    Truncate,  // To DINT.
    // Of REAL or LREAL.
    SquareRoot, Ln, Log, Exp, Power, Sin, Cos, Tan, Asin, Acos, Atan,
};

struct Node;
using NodePtr = std::unique_ptr<Node>;

// A long condition is a long line of nodes, each the first input of the next. They are
// run and deleted in a loop, not by recursion, so the length does not matter.
struct Node {
    Node() = default;
    Node(const Node&) = delete;
    Node& operator=(const Node&) = delete;
    ~Node() {
        NodePtr next = inputs.empty() ? nullptr : std::move(inputs[0]);
        while (next) {
            NodePtr first = next->inputs.empty() ? nullptr : std::move(next->inputs[0]);
            next = std::move(first);
        }
    }

    enum class Kind { Constant, Load, Operation };
    Kind kind = Kind::Constant;
    ElementaryType type = ElementaryType::Bool;
    Cell constant;
    Slot slot = 0;
    Op op = Op::And;
    std::vector<NodePtr> inputs;
};

struct Statement {
    enum class Kind {
        Store,     // slot := value
        If,        // value, body, otherwise
        Choose,    // body: a list of If. Only the first one that is true runs.
        While,     // value, body
        Repeat,    // body, then until value
        For,       // slot, from value to limit in steps of 'step', body
        Exit,      // Leave the innermost loop.
        Continue,  // Start its next pass.
        Block,     // Run function block number 'index'.
        Routine,   // Run routine number 'index': an action of a chart.
    };
    Kind kind = Kind::Store;
    SourcePos pos;
    Slot slot = 0;
    int index = 0;
    std::int64_t step = 1;
    NodePtr value;
    NodePtr limit;
    std::vector<Statement> body;
    std::vector<Statement> otherwise;
};

struct Variable {
    enum class Role {
        Declared,  // In VAR.
        Pin,       // Of a function block: Timer1.Q
        Step,      // Of a chart: Filling.X
        Hidden,    // Made up by the compiler.
    };
    std::string name;  // As declared.
    ElementaryType type = ElementaryType::Bool;
    Cell initial;
    Role role = Role::Hidden;
    int program = 0;
    bool isWritten = false;  // By something in its Program.
};

struct Block {
    std::string type;  // TON
    Slot firstPin = 0;  // The power input, the other inputs, and then the outputs.
};

// Where to look up what flows through a part of a drawing.
struct Probe {
    SourcePos pos;  // Of a ladder element, an FBD statement, or a chart transition.
    int pin = 0;    // Which output, for an FBD statement. At the position of a chart itself:
                    // 0 is RESET, 1 is CLEAR, and 2 is HOLD.
    Slot slot = 0;
};

struct Program {
    std::string name;
    std::vector<Statement> statements;
    std::vector<Probe> probes;
};

struct Module {
    std::vector<Variable> variables;
    std::vector<Block> blocks;
    std::vector<std::vector<Statement>> routines;
    std::vector<Program> programs;
    Slot elapsed = 0;  // TIME since the scan before. Set by whatever runs the module.
};

}  // namespace atropos::ir
