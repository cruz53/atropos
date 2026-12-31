#include "commands.h"

#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <sstream>
#include <string_view>
#include <utility>

#include "catalog.h"
#include "drawing.h"
#include "text.h"

namespace atropos {

namespace {

using drawing::line;
using drawing::text;
using drawing::wire;
using Icon = std::vector<Shape>;
using Place = Command::Place;

// ---------------------------------------------------------------------------
// Icons

constexpr int kMiddleX = kIconWidth / 2;
constexpr int kMiddleY = kIconHeight / 2;

struct Point {
    int x;
    int y;
};

Icon trace(const std::vector<Point>& points) {
    Icon icon;
    for (std::size_t i = 1; i < points.size(); ++i) {
        icon.push_back(wire(points[i - 1].x, points[i - 1].y, points[i].x, points[i].y));
    }
    return icon;
}

Icon operator+(Icon left, const Icon& right) {
    left.insert(left.end(), right.begin(), right.end());
    return left;
}

Icon glyph(const std::string& content) {
    return {text(kMiddleX, kMiddleY, content, Shape::Align::Center, Shape::Role::Title)};
}

Icon rectangle(int x, int y, int x2, int y2) { return {line(Shape::Kind::Box, x, y, x2, y2)}; }

Icon boxed(const std::string& content) {
    return rectangle(3, 3, kIconWidth - 3, kIconHeight - 3) + glyph(content);
}

Icon contact(Shape::Kind kind) {
    return Icon{line(kind, kMiddleX, kMiddleY, 0, 0)} +
           trace({{4, kMiddleY}, {kMiddleX - kContactHalfWidth, kMiddleY}}) +
           trace({{kMiddleX + kContactHalfWidth, kMiddleY}, {kIconWidth - 4, kMiddleY}});
}

Icon coil(const std::string& letter) {
    Shape shape = line(Shape::Kind::Coil, kMiddleX, kMiddleY, 0, 0);
    shape.text = letter;
    return Icon{shape} + trace({{2, kMiddleY}, {kMiddleX - kCoilHalfWidth, kMiddleY}}) +
           trace({{kMiddleX + kCoilHalfWidth, kMiddleY}, {kIconWidth - 2, kMiddleY}});
}

// A timing diagram: when the input is on, and below it, when the output is on.
Icon timing(int inputOn, int inputOff, int outputOn, int outputOff) {
    const auto pulse = [](int on, int off, int low) {
        const int high = low - 8;
        return trace({{2, low}, {on, low}, {on, high}, {off, high}, {off, low},
                      {kIconWidth - 2, low}});
    };
    return pulse(inputOn, inputOff, 11) + pulse(outputOn, outputOff, 23);
}

// A step with one line of its list beside it.
Icon stepWith(const std::string& content) {
    return rectangle(3, 6, 17, 20) + trace({{17, 13}, {21, 13}}) + rectangle(21, 6, 41, 20) +
           Icon{text(31, 13, content, Shape::Align::Center, Shape::Role::Title)};
}

Icon chartStep(bool isInitial) {
    Icon icon = rectangle(9, 4, 35, 22);
    if (isInitial) icon = icon + rectangle(12, 7, 32, 19);
    return icon;
}

Icon transitionIcon() {
    return trace({{kMiddleX, 2}, {kMiddleX, 24}}) + Icon{line(Shape::Kind::Bar, 13, 13, 31, 13)};
}

Icon parallelIcon(bool isStart) {
    const int joined = isStart ? 9 : 14;
    Icon icon = trace({{6, joined}, {38, joined}}) + trace({{6, joined + 3}, {38, joined + 3}});
    if (isStart) {
        return icon + trace({{22, 2}, {22, 9}}) + trace({{11, 12}, {11, 24}}) +
               trace({{33, 12}, {33, 24}});
    }
    return icon + trace({{11, 2}, {11, 14}}) + trace({{33, 2}, {33, 14}}) +
           trace({{22, 17}, {22, 24}});
}

Icon decision(const Icon& paths) {
    return trace({{22, 2}, {33, 9}, {22, 16}, {11, 9}, {22, 2}}) + paths;
}

// An arrow back up to the start, with a letter for what ends the loop.
Icon loop(const std::string& letter) {
    return trace({{11, 7}, {11, 21}, {33, 21}, {33, 4}, {19, 4}}) +
           trace({{23, 1}, {19, 4}, {23, 7}}) +
           Icon{text(22, 13, letter, Shape::Align::Center, Shape::Role::Title)};
}

Icon arrowRight() {
    return trace({{8, 13}, {36, 13}}) + trace({{30, 8}, {36, 13}, {30, 18}});
}

// ---------------------------------------------------------------------------
// Function blocks, which every language calls in its own way

struct BlockText {
    const char* type;
    const char* name;
    const char* instance;
    const char* summary;
    const char* input;       // For the pin that rung power drives in ladder.
    const char* parameters;  // The other inputs.
    Icon icon;
};

const std::vector<BlockText>& blockTexts() {
    static const std::vector<BlockText> table = {
        {"TON", "On-delay timer", "Timer1",
         "Q turns on after IN has been on for the time PT. It turns off as soon as IN does.",
         "Input", "PT := T#3s", timing(6, 36, 20, 36)},
        {"TOF", "Off-delay timer", "Timer1",
         "Q turns on with IN, and stays on for the time PT after IN turns off.", "Input",
         "PT := T#3s", timing(6, 22, 6, 36)},
        {"TP", "Pulse timer", "Pulse1",
         "When IN turns on, Q is on for exactly the time PT, however long IN lasts.", "Input",
         "PT := T#500ms", timing(6, 36, 6, 20)},
        {"CTU", "Count up", "Counter1",
         "Adds 1 to CV each time CU turns on. Q is on when CV has reached PV. R sets CV to 0.",
         "Input", "R := ResetPB, PV := 10", boxed("+1")},
        {"CTD", "Count down", "Counter1",
         "Subtracts 1 from CV each time CD turns on. Q is on when CV is 0 or less. LD sets CV "
         "to PV.",
         "Input", "LD := LoadPB, PV := 10", boxed("\u22121")},
        {"CTUD", "Count up and down", "Counter1",
         "CU adds 1 to CV and CD subtracts 1. QU is on when CV has reached PV, and QD when CV "
         "is 0 or less.",
         "PartIn", "CD := PartOut, R := ResetPB, LD := FALSE, PV := 10", boxed("\u00B11")},
        {"R_TRIG", "Rising edge", "Edge1", "Q is on for one scan when CLK turns on.", "Input", "",
         timing(8, 36, 8, 12)},
        {"F_TRIG", "Falling edge", "Edge1", "Q is on for one scan when CLK turns off.", "Input",
         "", timing(8, 28, 28, 32)},
        {"SR", "Latch, set wins", "Latch1",
         "S1 turns Q1 on and R turns it off. It keeps its state between. If both are on, Q1 is "
         "on.",
         "SetPB", "R := ResetPB", boxed("SR")},
        {"RS", "Latch, reset wins", "Latch1",
         "S turns Q1 on and R1 turns it off. It keeps its state between. If both are on, Q1 is "
         "off.",
         "SetPB", "R1 := ResetPB", boxed("RS")},
    };
    return table;
}

std::string listPins(const std::vector<Pin>& pins) {
    std::string result;
    for (const Pin& pin : pins) {
        result += (result.empty() ? "" : ", ") + std::string(pin.name) + " " +
                  std::string(nameOf(pin.type));
    }
    return result;
}

std::string pinsOf(const std::string& type) {
    const StandardFunctionBlock& block = *findStandardFunctionBlock(type);
    std::vector<Pin> inputs = {block.powerInput};
    inputs.insert(inputs.end(), block.parameters.begin(), block.parameters.end());
    return "Inputs: " + listPins(inputs) + "\nOutputs: " + listPins(block.outputs);
}

void addBlocks(std::vector<Command>& commands, CommandSet set) {
    for (const BlockText& block : blockTexts()) {
        Command command;
        command.group = "Function blocks";
        command.name = std::string(block.type) + "  " + block.name;
        command.symbol = block.type;
        command.summary = block.summary;
        command.pins = pinsOf(block.type);
        command.icon = block.icon;
        const std::string instance = "`" + std::string(block.instance) + "`";
        const std::string parameters = block.parameters;
        const std::string allPins =
            "(" + std::string(findStandardFunctionBlock(block.type)->powerInput.name) + " := " +
            block.input + (parameters.empty() ? "" : ", " + parameters) + ");";
        switch (set) {
            case CommandSet::Structure:
                command.place = Place::Declaration;
                command.insert = instance + " : " + block.type + ";";
                break;
            case CommandSet::Ladder:
                command.place = Place::Continuation;
                command.insert = "& " + instance + ":" + block.type + "(" + parameters + ")";
                break;
            case CommandSet::StructuredText:
                command.place = Place::Statement;
                command.insert = instance + allPins;
                break;
            default:
                command.place = Place::Statement;
                command.insert = instance + ":" + block.type + allPins;
                break;
        }
        commands.push_back(std::move(command));
    }
}

// ---------------------------------------------------------------------------
// Functions, shared by Structured Text and FBD

struct FunctionText {
    const char* group;
    const char* name;
    const char* symbol;
    const char* summary;
    const char* call;
    Icon icon;
};

void addFunctions(std::vector<Command>& commands, bool isFbd,
                  const std::vector<FunctionText>& functions) {
    for (const FunctionText& function : functions) {
        Command command;
        command.group = function.group;
        command.name = function.name;
        command.symbol = function.symbol;
        command.summary = function.summary;
        command.place = isFbd ? Place::Statement : Place::Value;
        command.insert = std::string(function.call) + (isFbd ? " -> Output;" : "");
        command.icon = function.icon;
        commands.push_back(std::move(command));
    }
}

const std::vector<FunctionText>& sharedFunctions() {
    static const std::vector<FunctionText> table = {
        {"Select and limit", "SEL  Choose one of two", "SEL",
         "Gives the second input when the first is FALSE, and the third when it is TRUE.",
         "SEL(`Condition`, WhenFalse, WhenTrue)",
         trace({{4, 6}, {16, 6}}) + trace({{4, 20}, {16, 20}, {29, 13}, {40, 13}})},
        {"Select and limit", "LIMIT  Keep in range", "LIMIT",
         "Gives the middle input, but never less than the first or more than the last.",
         "LIMIT(0.0, `Value`, 100.0)", trace({{4, 21}, {15, 21}, {29, 5}, {40, 5}})},
        {"Select and limit", "MIN  Smallest", "MIN", "Gives the smallest of two or more values.",
         "MIN(`A`, B)", boxed("MIN")},
        {"Select and limit", "MAX  Largest", "MAX", "Gives the largest of two or more values.",
         "MAX(`A`, B)", boxed("MAX")},
        {"Math functions", "ABS  Without sign", "ABS", "Gives the value without its sign.",
         "ABS(`Value`)", glyph("|x|")},
        {"Math functions", "SQRT  Square root", "SQRT", "Gives the square root of a REAL.",
         "SQRT(`Value`)", glyph("\u221Ax")},
        {"Math functions", "EXPT  Power", "EXPT", "Raises the first input to the power of the "
         "second.", "EXPT(`Base`, 2.0)", glyph("x\u00B2")},
        {"Math functions", "EXP  Exponential", "EXP", "Raises e to the power of the input.",
         "EXP(`Value`)", glyph("exp")},
        {"Math functions", "LN  Natural logarithm", "LN", "Gives the logarithm to base e.",
         "LN(`Value`)", glyph("ln")},
        {"Math functions", "LOG  Logarithm", "LOG", "Gives the logarithm to base 10.",
         "LOG(`Value`)", glyph("log")},
        {"Math functions", "SIN  Sine", "SIN", "Gives the sine of an angle in radians.",
         "SIN(`Angle`)", glyph("sin")},
        {"Math functions", "COS  Cosine", "COS", "Gives the cosine of an angle in radians.",
         "COS(`Angle`)", glyph("cos")},
        {"Math functions", "TAN  Tangent", "TAN", "Gives the tangent of an angle in radians.",
         "TAN(`Angle`)", glyph("tan")},
        {"Math functions", "ASIN  Inverse sine", "ASIN", "Gives the angle, in radians, that has "
         "this sine.", "ASIN(`Value`)", glyph("asin")},
        {"Math functions", "ACOS  Inverse cosine", "ACOS", "Gives the angle, in radians, that "
         "has this cosine.", "ACOS(`Value`)", glyph("acos")},
        {"Math functions", "ATAN  Inverse tangent", "ATAN", "Gives the angle, in radians, that "
         "has this tangent.", "ATAN(`Value`)", glyph("atan")},
        {"Conversion", "TRUNC  Drop the fraction", "TRUNC",
         "Turns a REAL into a DINT by dropping the fraction. 2.9 becomes 2.", "TRUNC(`Value`)",
         glyph("2.9\u21922")},
        {"Conversion", "REAL_TO_INT  Round", "REAL_TO_INT",
         "Turns a REAL into an INT, rounded to the nearest whole number. The same form works "
         "for any two number types.",
         "REAL_TO_INT(`Value`)", glyph("R\u2192I")},
        {"Conversion", "INT_TO_REAL  Whole to real", "INT_TO_REAL",
         "Turns an INT into a REAL. The same form works for any two number types.",
         "INT_TO_REAL(`Value`)", glyph("I\u2192R")},
    };
    return table;
}

struct ComparisonText {
    const char* box;
    const char* sign;
    const char* glyph;
    const char* name;
};

constexpr ComparisonText kComparisons[] = {
    {"GT", ">", ">", "Greater than"},      {"GE", ">=", "\u2265", "Greater or equal"},
    {"EQ", "=", "=", "Equal"},             {"NE", "<>", "\u2260", "Not equal"},
    {"LE", "<=", "\u2264", "Less or equal"}, {"LT", "<", "<", "Less than"},
};

void addComparisonBoxes(std::vector<Command>& commands, Place place, const std::string& call) {
    for (const ComparisonText& comparison : kComparisons) {
        Command command;
        command.group = "Compare";
        command.name = std::string(comparison.box) + "  " + comparison.name;
        command.symbol = comparison.box;
        command.summary = std::string("TRUE when the first value is ") +
                          (command.symbol == "EQ"   ? "equal to"
                           : command.symbol == "NE" ? "different from"
                           : command.symbol == "GT" ? "greater than"
                           : command.symbol == "GE" ? "greater than or equal to"
                           : command.symbol == "LE" ? "less than or equal to"
                                                    : "less than") +
                          " the second.";
        command.place = place;
        command.insert = std::string(comparison.box) + call;
        command.icon = boxed(comparison.glyph);
        commands.push_back(std::move(command));
    }
}

// ---------------------------------------------------------------------------
// The sets

using List = std::vector<Command>;

void add(List& to, const char* group, const char* name, const char* symbol, Place place,
         const char* insert, const char* summary, Icon icon) {
    Command command;
    command.group = group;
    command.name = name;
    command.symbol = symbol;
    command.summary = summary;
    command.place = place;
    command.insert = insert;
    command.icon = std::move(icon);
    to.push_back(std::move(command));
}

List makeStructure() {
    List list;
    add(list, "Program", "PROGRAM", "PROGRAM", Place::File,
        "PROGRAM `Main`\n\nVAR\n    Input, Output : BOOL;\nEND_VAR\n\nEND_PROGRAM",
        "Holds variables and the logic that uses them.", boxed("PRG"));
    add(list, "Program", "VAR  Variables", "VAR", Place::Program,
        "VAR\n    `Input`, Output : BOOL;\nEND_VAR",
        "Declares the variables of a program. Every variable and function block is declared "
        "here.",
        boxed("VAR"));
    add(list, "Program", "LADDER  Ladder Diagram", "LADDER", Place::Program,
        "LADDER `Logic`\n\n    RUNG First\n        Input -> Output;\n\nEND_LADDER",
        "Logic written as rungs of contacts and coils.",
        Icon{line(Shape::Kind::Rail, 5, 2, 5, 24), line(Shape::Kind::Rail, 39, 2, 39, 24)} +
            trace({{5, 13}, {17, 13}}) + Icon{line(Shape::Kind::OpenContact, 22, 13, 0, 0)} +
            trace({{27, 13}, {39, 13}}));
    add(list, "Program", "ST  Structured Text", "ST", Place::Program,
        "ST `Calculation`\n\n    Output := Input;\n\nEND_ST",
        "Logic written as statements. Best for math and decisions.", boxed("ST"));
    add(list, "Program", "FBD  Function Block Diagram", "FBD", Place::Program,
        "FBD `Control`\n\n    NETWORK First\n        AND(Input, Enable) -> Output;\n\nEND_FBD",
        "Logic written as boxes joined by wires.", boxed("FBD"));
    add(list, "Program", "SFC  Sequential Function Chart", "SFC", Place::Program,
        "SFC `Sequence`\n\n    STEP Idle INITIAL\n    END_STEP\n\n    STEP Running\n"
        "        -> Output;\n    END_STEP\n\n"
        "    TRANSITION Start FROM Idle TO Running WHEN StartPB;\n"
        "    TRANSITION Stop FROM Running TO Idle WHEN StopPB;\n\nEND_SFC",
        "Logic written as steps, with conditions for moving between them.", boxed("SFC"));

    const auto type = [&list](const char* name, const char* insert, const char* summary,
                              const char* icon) {
        add(list, "Types", name, name, Place::Declaration, insert, summary, glyph(icon));
    };
    type("BOOL", "`Name` : BOOL;", "TRUE or FALSE.", "0/1");
    type("INT", "`Name` : INT;", "Whole number, -32768 to 32767.", "123");
    type("DINT", "`Name` : DINT;", "Whole number, -2147483648 to 2147483647.", "123");
    type("REAL", "`Name` : REAL;", "Number with a fraction, about 7 digits.", "1.23");
    type("TIME", "`Name` : TIME := T#1s;", "Length of time, such as T#3s or T#1m30s.", "T#");
    type("SINT", "`Name` : SINT;", "Whole number, -128 to 127.", "123");
    type("LINT", "`Name` : LINT;", "Whole number with a sign, 64 bits.", "123");
    type("USINT", "`Name` : USINT;", "Whole number, 0 to 255.", "123");
    type("UINT", "`Name` : UINT;", "Whole number, 0 to 65535.", "123");
    type("UDINT", "`Name` : UDINT;", "Whole number, 0 to 4294967295.", "123");
    type("ULINT", "`Name` : ULINT;", "Whole number without a sign, 64 bits.", "123");
    type("LREAL", "`Name` : LREAL;", "Number with a fraction, about 15 digits.", "1.23");
    addBlocks(list, CommandSet::Structure);
    return list;
}

List makeLadder() {
    List list;
    add(list, "Rungs", "RUNG", "RUNG", Place::Item, "RUNG `Name`\n    Input -> Output;",
        "One rung. It ends with ';'. Rungs run from top to bottom.",
        Icon{line(Shape::Kind::Rail, 5, 2, 5, 24), line(Shape::Kind::Rail, 39, 2, 39, 24)} +
            trace({{5, 13}, {39, 13}}));
    add(list, "Contacts", "Normally-open contact", "", Place::Value, "`Input`",
        "Passes power when the variable is TRUE. Write the name of the variable.",
        contact(Shape::Kind::OpenContact));
    add(list, "Contacts", "Normally-closed contact", "!", Place::Value, "!`Input`",
        "Passes power when the variable is FALSE.", contact(Shape::Kind::ClosedContact));
    add(list, "Contacts", "Series (AND)", "&", Place::Continuation, "& `Input`",
        "Passes power when what is before it and what is after it both do.",
        trace({{2, 13}, {12, 13}}) + Icon{line(Shape::Kind::OpenContact, 14, 13, 0, 0)} +
            trace({{19, 13}, {25, 13}}) + Icon{line(Shape::Kind::OpenContact, 30, 13, 0, 0)} +
            trace({{35, 13}, {42, 13}}));
    add(list, "Contacts", "Parallel (OR)", "|", Place::Value, "(`Input1` | Input2)",
        "Passes power when either branch does. Use parentheses around the branches.",
        trace({{2, 6}, {42, 6}}) + trace({{8, 6}, {8, 20}, {36, 20}, {36, 6}}));
    add(list, "Outputs", "Coil", "->", Place::Output, "-> `Output`",
        "Turns the variable on when the rung has power, and off when it does not.", coil(""));
    add(list, "Outputs", "Set coil", "(S)", Place::Output, "-> `Output`(S)",
        "Turns the variable on when the rung has power. It stays on until something turns it "
        "off.",
        coil("S"));
    add(list, "Outputs", "Reset coil", "(R)", Place::Output, "-> `Output`(R)",
        "Turns the variable off when the rung has power.", coil("R"));
    add(list, "Outputs", "MOVE  Copy a value", "MOVE", Place::Output,
        "-> MOVE(`Source`, Destination)",
        "Copies the first value to the second when the rung has power.", arrowRight());
    addBlocks(list, CommandSet::Ladder);
    addComparisonBoxes(list, Place::Value, "(`Value`, 100)");
    return list;
}

List makeStructuredText() {
    List list;
    add(list, "Statements", "Assign", ":=", Place::Statement, "`Output` := Input;",
        "Works out the right side and stores it in the variable on the left.", glyph(":="));
    add(list, "Statements", "IF", "IF", Place::Statement,
        "IF `Condition` THEN\n    Output := TRUE;\nEND_IF;",
        "Runs the statements only when the condition is TRUE.",
        decision(trace({{22, 16}, {22, 24}})));
    add(list, "Statements", "IF with ELSE", "ELSE", Place::Statement,
        "IF `Condition` THEN\n    Output := TRUE;\nELSE\n    Output := FALSE;\nEND_IF;",
        "Runs the first part when the condition is TRUE, and the part after ELSE when it is not.",
        decision(trace({{11, 9}, {5, 9}, {5, 24}}) + trace({{33, 9}, {39, 9}, {39, 24}})));
    add(list, "Statements", "ELSIF  Another condition", "ELSIF", Place::Statement,
        "IF `Condition1` THEN\n    Speed := 10;\nELSIF Condition2 THEN\n    Speed := 20;\nEND_IF;",
        "Tested only when every condition above it is FALSE. The first one that is TRUE wins.",
        trace({{14, 2}, {21, 7}, {14, 12}, {7, 7}, {14, 2}}) +
            trace({{21, 7}, {30, 7}, {30, 12}}) +
            trace({{30, 12}, {37, 17}, {30, 22}, {23, 17}, {30, 12}}));
    add(list, "Statements", "CASE", "CASE", Place::Statement,
        "CASE `Number` OF\n    1:    Speed := 10;\n    2..5: Speed := 20;\nELSE\n    Speed := 0;\n"
        "END_CASE;",
        "Runs the one part that lists the value of a whole number.",
        trace({{22, 2}, {22, 9}}) + trace({{7, 24}, {7, 9}, {37, 9}, {37, 24}}) +
            trace({{22, 9}, {22, 24}}));
    add(list, "Loops", "FOR", "FOR", Place::Statement,
        "FOR `i` := 1 TO 10 DO\n    Total := Total + i;\nEND_FOR;",
        "Repeats the statements a fixed number of times, all in one scan.", loop("n"));
    add(list, "Loops", "WHILE", "WHILE", Place::Statement,
        "WHILE `Condition` DO\n    Count := Count + 1;\nEND_WHILE;",
        "Repeats while the condition is TRUE, all in one scan. It may run zero times.",
        loop("?"));
    add(list, "Loops", "REPEAT", "REPEAT", Place::Statement,
        "REPEAT\n    Count := Count + 1;\nUNTIL `Condition` END_REPEAT;",
        "Repeats until the condition is TRUE, all in one scan. It runs at least once.",
        loop("?"));
    add(list, "Loops", "EXIT  Leave the loop", "EXIT", Place::Statement, "EXIT;",
        "Leaves the innermost loop.",
        trace({{26, 4}, {8, 4}, {8, 22}, {26, 22}}) + trace({{18, 13}, {38, 13}}) +
            trace({{32, 8}, {38, 13}, {32, 18}}));
    add(list, "Loops", "CONTINUE  Next pass", "CONTINUE", Place::Statement, "CONTINUE;",
        "Skips the rest of this pass and starts the next one.",
        trace({{10, 5}, {34, 5}}) + trace({{22, 5}, {22, 21}}) +
            trace({{17, 15}, {22, 21}, {27, 15}}));

    const auto operation = [&list](const char* group, const char* name, const char* symbol,
                                   const char* insert, const char* summary, const char* icon) {
        add(list, group, name, symbol, Place::Continuation, insert, summary, glyph(icon));
    };
    operation("Logic", "AND", "AND", "AND `Input`", "TRUE when both sides are TRUE.", "AND");
    operation("Logic", "OR", "OR", "OR `Input`", "TRUE when either side is TRUE.", "OR");
    operation("Logic", "XOR", "XOR", "XOR `Input`", "TRUE when exactly one side is TRUE.", "XOR");
    add(list, "Logic", "NOT", "NOT", Place::Value, "NOT `Input`",
        "TRUE when the value after it is FALSE.", glyph("NOT"));
    operation("Math", "Add", "+", "+ `Value`", "Adds.", "+");
    operation("Math", "Subtract", "-", "- `Value`", "Subtracts, or changes the sign.", "\u2212");
    operation("Math", "Multiply", "*", "* `Value`", "Multiplies.", "\u00D7");
    operation("Math", "Divide", "/", "/ `Value`",
              "Divides. With whole numbers the fraction is dropped: 7 / 2 is 3.", "\u00F7");
    operation("Math", "MOD  Remainder", "MOD", "MOD `Value`",
              "The remainder of dividing whole numbers: 7 MOD 2 is 1.", "MOD");
    for (const ComparisonText& comparison : kComparisons) {
        Command command;
        command.group = "Compare";
        command.name = std::string(comparison.name);
        command.symbol = comparison.sign;
        command.summary = "Compares the values on each side. The result is TRUE or FALSE.";
        command.place = Place::Continuation;
        command.insert = std::string(comparison.sign) + " `Value`";
        command.icon = glyph(comparison.glyph);
        list.push_back(std::move(command));
    }
    addBlocks(list, CommandSet::StructuredText);
    addFunctions(list, false, sharedFunctions());
    return list;
}

List makeFunctionBlockDiagram() {
    List list;
    add(list, "Networks", "NETWORK", "NETWORK", Place::Item,
        "NETWORK `Name`\n    AND(Input1, Input2) -> Output;",
        "A group of boxes that work together. Networks run from top to bottom.",
        rectangle(3, 4, 15, 14) + rectangle(28, 12, 40, 22) +
            trace({{15, 9}, {22, 9}, {22, 17}, {28, 17}}));
    add(list, "Networks", "WIRE  Name a result", "WIRE", Place::Statement,
        "WIRE `Name` := AND(Input1, Input2);",
        "Names the result of a box, so that boxes below it in the network can use it.",
        rectangle(3, 6, 17, 20) + trace({{17, 13}, {40, 13}}));
    add(list, "Networks", "Output", "->", Place::Statement, "`Input` -> Output;",
        "Sends a value to a variable. It can also follow a box.", arrowRight());
    add(list, "Networks", "Inverted input", "!", Place::Value, "!`Input`",
        "Turns TRUE into FALSE and FALSE into TRUE, for this input only.",
        trace({{4, 13}, {18, 13}}) + rectangle(26, 3, 40, 23) +
            Icon{line(Shape::Kind::Circle, 22, 13, 0, 0)});
    static const std::vector<FunctionText> kBoxes = {
        {"Logic", "AND", "AND", "TRUE when every input is TRUE. Takes two or more.",
         "AND(`Input1`, Input2)", boxed("AND")},
        {"Logic", "OR", "OR", "TRUE when any input is TRUE. Takes two or more.",
         "OR(`Input1`, Input2)", boxed("OR")},
        {"Logic", "XOR", "XOR", "TRUE when an odd number of inputs are TRUE.",
         "XOR(`Input1`, Input2)", boxed("XOR")},
        {"Math", "ADD", "ADD", "Adds two or more values.", "ADD(`A`, B)", boxed("+")},
        {"Math", "SUB  Subtract", "SUB", "Subtracts the second value from the first.",
         "SUB(`A`, B)", boxed("\u2212")},
        {"Math", "MUL  Multiply", "MUL", "Multiplies two or more values.", "MUL(`A`, B)",
         boxed("\u00D7")},
        {"Math", "DIV  Divide", "DIV",
         "Divides the first value by the second. With whole numbers the fraction is dropped.",
         "DIV(`A`, B)", boxed("\u00F7")},
        {"Math", "MOD  Remainder", "MOD", "The remainder of dividing whole numbers.",
         "MOD(`A`, B)", boxed("MOD")},
    };
    addFunctions(list, true, kBoxes);
    addComparisonBoxes(list, Place::Statement, "(`Value`, 100) -> Output;");
    addBlocks(list, CommandSet::FunctionBlockDiagram);
    addFunctions(list, true, sharedFunctions());
    return list;
}

List makeChart() {
    List list;
    add(list, "Steps", "STEP", "STEP", Place::Item, "STEP `Name`\n    -> Output;\nEND_STEP",
        "One state of the sequence. Name.X is TRUE while it is active, and Name.T is how long "
        "it has been.",
        chartStep(false));
    add(list, "Steps", "Initial step", "INITIAL", Place::Item,
        "STEP `Idle` INITIAL\nEND_STEP",
        "Where the chart starts, and where RESET and CLEAR send it. Every chart has exactly one.",
        chartStep(true));
    add(list, "Transitions", "TRANSITION", "TRANSITION", Place::Item,
        "TRANSITION `Name` FROM Step1 TO Step2 WHEN Condition;",
        "Moves from one step to the next when the condition is TRUE. If several leave one step, "
        "the first one in the source wins.",
        transitionIcon());
    add(list, "Transitions", "Start parallel paths", "", Place::Item,
        "TRANSITION `Name` FROM Step1 TO (Step2, Step3) WHEN Condition;",
        "Starts several steps at once.", parallelIcon(true));
    add(list, "Transitions", "Join parallel paths", "", Place::Item,
        "TRANSITION `Name` FROM (Step1, Step2) TO Step3 WHEN Condition;",
        "Waits until all of the steps are active, then moves on from them together.",
        parallelIcon(false));
    add(list, "In a step", "Output while active", "->", Place::Statement, "-> `Output`;",
        "Keeps the variable on while the step is active, and off otherwise.", stepWith("N"));
    add(list, "In a step", "Set", "(S)", Place::Statement, "-> `Output`(S);",
        "Turns the variable on. It stays on after the step ends.", stepWith("S"));
    add(list, "In a step", "Reset", "(R)", Place::Statement, "-> `Output`(R);",
        "Turns the variable off.", stepWith("R"));
    add(list, "In a step", "DO  Run an action", "DO", Place::Statement, "DO `Action`;",
        "Runs an action on every scan while the step is active.", stepWith("DO"));
    add(list, "In a step", "DO once at the start", "ENTRY", Place::Statement,
        "DO `Action`(ENTRY);", "Runs an action once, when the step becomes active.",
        stepWith("\u2193"));
    add(list, "In a step", "DO once at the end", "EXIT", Place::Statement, "DO `Action`(EXIT);",
        "Runs an action once, when the step ends.", stepWith("\u2191"));
    add(list, "Actions", "ACTION", "ACTION", Place::Item,
        "ACTION `Name` : ST\n    Count := Count + 1;\nEND_ACTION",
        "Logic that steps run with DO. It can be written in ST, LADDER, or FBD.", boxed("ACT"));
    add(list, "Whole chart", "RESET WHEN", "RESET", Place::ChartHeading, "RESET WHEN `Condition`",
        "Sends the chart to its initial step and holds it there. Variables set with (S) keep "
        "their values. Goes after the name of the chart.",
        glyph("RESET"));
    add(list, "Whole chart", "CLEAR WHEN", "CLEAR", Place::ChartHeading, "CLEAR WHEN `Condition`",
        "Like RESET, and also turns off every variable that a step sets with (S). Goes after the name "
        "of the chart.",
        glyph("CLEAR"));
    add(list, "Whole chart", "HOLD WHEN", "HOLD", Place::ChartHeading, "HOLD WHEN `Condition`",
        "Pauses the chart where it is. Outputs turn off and step times stop. It goes on from the "
        "same place afterwards. Goes after the name of the chart.",
        trace({{17, 5}, {17, 21}}) + trace({{27, 5}, {27, 21}}));
    add(list, "Conditions", "And", "&", Place::Continuation, "& `Input`",
        "TRUE when both sides are TRUE.", glyph("&"));
    add(list, "Conditions", "Or", "|", Place::Continuation, "| `Input`",
        "TRUE when either side is TRUE.", glyph("|"));
    add(list, "Conditions", "Not", "!", Place::Value, "!`Input`",
        "TRUE when the variable is FALSE.", glyph("!"));
    add(list, "Conditions", "Time in a step", ".T", Place::Value, "GE(`Step`.T, T#5s)",
        "TRUE when the step has been active for this long.", timing(6, 38, 22, 38));
    addComparisonBoxes(list, Place::Value, "(`Value`, 100)");
    return list;
}

List makeHardware() {
    List list;
    const auto section = [&list](const char* group, const char* name, const char* symbol,
                                 const char* insert, const char* summary, const char* icon) {
        add(list, group, name, symbol, Place::Item, insert, summary, boxed(icon));
    };
    section("Running", "TASK", "TASK", "TASK `MainTask`\n    EVERY := T#10ms;\nEND_TASK",
            "Runs programs, over and over, at a steady rate. There is one for now.", "TASK");
    section("Network", "ETHERNET  Fixed address", "ETHERNET",
            "ETHERNET `Lan`\n    ADDRESS := '192.168.1.10';\n    SUBNET := '255.255.255.0';\n"
            "END_ETHERNET",
            "Sets the address of a network port. GATEWAY can be added.", "ETH");
    section("Network", "ETHERNET  Automatic address", "DHCP",
            "ETHERNET `Lan`\n    DHCP := TRUE;\nEND_ETHERNET",
            "Lets the network choose the address of the port.", "DHCP");
    section("Network", "SERIAL  RS-485 port", "SERIAL",
            "SERIAL `Rs485`\n    BAUD := 19200;\n    PARITY := EVEN;\nEND_SERIAL",
            "Sets up a serial port, for Modbus RTU devices.", "COM");
    section("I/O modules", "Digital inputs", "DIGITAL_IN",
            "MODULE `Inputs` : DIGITAL_IN\n    SLOT := 1;\n    CHANNELS := 8;\nEND_MODULE",
            "A module next to the controller. Its channels are Name.I1, Name.I2, and so on.",
            "DI");
    section("I/O modules", "Digital outputs", "DIGITAL_OUT",
            "MODULE `Outputs` : DIGITAL_OUT\n    SLOT := 2;\n    CHANNELS := 8;\nEND_MODULE",
            "A module next to the controller. Its channels are Name.Q1, Name.Q2, and so on.",
            "DO");
    section("I/O modules", "Analog inputs", "ANALOG_IN",
            "MODULE `Sensors` : ANALOG_IN\n    SLOT := 3;\n    CHANNELS := 4;\n"
            "    RANGE := MA_4_20;\nEND_MODULE",
            "A module next to the controller. Its channels are Name.AI1, Name.AI2, and so on, in "
            "volts or milliamps.",
            "AI");
    section("I/O modules", "Analog outputs", "ANALOG_OUT",
            "MODULE `Drives` : ANALOG_OUT\n    SLOT := 4;\n    CHANNELS := 4;\n"
            "    RANGE := V_0_10;\nEND_MODULE",
            "A module next to the controller. Its channels are Name.AQ1, Name.AQ2, and so on, in "
            "volts or milliamps.",
            "AO");
    section("I/O modules", "Temperature inputs", "TEMPERATURE_IN",
            "MODULE `Heat` : TEMPERATURE_IN\n    SLOT := 5;\n    CHANNELS := 4;\n"
            "    SENSOR := PT100;\nEND_MODULE",
            "A module for resistance sensors or thermocouples. Its channels are Name.AI1, "
            "Name.AI2, and so on, in degrees C.",
            "TI");
    section("I/O modules", "Digital inputs or outputs", "DIGITAL_IO",
            "MODULE `Mixed` : DIGITAL_IO\n    SLOT := 6;\n    CHANNELS := 8;\nEND_MODULE",
            "A module where each channel can be an input or an output. They are Name.IO1, "
            "Name.IO2, and so on.",
            "DIO");
    section("Devices", "Modbus TCP device", "MODBUS_TCP",
            "DEVICE `Remote` : MODBUS_TCP\n    ADDRESS := '192.168.1.20';\n"
            "    EVERY := T#20ms;\n    TIMEOUT := T#200ms;\nEND_DEVICE",
            "Something on the network: remote I/O, a drive, a meter. Name.OK is TRUE while it "
            "answers.",
            "TCP");
    section("Devices", "Modbus RTU device", "MODBUS_RTU",
            "DEVICE `Drive` : MODBUS_RTU\n    PORT := Rs485;\n    UNIT := 1;\n"
            "    EVERY := T#50ms;\n    TIMEOUT := T#500ms;\nEND_DEVICE",
            "Something on a serial port. Name.OK is TRUE while it answers.", "RTU");

    const auto inside = [&list](const char* group, const char* name, const char* symbol,
                                const char* within, const char* insert, const char* summary,
                                Icon icon) {
        add(list, group, name, symbol, Place::Statement, insert, summary, std::move(icon));
        list.back().within = within;
    };
    inside("In a TASK", "RUN  Run a program", "RUN", "TASK", "RUN `Main`;",
           "Programs run in the order they are written.", arrowRight());
    inside("In a DEVICE", "Read a bit", "DISCRETE_INPUT", "DEVICE",
           "IN `Name` : BOOL AT DISCRETE_INPUT 0;", "Addresses count from 0.", glyph("0/1"));
    inside("In a DEVICE", "Read a number", "INPUT_REGISTER", "DEVICE",
           "IN `Name` : INT AT INPUT_REGISTER 0;",
           "Addresses count from 0. A DINT or REAL takes two registers.", glyph("123"));
    inside("In a DEVICE", "Write a bit", "COIL", "DEVICE", "OUT `Name` : BOOL AT COIL 0;",
           "Addresses count from 0.", boxed("0/1"));
    inside("In a DEVICE", "Write a number", "HOLDING_REGISTER", "DEVICE",
           "OUT `Name` : INT AT HOLDING_REGISTER 0;",
           "Addresses count from 0. A DINT or REAL takes two registers.", boxed("123"));

    section("Link to variables", "IO  Links for a program", "IO",
            "IO `Main`\n    Input <- Local.I1;\n    Output -> Local.Q1;\nEND_IO",
            "Says which channel each variable of a program belongs to.", "I/O");
    const Icon terminal = {line(Shape::Kind::Circle, 36, 13, 0, 0)};
    inside("Link to variables", "Input", "<-", "IO", "`Variable` <- Local.I1;",
           "Reads the channel into the variable before every scan.",
           terminal + trace({{8, 13}, {32, 13}}) + trace({{14, 8}, {8, 13}, {14, 18}}));
    inside("Link to variables", "Output", "->", "IO", "`Variable` -> Local.Q1;",
           "Writes the variable to the channel after every scan.",
           terminal + trace({{8, 13}, {32, 13}}) + trace({{26, 8}, {32, 13}, {26, 18}}));
    inside("Link to variables", "Scaled input", "SCALE", "IO",
           "`Variable` <- Local.I1 SCALE 0.0..10.0 TO 0.0..100.0;",
           "Converts a number in a straight line, here from volts to percent.",
           trace({{8, 4}, {8, 22}, {38, 22}}) + trace({{8, 22}, {34, 6}}));
    inside("Link to variables", "Input with a fallback", "ELSE", "IO",
           "`Variable` <- Remote.Name ELSE 0;",
           "Uses this value when the device stops answering. Without ELSE, an input keeps its "
           "last value, and an output turns off when the controller stops.",
           terminal + trace({{8, 13}, {18, 13}}) + trace({{26, 13}, {32, 13}}) +
               trace({{18, 8}, {26, 18}}) + trace({{26, 8}, {18, 18}}));
    inside("Link to variables", "Is a device answering?", "OK", "IO", "`Variable` <- Remote.OK;",
           "TRUE while the device answers in time. There are also NO_REPLY, and REJECTED for "
           "when it answers but refuses.",
           glyph("OK"));
    return list;
}

}  // namespace

// ---------------------------------------------------------------------------

std::string Command::insertText() const {
    std::string result = insert;
    result.erase(std::remove(result.begin(), result.end(), '`'), result.end());
    return result;
}

std::string Command::tooltip() const {
    constexpr std::size_t kWidth = 60;
    std::string wrapped;
    std::size_t length = 0;
    std::istringstream words(summary);
    for (std::string word; words >> word;) {
        if (length > 0 && length + word.size() >= kWidth) {
            wrapped += "\n";
            length = 0;
        }
        wrapped += (length > 0 ? " " : "") + word;
        length += word.size() + 1;
    }
    return name + "\n" + wrapped + (pins.empty() ? "" : "\n\n" + pins) + "\n\n" + insertText();
}

std::string titleOf(CommandSet set) {
    switch (set) {
        case CommandSet::Ladder: return "Ladder Diagram";
        case CommandSet::StructuredText: return "Structured Text";
        case CommandSet::FunctionBlockDiagram: return "Function Block Diagram";
        case CommandSet::SequentialFunctionChart: return "Sequential Function Chart";
        case CommandSet::Hardware: return "Hardware";
        case CommandSet::Structure: break;
    }
    return "Program and variables";
}

const std::vector<Command>& commandsOf(CommandSet set) {
    const auto labeled = [](List list, CommandSet its) {
        for (Command& command : list) command.set = its;
        return list;
    };
    static const List structure = makeStructure();
    static const List ladder = labeled(makeLadder(), CommandSet::Ladder);
    static const List structuredText =
        labeled(makeStructuredText(), CommandSet::StructuredText);
    static const List functionBlockDiagram =
        labeled(makeFunctionBlockDiagram(), CommandSet::FunctionBlockDiagram);
    static const List chart = labeled(makeChart(), CommandSet::SequentialFunctionChart);
    static const List hardware = labeled(makeHardware(), CommandSet::Hardware);
    switch (set) {
        case CommandSet::Ladder: return ladder;
        case CommandSet::StructuredText: return structuredText;
        case CommandSet::FunctionBlockDiagram: return functionBlockDiagram;
        case CommandSet::SequentialFunctionChart: return chart;
        case CommandSet::Hardware: return hardware;
        case CommandSet::Structure: break;
    }
    return structure;
}

namespace {

// Finds whichever language starts closest above a line.
struct SetFinder {
    int line;
    int bestLine = 0;
    CommandSet best = CommandSet::Structure;

