// What the ladder, FBD, and SFC drawings share. Not used outside view/.
#pragma once

#include <string>
#include <vector>

#include "picture.h"

namespace atropos::drawing {

constexpr int kMargin = 16;      // Around the whole picture.
constexpr int kLineHeight = 18;  // One line of text.
constexpr int kLead = 14;        // Shortest wire on each side of an element.
constexpr int kBoxPadding = 8;
constexpr int kItemPadding = 10;  // Below a rung, network, or chart.

inline Shape line(Shape::Kind kind, int x, int y, int x2, int y2) {
    Shape shape;
    shape.kind = kind;
    shape.x = x;
    shape.y = y;
    shape.x2 = x2;
    shape.y2 = y2;
    return shape;
}

inline Shape wire(int x, int y, int x2, int y2) {
    return line(Shape::Kind::Wire, x, y, x2, y2);
}

inline Shape text(int x, int y, const std::string& content, Shape::Align align, Shape::Role role) {
    Shape shape = line(Shape::Kind::Text, x, y, x, y);
    shape.text = content;
    shape.align = align;
    shape.role = role;
    return shape;
}

// Adds shapes to a list, moved by (dx, dy).
void append(std::vector<Shape>& to, std::vector<Shape> shapes, int dx, int dy);

std::string toText(const Value& value);
std::string toText(const Expression& expression);  // As it would be written.

// A finished rung, network, or chart, with its top left corner at (0, 0).
struct Drawn {
    PictureItem item;
    std::vector<Spot> spots;
    std::vector<Slot> slots;
    int width = 0;  // How wide the picture has to be for it to fit.
};

Drawn drawRung(const Rung& rung, const MeasureText& measure, int pictureWidth);
Drawn drawNetwork(const FbdNetwork& network, const std::string& keyPrefix,
                  const MeasureText& measure, const Layout& layout);
Drawn drawChart(const SfcBody& chart, const MeasureText& measure);

}  // namespace atropos::drawing
