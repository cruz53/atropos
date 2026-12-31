// Turns a parsed source file into a ladder drawing: wires, contacts, coils, and
// boxes with positions. It knows nothing about windows or fonts, so it can be
// tested on its own and used by any viewer.
//
// The picture depends only on the source and the text widths. There is no stored
// layout (spec/language.md section 12).
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "ast.h"

namespace atropos {

struct Shape {
    enum class Kind {
        Wire,           // Line from (x, y) to (x2, y2).
        Rail,           // Power rail, drawn like a wire but heavier.
        OpenContact,    // Centered on (x, y).
        ClosedContact,  // Centered on (x, y).
        Coil,           // Centered on (x, y). The text is "", "S", or "R".
        Box,            // Rectangle with corners (x, y) and (x2, y2).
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
};

// Half the width of a contact and of a coil: wires stop this far from the center.
constexpr int kContactHalfWidth = 5;
constexpr int kCoilHalfWidth = 10;
constexpr int kSymbolHalfHeight = 10;

struct RungPicture {
    std::string name;
    SourcePos pos;  // The rung's name in the source.
    SourcePos end;
    bool damaged = false;  // The rung has a syntax error and could not be drawn.
    int top = 0;
    int height = 0;
    std::vector<Shape> shapes;
};

struct LadderPicture {
    int width = 0;
    int height = 0;
    std::vector<Shape> headings;     // Program and body names.
    std::vector<RungPicture> rungs;  // Top to bottom.
};

// Returns the width of a piece of text in the font it will be drawn with.
using MeasureText = std::function<int(const std::string&)>;

// The right rail is placed so that the picture is at least minimumWidth wide.
LadderPicture drawLadder(const SourceFile& file, const MeasureText& measure, int minimumWidth);

}  // namespace atropos