    void start(SourcePos pos, CommandSet set) {
        if (pos.line > line || pos.line < bestLine) return;
        bestLine = pos.line;
        best = set;
    }
    void operator()(const LadderBody& body) { start(body.pos, CommandSet::Ladder); }
    void operator()(const StBody& body) { start(body.pos, CommandSet::StructuredText); }
    void operator()(const FbdBody& body) { start(body.pos, CommandSet::FunctionBlockDiagram); }
    void operator()(const SfcBody& body) {
        constexpr auto chart = CommandSet::SequentialFunctionChart;
        start(body.pos, chart);
        for (const SfcAction& action : body.actions) {
            start(action.pos, std::holds_alternative<StBody>(action.logic)
                                  ? CommandSet::StructuredText
                              : std::holds_alternative<LadderBody>(action.logic)
                                  ? CommandSet::Ladder
                                  : CommandSet::FunctionBlockDiagram);
        }
        for (const SfcStep& step : body.steps) start(step.pos, chart);
        for (const SfcTransition& transition : body.transitions) start(transition.pos, chart);
    }
};

}  // namespace

CommandSet commandSetAt(const SourceFile& file, int line) {
    SetFinder finder{line};
    for (const Program& program : file.programs) {
        finder.start(program.pos, CommandSet::Structure);
        for (const Body& body : program.bodies) std::visit(finder, body);
    }
    return finder.best;
}

const Command* findCommand(CommandSet set, const std::string& symbol) {
    if (symbol.empty()) return nullptr;
    for (CommandSet searched : {set, CommandSet::Structure}) {
        for (const Command& command : commandsOf(searched)) {
            if (sameName(command.symbol, symbol)) return &command;
        }
    }
    return nullptr;
}

namespace {

bool isNamePart(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

}  // namespace

std::string symbolAt(const std::string& line, std::size_t column) {
    if (column >= line.size()) return "";
    const auto isWord = [&line](std::size_t i) {
        return i < line.size() && isNamePart(line[i]);
    };
    const auto at = [&line](std::size_t i) { return i < line.size() ? line[i] : ' '; };
    if (isWord(column)) {
        std::size_t start = column;
        while (start > 0 && isWord(start - 1)) --start;
        std::size_t end = column;
        while (isWord(end)) ++end;
        const std::string word = line.substr(start, end - start);
        const char before = start > 0 ? line[start - 1] : ' ';
        if (before == '(' && at(end) == ')' && word.size() == 1) return "(" + word + ")";
        return before == '.' ? "." + word : word;
    }
    for (std::size_t start : {column, column - 1}) {
        if (start >= line.size()) continue;  // Also when column is 0.
        const std::string pair = line.substr(start, 2);
        for (std::string_view symbol : {"->", "<-", ":=", "<=", ">=", "<>"}) {
            if (pair == symbol) return pair;
        }
    }
    return line[column] == ' ' ? "" : std::string(1, line[column]);
}

namespace {

std::string firstWord(const std::string& line) {
    std::size_t start = line.find_first_not_of(" \t");
    if (start == std::string::npos) return "";
    std::size_t end = start;
    while (end < line.size() && isNamePart(line[end])) ++end;
    // "Step := 1" and "Step <- X" are about a variable with that name.
    const std::size_t next = line.find_first_not_of(" \t", end);
    if (next != std::string::npos && (line[next] == ':' || line[next] == '.')) return "";
    return toUpper(line.substr(start, end - start));
}

bool isOneOf(const std::string& word, std::initializer_list<std::string_view> words) {
    return std::find(words.begin(), words.end(), word) != words.end();
}

// Closes a body, or a part of one that commands can go in.
bool isBodyEnd(const std::string& word) {
    return isOneOf(word, {"END_LADDER", "END_ST", "END_FBD", "END_SFC", "END_STEP", "END_ACTION",
                          "END_VAR", "END_TASK", "END_ETHERNET", "END_SERIAL", "END_MODULE",
                          "END_DEVICE", "END_IO", "END_HARDWARE"});
}

bool isBlank(const std::string& line) {
    return line.find_first_not_of(" \t\r") == std::string::npos;
}

}  // namespace

namespace {

std::vector<std::string> splitLines(const std::string& source) {
    std::vector<std::string> lines;
    std::istringstream stream(source);
    for (std::string content; std::getline(stream, content);) {
        if (!content.empty() && content.back() == '\r') content.pop_back();
        lines.push_back(content);
    }
    return lines;
}

// Finds the bodies that a command can go in. Statements of a chart go in its steps.
class Bodies {
public:
    Bodies(const std::vector<std::string>& lines, const Command& command)
        : lines_(lines),
          isInStep_(command.set == CommandSet::SequentialFunctionChart &&
                    command.place == Place::Statement) {
        switch (command.set) {
            case CommandSet::Ladder: opening_ = "LADDER"; break;
            case CommandSet::StructuredText: opening_ = "ST"; break;
            case CommandSet::FunctionBlockDiagram: opening_ = "FBD"; break;
            case CommandSet::Hardware: opening_ = command.within; break;
            default: opening_ = isInStep_ ? "STEP" : "SFC"; break;
        }
    }

