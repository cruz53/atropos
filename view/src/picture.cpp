#include "picture.h"

#include <algorithm>
#include <utility>

#include "drawing.h"

namespace atropos {

namespace drawing {

void append(std::vector<Shape>& to, std::vector<Shape> shapes, int dx, int dy) {
    for (Shape& shape : shapes) {
        shape.x += dx;
        shape.x2 += dx;
        shape.y += dy;
        shape.y2 += dy;
        to.push_back(std::move(shape));
    }
}

std::string toText(const Value& value) {
    if (const auto* variable = std::get_if<Reference>(&value)) return variable->name;
    if (const auto* number = std::get_if<NumberLiteral>(&value)) return number->text;
    if (const auto* time = std::get_if<TimeLiteral>(&value)) return time->text;
    return std::get<BoolLiteral>(value).value ? "TRUE" : "FALSE";
}

std::string toText(const Expression& expression) {
    if (const auto* contact = std::get_if<Contact>(&expression.node)) {
        return (contact->normallyClosed ? "!" : "") + contact->variable.name;
    }
    if (const auto* comparison = std::get_if<Comparison>(&expression.node)) {
        return comparison->name + "(" + toText(comparison->left) + ", " +
               toText(comparison->right) + ")";
    }
    if (const auto* call = std::get_if<FunctionBlockCall>(&expression.node)) {
        return call->instance + ":" + call->type + "(...)";
    }
    const auto& chain = std::get<Chain>(expression.node);
    std::string result = toText(*chain.first);
    for (const Link& link : chain.links) {
        const bool isGroup = std::holds_alternative<Chain>(link.term->node);
        result += link.kind == Link::Kind::Series ? " & " : " | ";
        result += isGroup ? "(" + toText(*link.term) + ")" : toText(*link.term);
    }
    return result;
}

}  // namespace drawing

namespace {

using namespace drawing;

class PictureBuilder {
public:
    PictureBuilder(const MeasureText& measure, const Layout& layout, int width)
        : measure_(measure), layout_(layout), y_(kMargin) {
        picture_.width = width;
    }

    // How wide the picture would have to be for everything to fit.
    int neededWidth() const { return neededWidth_; }

    Picture build(const SourceFile& file) {
        for (const Program& program : file.programs) {
            heading("PROGRAM " + program.name);
            prefix_ = program.name;
            for (const Body& body : program.bodies) std::visit(*this, body);
        }
        picture_.height = y_ + kMargin;
        return std::move(picture_);
    }

    void operator()(const LadderBody& body) {
        heading("LADDER " + body.name);
        rungs(body.rungs);
    }
    void operator()(const FbdBody& body) {
        heading("FBD " + body.name);
        networks(body.networks, prefix_ + "." + body.name);
    }
    void operator()(const SfcBody& body) {
        heading("SFC " + body.name);
        place(drawChart(body, measure_));
        y_ += kMargin;
        for (const SfcAction& action : body.actions) {
            if (const auto* ladder = std::get_if<LadderBody>(&action.logic)) {
                heading("ACTION " + action.name);
                rungs(ladder->rungs);
            } else if (const auto* fbd = std::get_if<FbdBody>(&action.logic)) {
                heading("ACTION " + action.name);
                networks(fbd->networks, prefix_ + "." + body.name + "." + action.name);
            }
        }
    }
    void operator()(const StBody&) {}

private:
    void heading(const std::string& content) {
        picture_.headings.push_back(text(kMargin, y_ + kLineHeight / 2, content,
                                         Shape::Align::Left, Shape::Role::Heading));
        y_ += kLineHeight + 8;
    }

    void rungs(const std::vector<Rung>& items) {
        for (const Rung& rung : items) place(drawRung(rung, measure_, picture_.width));
        y_ += kMargin;
    }

    void networks(const std::vector<FbdNetwork>& items, const std::string& keyPrefix) {
        for (const FbdNetwork& network : items) {
            place(drawNetwork(network, keyPrefix, measure_, layout_));
        }
        y_ += kMargin;
    }

    void place(Drawn drawn) {
        drawn.item.top = y_;
        for (Shape& shape : drawn.item.shapes) {
            shape.y += y_;
            shape.y2 += y_;
        }
        for (Spot& spot : drawn.spots) {
            spot.y += y_;
            spot.originY += y_;
            picture_.spots.push_back(std::move(spot));
        }
        for (Slot& slot : drawn.slots) {
            slot.y += y_;
            picture_.slots.push_back(slot);
        }
        neededWidth_ = std::max(neededWidth_, drawn.width);
        y_ += drawn.item.height;
        picture_.items.push_back(std::move(drawn.item));
    }

    const MeasureText& measure_;
    const Layout& layout_;
    Picture picture_;
    std::string prefix_;
    int y_;
    int neededWidth_ = 0;
};

}  // namespace

Picture drawPicture(const SourceFile& file, const MeasureText& measure, int minimumWidth,
                    const Layout& layout) {
    const int width = std::max(minimumWidth, 200);
    PictureBuilder first(measure, layout, width);
    Picture picture = first.build(file);
    if (first.neededWidth() <= width) return picture;
    // Something did not fit. Draw it again, wide enough, so that all right rails line up.
    return PictureBuilder(measure, layout, first.neededWidth()).build(file);
}

}  // namespace atropos
