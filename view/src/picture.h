// Turns a parsed source file into a drawing: lines, symbols, boxes, and text with
// positions. It knows nothing about windows or fonts, so it can be tested on its own
// and used by any viewer.
//
// Ladder, FBD, and SFC are drawn. Structured Text is not: it is already text.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "ast.h"
#include "layout.h"

namespace atropos {

// Something in a running program that a drawing can show.
struct LivePoint {
    std::string variable;  // Timer1.Q. If empty, the place below.
    SourcePos pos;         // Of a ladder element, an FBD statement, or a transition.
    int pin = 0;           // Which output of it.
};

// When a wire or a symbol is on: if any of these is TRUE.
struct Power {
    bool isAlways = false;    // Joined to the left rail, or to TRUE.
    bool isInverted = false;  // On while FALSE, like a closed contact. Only for one point.
    std::vector<LivePoint> from;
    std::vector<LivePoint> needs;      // All of these have to be TRUE as well,
    std::vector<LivePoint> blockedBy;  // and none of these.
};

struct Shape {
    enum class Kind {
        Wire,           // Line from (x, y) to (x2, y2).
        Rail,           // Power rail, drawn like a wire but heavier.
        OpenContact,    // Centered on (x, y).
        ClosedContact,  // Centered on (x, y).
        Coil,           // Centered on (x, y). The text is "", "S", or "R".
        Box,            // Rectangle with corners (x, y) and (x2, y2).
        Circle,         // An inverted input: a small circle centered on (x, y).
        Dot,            // Where wires join: a filled dot centered on (x, y).
        Arrow,          // A filled arrowhead pointing down at (x, y).
        Bar,            // A chart transition: a heavy line from (x, y) to (x2, y2).
        Text,           // Vertically centered on y; see Align for x.
    };
    enum class Align { Left, Center, Right };
    enum class Role { Name, Title, Detail, Heading, RungName, Error };

    Kind kind = Kind::Wire;
    int x = 0;
    int y = 0;
    int x2 = 0;
    int y2 = 0;
    std::string text;
    Align align = Align::Left;
    Role role = Role::Name;
    int signal = -1;  // In a network: which output this wire carries. For tests.
    int power = -1;   // Index into the powers of the item, or -1 if it is never lit.
    int waiting = -1;  // Lit dimly by this power, while the other one is off.
    bool isAlert = false;  // Lit in the color of a warning.
    LivePoint live;   // What a text is about, if anything.
    bool showsValue = false;  // The value of 'live' is written after the text.
};

// Half the width of a contact and of a coil: wires stop this far from the center.
constexpr int kContactHalfWidth = 5;
constexpr int kCoilHalfWidth = 10;
constexpr int kSymbolHalfHeight = 10;
constexpr int kCircleRadius = 4;

// One rung, network, or chart. A viewer can skip the ones that are out of sight.
struct PictureItem {
    std::string name;
    std::string program;  // The one that it belongs to.
    bool damaged = false;  // Some of it has a syntax error and could not be drawn.
    int top = 0;
    int height = 0;
    std::vector<Shape> shapes;
    std::vector<Power> powers;
};

// A part of the picture that belongs to some lines of the source: a whole rung, one
// FBD box, one chart step, or one transition.
struct Spot {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    SourcePos pos;
    SourcePos end;
    // Only for boxes that can be moved: the name of the box in a Layout, and the point
    // that its position there is measured from.
    std::string boxKey;
    int originX = 0;
    int originY = 0;
};

// One element in the condition of a rung, for dropping something beside it.
struct Slot {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    SourcePos pos;
    SourcePos end;
    // True if it is a branch by itself, as B is in A | B. Because operators are read from
    // left to right, B & C has to go in parentheses there.
    bool isBranch = false;
};

struct Picture {
    int width = 0;
    int height = 0;
    std::vector<Shape> headings;     // Program, body, and action names.
    std::vector<PictureItem> items;  // Top to bottom.
    std::vector<Spot> spots;
    std::vector<Slot> slots;

    bool isEmpty() const { return items.empty(); }
};

// Returns the width of a piece of text in the font it will be drawn with.
using MeasureText = std::function<int(const std::string&)>;

// The picture is at least minimumWidth wide, and ladder fills the width. Boxes that
// are not in the layout are placed automatically. A live picture has room for the values
// of a running program; the file must have no errors then.
Picture drawPicture(const SourceFile& file, const MeasureText& measure, int minimumWidth,
                    const Layout& layout = {}, bool isLive = false);

// Where a live picture gets its values. The first argument is the name of the program.
struct LiveValues {
    std::function<bool(const std::string&, const LivePoint&)> isOn;
    std::function<std::string(const std::string&, const LivePoint&)> text;
};
bool isOn(const PictureItem& item, int power, const LiveValues& values);

// Where a variable is drawn: its name, or a contact or coil that belongs to it.
struct VariableSpot {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    std::string program;
    std::string name;

    bool contains(int px, int py) const {
        return px >= x && px <= x + width && py >= y && py <= y + height;
    }
};
std::vector<VariableSpot> variableSpots(const Picture& picture, const MeasureText& measure);

}  // namespace atropos