    bool contains(int line) const {
        // The conditions of a chart can be on its first line.
        if (line < 1 || line > count() || (opening_ != "SFC" && opens(line))) return false;
        for (int i = line; i >= 1; --i) {
            if (opens(i)) return true;
            if (closes(i)) return false;
        }
        return false;
    }

    // The last line of the closest body, looking down first. 0 if there is none.
    int endOfClosest(int line) const {
        int start = line;
        while (start <= count() && !opens(start)) ++start;
        if (start > count()) {
            start = std::min(line, count());
            while (start >= 1 && !opens(start)) --start;
        }
        if (start < 1) return 0;
        for (int i = start + 1; i <= count(); ++i) {
            if (closes(i)) return i;
        }
        return 0;
    }

private:
    int count() const { return static_cast<int>(lines_.size()); }
    const std::string& at(int line) const { return lines_[static_cast<std::size_t>(line - 1)]; }
    bool opens(int line) const {
        const std::string word = firstWord(at(line));
        if (word != "ACTION") return word == opening_;
        const std::size_t colon = at(line).find(':');  // ACTION Name : ST
        return colon != std::string::npos && firstWord(at(line).substr(colon + 1)) == opening_;
    }
    bool closes(int line) const {
        const std::string word = firstWord(at(line));
        if (opening_ == "SFC") return word == "END_SFC";
        return isBodyEnd(word);
    }

