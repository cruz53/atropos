#include "picture.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "catalog.h"
#include "drawing.h"
#include "text.h"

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

namespace {

const char* widestValue(ElementaryType type) {
    switch (type) {
        case ElementaryType::Bool: return "FALSE";
        case ElementaryType::Sint:
        case ElementaryType::Usint:
        case ElementaryType::Int:
        case ElementaryType::Uint: return "-00000";
        case ElementaryType::Dint:
        case ElementaryType::Udint: return "-0000000000";
        case ElementaryType::Real: return "-0.00000e+00";
        case ElementaryType::Time: return "T#00m00.00s";
        case ElementaryType::Lint:
        case ElementaryType::Ulint:
        case ElementaryType::Lreal: break;
    }
    return "-0000000000000000000";
}

}  // namespace

Labels::Labels(const Program& program, bool isLive) : isLive_(isLive) {
    if (!isLive) return;
    for (const Declaration& declaration : program.declarations) {
        ElementaryType type{};
        const bool isElementary = findElementaryType(declaration.typeName, type);
        const StandardFunctionBlock* block = findStandardFunctionBlock(declaration.typeName);
        for (const Reference& name : declaration.names) {
            if (isElementary) types_[toUpper(name.name)] = type;
            if (block == nullptr) continue;
            const auto pin = [&](const Pin& source) {
                types_[toUpper(name.name + "." + std::string(source.name))] = source.type;
            };
            pin(block->powerInput);
            for (const Pin& parameter : block->parameters) pin(parameter);
            for (const Pin& output : block->outputs) pin(output);
        }
    }
    for (const Body& body : program.bodies) {
        const auto* chart = std::get_if<SfcBody>(&body);
        if (chart == nullptr) continue;
        for (const SfcStep& step : chart->steps) {
            types_[toUpper(step.name + ".X")] = ElementaryType::Bool;
            types_[toUpper(step.name + ".T")] = ElementaryType::Time;
        }
    }
}

Label Labels::withValue(const std::string& text, const std::string& variable) const {
    Label label{text, {variable, {}, 0}, false, text};
    const auto type = types_.find(toUpper(variable));
    if (!isLive_ || type == types_.end() || type->second == ElementaryType::Bool) return label;
    label.showsValue = true;
    label.widest += widestValue(type->second);
    return label;
}

Label Labels::withValue(const std::string& text, SourcePos pos) const {
    if (!isLive_) return {text, {}, false, text};
    return {text, {"", pos, 0}, true, text + widestValue(ElementaryType::Real)};
}

Label Labels::of(const Value& value, const std::string& before) const {
    const std::string content = before + toText(value);
    const auto* variable = std::get_if<Reference>(&value);
    if (variable == nullptr) return {content, {}, false, content};
    const Label label = withValue(content + " = ", variable->name);
    return label.showsValue ? label : Label{content, label.live, false, content};
}

Label Labels::ofVariable(const std::string& name) const { return of(Reference{name, {}}); }

int Powers::anyOf(const std::vector<int>& powers) {
    Power joined;
    for (int index : powers) {
        const Power& power = list_[static_cast<std::size_t>(index)];
        joined.isAlways = joined.isAlways || power.isAlways;
        joined.from.insert(joined.from.end(), power.from.begin(), power.from.end());
    }
    return add(std::move(joined));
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
    PictureBuilder(const MeasureText& measure, const Layout& layout, int width, bool isLive)
        : measure_(measure), layout_(layout), isLive_(isLive), y_(kMargin) {
        picture_.width = width;
    }

    // How wide the picture would have to be for everything to fit.
    int neededWidth() const { return neededWidth_; }

    Picture build(const SourceFile& file) {
        for (const Program& program : file.programs) {
            heading("PROGRAM " + program.name);
            prefix_ = program.name;
            labels_ = std::make_unique<Labels>(program, isLive_);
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
        place(drawChart(body, measure_, *labels_));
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
        for (const Rung& rung : items) {
            place(drawRung(rung, measure_, *labels_, picture_.width));
        }
        y_ += kMargin;
    }

    void networks(const std::vector<FbdNetwork>& items, const std::string& keyPrefix) {
        for (const FbdNetwork& network : items) {
            place(drawNetwork(network, keyPrefix, measure_, *labels_, layout_));
        }
        y_ += kMargin;
    }

    void place(Drawn drawn) {
        drawn.item.top = y_;
        drawn.item.program = prefix_;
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
    std::string prefix_;  // The name of the program.
    std::unique_ptr<Labels> labels_;
    bool isLive_;
    int y_;
    int neededWidth_ = 0;
};

}  // namespace

Picture drawPicture(const SourceFile& file, const MeasureText& measure, int minimumWidth,
                    const Layout& layout, bool isLive) {
    const int width = std::max(minimumWidth, 200);
    PictureBuilder first(measure, layout, width, isLive);
    Picture picture = first.build(file);
    if (first.neededWidth() <= width) return picture;
    // Something did not fit. Draw it again, wide enough, so that all right rails line up.
    return PictureBuilder(measure, layout, first.neededWidth(), isLive).build(file);
}

bool isOn(const PictureItem& item, int power, const LiveValues& values) {
    if (power < 0) return false;
    const Power& source = item.powers[static_cast<std::size_t>(power)];
    const bool isAnyOn = source.isAlways ||
                         std::any_of(source.from.begin(), source.from.end(),
                                     [&](const LivePoint& point) {
                                         return values.isOn(item.program, point);
                                     });
    const auto isTrue = [&](const LivePoint& point) { return values.isOn(item.program, point); };
    return isAnyOn != source.isInverted &&
           std::all_of(source.needs.begin(), source.needs.end(), isTrue) &&
           std::none_of(source.blockedBy.begin(), source.blockedBy.end(), isTrue);
}

std::vector<VariableSpot> variableSpots(const Picture& picture, const MeasureText& measure) {
    std::vector<VariableSpot> spots;
    for (const PictureItem& item : picture.items) {
        for (const Shape& shape : item.shapes) {
            VariableSpot spot;
            spot.program = item.program;
            spot.name = shape.live.variable;
            int half = kSymbolHalfHeight;
            if (shape.kind == Shape::Kind::Text) {
                if (spot.name.empty()) continue;
                spot.width = measure(shape.text);
                spot.x = shape.x;
                if (shape.align == Shape::Align::Center) spot.x -= spot.width / 2;
                if (shape.align == Shape::Align::Right) spot.x -= spot.width;
                half = kLineHeight / 2;
            } else if (shape.kind == Shape::Kind::OpenContact ||
                       shape.kind == Shape::Kind::ClosedContact ||
                       shape.kind == Shape::Kind::Coil) {
                const Power& power = item.powers[static_cast<std::size_t>(shape.power)];
                spot.name = power.from.front().variable;
                spot.x = shape.x - kCoilHalfWidth;
                spot.width = 2 * kCoilHalfWidth;
            } else {
                continue;
            }
            spot.y = shape.y - half;
            spot.height = 2 * half;
            spots.push_back(std::move(spot));
        }
    }
    return spots;
}

}  // namespace atropos
