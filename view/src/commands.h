// Everything a programmer can write in each language, with an icon, an explanation,
// and the text to insert. The command pane and the tooltips are made from this.
#pragma once

#include <string>
#include <vector>

#include "ast.h"
#include "picture.h"

namespace atropos {

enum class CommandSet {
    Structure,  // Outside every body: programs, variables, and types.
    Ladder,
    StructuredText,
    FunctionBlockDiagram,
    SequentialFunctionChart,
    Hardware,
};

struct Command {
    // Where the text belongs.
    enum class Place {
        File,          // By itself.
        Program,       // Between PROGRAM and END_PROGRAM.
        Declaration,   // In VAR.
        Item,          // A rung, network, step, transition, or action.
        Statement,     // A line inside a network, a step, or Structured Text.
        Value,         // Anywhere a value or contact is expected.
        Continuation,  // After a value: "& Next".
        Output,        // At the end of a rung: "-> Motor".
        ChartHeading,  // After the name of a chart.
    };

    std::string group;
    std::string name;    // As shown in the pane.
    std::string symbol;  // As written in the source, to find it when the mouse is over it.
    std::string summary;
    std::string pins;    // Inputs and outputs of a function block. May be empty.
    Place place = Place::Value;
    // The text to insert. The part between two backticks is what to fill in first.
    std::string insert;
    std::vector<Shape> icon;  // Fits in kIconWidth by kIconHeight.
    CommandSet set = CommandSet::Structure;
    std::string within;  // In a hardware file: the section it belongs in, such as "IO".

    bool hasOwnLine() const { return place <= Place::Statement; }
    std::string insertText() const;  // Without the backticks.
    std::string tooltip() const;
};

constexpr int kIconWidth = 44;
constexpr int kIconHeight = 26;

std::string titleOf(CommandSet set);
const std::vector<Command>& commandsOf(CommandSet set);  // In order, group by group.

// The language at a line of the source.
CommandSet commandSetAt(const SourceFile& file, int line);

// Finds a word or symbol in this set, or in Structure, whose names are the same
// everywhere. Returns nullptr if it is something else, such as a variable.
const Command* findCommand(CommandSet set, const std::string& symbol);

// The word or symbol at a column (from 0) of a line, in the form findCommand expects.
std::string symbolAt(const std::string& line, std::size_t column);

// Where to put a command that has its own lines, so that it does not land in the middle
// of something else: a rung goes after the rung the caret is in, a variable goes in VAR.
struct Insertion {
    int afterLine = 0;          // 0 is the top of the file.
    bool replacesNext = false;  // The line after that is blank, and is replaced.
    std::string text;           // Without a line end after it.
    int selectLine = 0;         // The part to fill in: its line and column in the text,
    int selectColumn = 0;       // both from 0, and its length.
    int selectLength = 0;
};
// Whether a line is in a body of the command's language. Text without its own lines can
// only be inserted there.
bool belongsAt(const std::string& source, int line, const Command& command);
Insertion placeCommand(const std::string& source, int caretLine, const Command& command);

// The kind of element drawn at a point, or nullptr.
const Command* commandAt(const Picture& picture, int x, int y);

}  // namespace atropos