    const std::vector<std::string>& lines_;
    bool isInStep_;
    std::string opening_;
};

}  // namespace

bool belongsAt(const std::string& source, int line, const Command& command) {
    const std::vector<std::string> lines = splitLines(source);
    return Bodies(lines, command).contains(line);
}

Insertion placeCommand(const std::string& source, int caretLine, const Command& command) {
    const std::vector<std::string> lines = splitLines(source);
    const int count = static_cast<int>(lines.size());
    const auto lineAt = [&](int number) {  // From 1.
        return number >= 1 && number <= count ? lines[static_cast<std::size_t>(number - 1)] : "";
    };
    const auto word = [&](int number) { return firstWord(lineAt(number)); };
    int caret = std::clamp(caretLine, 1, std::max(count, 1));
    if (command.place == Command::Place::Statement) {
        const Bodies bodies(lines, command);
        const int end = bodies.contains(caret) ? 0 : bodies.endOfClosest(caret);
        if (end > 0) {
            // At the end of the body, before any blank lines.
            for (caret = end - 1; caret > 1 && isBlank(lineAt(caret));) --caret;
        }
    }

    Insertion result;
    std::size_t indent = 4;
    bool hasSpaceAround = false;  // Blank lines before and after.
    if (command.place == Place::File) {
        result.afterLine = count;
        indent = 0;
        hasSpaceAround = true;
    } else if (command.place == Place::Declaration) {
        // The end of the VAR block that the caret is in, or else of the last one above.
        int end = 0;
        for (int i = caret; i <= count && end == 0; ++i) {
            if (word(i) == "END_VAR") end = i;
            else if (isOneOf(word(i), {"LADDER", "ST", "FBD", "SFC", "END_PROGRAM"})) break;
        }
        for (int i = caret; i >= 1 && end == 0; --i) {
            if (word(i) == "END_VAR") end = i;
        }
        result.afterLine = end > 0 ? end - 1 : caret;
    } else if (command.symbol == "VAR") {
        // Variables come before every body.
        result.afterLine = caret;
        while (result.afterLine > 0 && word(result.afterLine) != "PROGRAM") --result.afterLine;
        indent = 0;
        hasSpaceAround = true;
    } else if (command.place == Place::Program || command.place == Place::Item) {
        // Before whatever comes next at the same level.
        const bool isProgram = command.place == Place::Program;
        const bool isHardware = command.set == CommandSet::Hardware;
        const bool isChart = isOneOf(toUpper(command.symbol),
                                     {"STEP", "INITIAL", "TRANSITION", "ACTION", ""});
        const auto isEnd = [&](const std::string& here) {
            return isProgram    ? here == "END_PROGRAM"
                   : isHardware ? here == "END_HARDWARE"
                   : isChart ? here == "END_SFC"
                             : isOneOf(here, {"END_LADDER", "END_FBD", "END_ACTION"});
        };
        const auto isBody = [](const std::string& here) {
            return isOneOf(here, {"LADDER", "ST", "FBD", "SFC"});
        };
        int next = caret;
        for (; next <= count && !isEnd(word(next)); ++next) {
            if (next == caret) continue;
            const std::string here = word(next);
            if (isProgram    ? isBody(here)
                : isHardware ? isOneOf(here, {"TASK", "ETHERNET", "SERIAL", "MODULE", "DEVICE",
                                              "IO"})
                : isChart ? isOneOf(here, {"STEP", "TRANSITION", "ACTION"})
                          : isOneOf(here, {"RUNG", "NETWORK"})) {
                break;
            }
            if (isBody(here) || here == "END_PROGRAM") next = count;  // Went too far.
        }
        if (next > count) {
            // The caret is below the body it belongs to.
            next = caret;
            while (next > 1 && !isEnd(word(next))) --next;
        }
        result.afterLine = next - 1;
        while (result.afterLine > 0 && isBlank(lineAt(result.afterLine))) --result.afterLine;
        indent = isProgram ? 0 : 4;
        hasSpaceAround = true;
    } else {
        // Beside the statement at the caret.
        const bool isClosing = isBodyEnd(word(caret));
        result.replacesNext = isBlank(lineAt(caret)) && count > 0;
        result.afterLine = isClosing || result.replacesNext ? caret - 1 : caret;
        int above = result.afterLine;
        while (above > 0 && isBlank(lineAt(above))) --above;
        indent = above > 0 ? lineAt(above).find_first_not_of(" \t") : 0;
        if (isOneOf(word(above), {"ST", "NETWORK", "STEP", "ACTION", "IF", "ELSIF", "ELSE", "CASE",
                                  "FOR", "WHILE", "REPEAT", "TASK", "DEVICE", "IO"}) &&
            lineAt(above).find("END_") == std::string::npos) {
            indent += 4;
        }
    }

    if (hasSpaceAround && result.afterLine > 0 && !isBlank(lineAt(result.afterLine))) {
        result.text = "\n";
        ++result.selectLine;
    }
    std::string content;
    for (char c : command.insert) {
        if (content.empty() || content.back() == '\n') {
            if (c != '\n') content.append(indent, ' ');
        }
        content += c;
    }
    const std::size_t start = content.find('`');
    if (start != std::string::npos) {
        const std::size_t end = content.find('`', start + 1);
        const std::size_t lineStart = content.rfind('\n', start) + 1;  // 0 if there is none.
        result.selectLine += static_cast<int>(
            std::count(content.begin(), content.begin() + static_cast<std::ptrdiff_t>(start), '\n'));
        result.selectColumn = static_cast<int>(start - lineStart);
        result.selectLength = static_cast<int>(end - start - 1);
        content.erase(end, 1);
        content.erase(start, 1);
    } else {
        // Nothing to fill in, so the caret goes to the end.
        result.selectColumn = static_cast<int>(content.size());
    }
    result.text += content;
    if (hasSpaceAround && result.afterLine < count && !isBlank(lineAt(result.afterLine + 1))) {
        result.text += "\n";
    }
    return result;
}

const Command* commandAt(const Picture& picture, int x, int y) {
    const auto isNear = [&](const Shape& shape, int halfWidth, int halfHeight) {
        return std::abs(x - shape.x) <= halfWidth && std::abs(y - shape.y) <= halfHeight;
    };
    const auto named = [](CommandSet set, const std::string& name) -> const Command* {
        for (const Command& command : commandsOf(set)) {
            if (command.name == name) return &command;
        }
        return nullptr;
    };
    constexpr auto ladder = CommandSet::Ladder;
    constexpr auto chart = CommandSet::SequentialFunctionChart;

    for (const PictureItem& item : picture.items) {
        if (y < item.top || y > item.top + item.height) continue;
        const Shape* box = nullptr;
        bool isChart = false;
        for (const Shape& shape : item.shapes) {
            switch (shape.kind) {
                case Shape::Kind::OpenContact:
                    if (isNear(shape, 12, 14)) return named(ladder, "Normally-open contact");
                    break;
                case Shape::Kind::ClosedContact:
                    if (isNear(shape, 12, 14)) return named(ladder, "Normally-closed contact");
                    break;
                case Shape::Kind::Coil:
                    if (!isNear(shape, 14, 14)) break;
                    return named(ladder, shape.text == "S"   ? "Set coil"
                                         : shape.text == "R" ? "Reset coil"
                                                             : "Coil");
                case Shape::Kind::Circle:
                    if (isNear(shape, 6, 6)) {
                        return named(CommandSet::FunctionBlockDiagram, "Inverted input");
                    }
                    break;
                case Shape::Kind::Bar:
                    isChart = true;
                    if (y >= shape.y - 6 && y <= shape.y + 6 && x >= shape.x - 4 &&
                        x <= shape.x2 + 4) {
                        return findCommand(chart, "TRANSITION");
                    }
                    break;
                case Shape::Kind::Box:
                    if (x >= shape.x && x <= shape.x2 && y >= shape.y && y <= shape.y2) {
                        box = &shape;
                    }
                    break;
                default: break;
            }
        }
        if (box == nullptr) continue;
        for (const Shape& shape : item.shapes) {
            if (shape.kind != Shape::Kind::Text || shape.role != Shape::Role::Title ||
                shape.x < box->x || shape.x > box->x2 || shape.y < box->y || shape.y > box->y2) {
                continue;
            }
            if (isChart) return findCommand(chart, "STEP");
            // Ladder has MOVE, and FBD has every other box.
            const Command* found = findCommand(CommandSet::FunctionBlockDiagram, shape.text);
            return found != nullptr ? found : findCommand(ladder, shape.text);
        }
    }
    return nullptr;
}

}  // namespace atropos
