// What the ladder, FBD, and SFC drawings share. Not used outside view/.
#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "picture.h"
#include "types.h"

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

// A text that may be followed by a live value.
struct Label {
    std::string text;
    LivePoint live;
    bool showsValue = false;
    std::string widest;  // The text with the longest value it usually has.
};

inline Shape text(int x, int y, const Label& label, Shape::Align align, Shape::Role role) {
    Shape shape = text(x, y, label.text, align, role);
    shape.live = label.live;
    shape.showsValue = label.showsValue;
    return shape;
}

inline Shape lit(Shape shape, int power) {
    shape.power = power;
    return shape;
}

// Makes labels. In a live picture, everything that is not a BOOL shows its value.
class Labels {
public:
    Labels(const Program& program, bool isLive);
    bool isLive() const { return isLive_; }
    Label of(const Value& value, const std::string& before = "") const;
    Label ofVariable(const std::string& name) const;
    // Any text, with the value of a variable after it.
    Label withValue(const std::string& text, const std::string& variable) const;
    // The value of a place, whose type is not known here.
    Label withValue(const std::string& text, SourcePos pos) const;

private:
    bool isLive_;
    std::map<std::string, ElementaryType> types_;  // By name in upper case.
};

// The powers of one item. Each function returns an index.
class Powers {
public:
    int always() { return add({true, false, {}, {}, {}}); }
    int of(const std::string& variable, bool isInverted = false) {
        return add({false, isInverted, {{variable, {}, 0}}, {}, {}});
    }
    int of(SourcePos pos, int pin = 0) {
        return add({false, false, {{"", pos, pin}}, {}, {}});
    }
    int of(Power power) { return add(std::move(power)); }
    int anyOf(const std::vector<int>& powers);
    std::vector<Power> take() { return std::move(list_); }

private:
    int add(Power power) {
        list_.push_back(std::move(power));
        return static_cast<int>(list_.size()) - 1;
    }
    std::vector<Power> list_;
};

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

Drawn drawRung(const Rung& rung, const MeasureText& measure, const Labels& labels,
               int pictureWidth);
Drawn drawNetwork(const FbdNetwork& network, const std::string& keyPrefix,
                  const MeasureText& measure, const Labels& labels, const Layout& layout);
Drawn drawChart(const SfcBody& chart, const MeasureText& measure, const Labels& labels);

}  // namespace atropos::drawing
