// Function Block Diagram drawings: boxes in columns, joined by wires.
//
// Placement is automatic (spec/function-block-diagram.md section 5). A box goes one
// column to the right of whatever feeds it. A box that the user has moved keeps the
// position in the layout instead.
#include <algorithm>
#include <map>
#include <utility>

#include "catalog.h"
#include "drawing.h"
#include "functions.h"
#include "text.h"

namespace atropos::drawing {

namespace {

constexpr int kLane = 8;          // Between wires that run side by side.
constexpr int kLabelGap = 4;      // Between a wire and the name at its end.
constexpr int kBoxGap = 14;       // Between boxes in a column.
constexpr int kMaxCheckedBoxes = 300;  // Larger networks are routed without checking.

struct InputPin {
    std::string label;  // Inside the box.
    Label value;        // Outside the box, unless a wire comes in.
    std::string variable;  // The one it reads, if any.
    bool isTrue = false;   // It is the constant TRUE.
    bool isUsed = false;
    bool isInverted = false;
    int sourceBox = -1;  // Where the wire comes from, or -1.
    int sourcePin = 0;
};

struct Box {
    std::string key;    // Unique in the network.
    Label name;         // Above the box: an instance or wire name.
    std::string instance;
    std::string title;  // Empty for a plain connection, which has no box.
    std::vector<InputPin> inputs;
    std::vector<std::string> outputs;  // Labels inside the box.
    std::vector<Label> targets;        // Variables driven by the first output.
    SourcePos pos;
    SourcePos end;

    int column = 0;
    int x = 0;  // Top left corner of the box itself.
    int y = 0;
    int width = 0;
    int height = 0;
    int leftSpace = 0;   // For the names beside the inputs.
    int rightSpace = 0;  // For the names beside the outputs.
    bool isMoved = false;

    bool isPlain() const { return title.empty(); }
    int pinY(std::size_t pin) const {
        const int row = static_cast<int>(pin) * kLineHeight + kLineHeight / 2;
        return y + row + (isPlain() ? 0 : kLineHeight);
    }
    int topSpace() const { return name.text.empty() ? 0 : kLineHeight; }
};

struct Segment {
    int x, y, x2, y2;  // x <= x2 and y <= y2.
    int signal;

    bool isHorizontal() const { return y == y2; }
    bool contains(int px, int py) const { return px >= x && px <= x2 && py >= y && py <= y2; }
};

Segment segment(int x, int y, int x2, int y2, int signal) {
    return {std::min(x, x2), std::min(y, y2), std::max(x, x2), std::max(y, y2), signal};
}

// Two wires that carry different signals may cross, but must not touch in any way that
// looks like a connection.
bool looksConnected(const Segment& a, const Segment& b) {
    if (a.signal == b.signal) return false;
    if (a.x > b.x2 || b.x > a.x2 || a.y > b.y2 || b.y > a.y2) return false;
    const bool aIsPoint = a.x == a.x2 && a.y == a.y2;
    const bool bIsPoint = b.x == b.x2 && b.y == b.y2;
    if (aIsPoint || bIsPoint || a.isHorizontal() == b.isHorizontal()) return true;
    const Segment& across = a.isHorizontal() ? a : b;
    const Segment& down = a.isHorizontal() ? b : a;
    const bool isCrossing = down.x > across.x && down.x < across.x2 && across.y > down.y &&
                            across.y < down.y2;
    return !isCrossing;
}

class NetworkDrawer {
public:
    NetworkDrawer(const MeasureText& measure, const Labels& labels, const Layout& layout,
                  std::string keyPrefix)
        : measure_(measure),
          labels_(labels),
          layout_(layout),
          keyPrefix_(std::move(keyPrefix)) {}

    Drawn draw(const FbdNetwork& network) {
        for (const FbdStatement& statement : network.statements) addBox(statement);
        for (Box& box : boxes_) measureBox(box);
        placeBoxes(false);
        // If a wire could not be drawn clearly, make room between all the columns.
        if (!routeWires()) {
            placeBoxes(true);
            routeWires();
        }

        Drawn drawn;
        const int left = kMargin + kBoxPadding;
        const int top = kLineHeight + 6;
        drawn.item.name = network.name;
        drawn.item.shapes.push_back(text(left, kLineHeight / 2 + 2, network.name,
                                         Shape::Align::Left, Shape::Role::RungName));
        int right = 0;
        int bottom = 0;
        for (const Box& box : boxes_) {
            right = std::max(right, box.x + box.width + box.rightSpace);
            bottom = std::max(bottom, box.y + box.height);
        }
        for (const Segment& wireSegment : segments_) {
            right = std::max(right, wireSegment.x2);
            bottom = std::max(bottom, wireSegment.y2);
        }
        std::vector<Shape> shapes = wireShapes();
        for (const Box& box : boxes_) drawBox(box, shapes);
        drawn.item.powers = powers_.take();
        append(drawn.item.shapes, std::move(shapes), left, top);

        for (const Box& box : boxes_) {
            Spot spot;
            spot.x = left + box.x - (box.isPlain() ? box.leftSpace : 0) - 3;
            spot.y = top + box.y - box.topSpace() - 3;
            spot.width = box.width + 6 + (box.isPlain() ? box.leftSpace + box.rightSpace : 0);
            spot.height = box.height + box.topSpace() + 6;
            spot.pos = box.pos;
            spot.end = box.end;
            spot.boxKey = box.key;
            spot.originX = left + (spot.x - (left + box.x));
            spot.originY = top + (spot.y - (top + box.y));
            drawn.spots.push_back(spot);
        }

        bottom += top;
        if (network.damaged) {
            drawn.item.damaged = true;
            drawn.item.shapes.push_back(text(left, bottom + kLineHeight,
                                             "Part of this network has an error and is not drawn.",
                                             Shape::Align::Left, Shape::Role::Error));
            bottom += 2 * kLineHeight;
        }
        drawn.item.height = bottom + kItemPadding + kLineHeight / 2;
        drawn.width = left + right + kMargin;
        return drawn;
    }

private:
    // ----- From the source to boxes and pins

    void addBox(const FbdStatement& statement) {
        Box box;
        box.pos = statement.pos;
        box.end = statement.end;
        const int index = static_cast<int>(boxes_.size());
        if (const auto* made = std::get_if<FbdWire>(&statement.node)) {
            box.name = labels_.isLive() ? labels_.withValue(made->name + "  ", statement.pos)
                                        : Label{made->name, {}, false, made->name};
            addFunction(box, made->function);
            wires_[toUpper(made->name)] = index;
            box.key = uniqueKey(made->name);
        } else if (const auto* block = std::get_if<FbdBlock>(&statement.node)) {
            box.name = {block->instance, {}, false, block->instance};
            box.instance = block->instance;
            box.title = block->type;
            addBlockPins(box, *block);
            instances_[toUpper(block->instance)] = index;
            box.key = uniqueKey(block->instance);
        } else {
            const auto& output = std::get<FbdOutput>(statement.node);
            if (const auto* function = std::get_if<FbdFunction>(&output.source)) {
                addFunction(box, *function);
            } else {
                box.inputs.push_back(makePin("", std::get<FbdInput>(output.source)));
            }
            for (const Reference& target : output.targets) {
                box.targets.push_back(labels_.of(Value(target)));
            }
            box.key = uniqueKey(output.targets.front().name);
        }
        boxes_.push_back(std::move(box));
    }

    void addFunction(Box& box, const FbdFunction& function) {
        box.title = function.name;
        const std::vector<std::string> labels = inputLabels(function.name);
        for (std::size_t i = 0; i < function.inputs.size(); ++i) {
            box.inputs.push_back(makePin(i < labels.size() ? labels[i] : "", function.inputs[i]));
        }
        box.outputs.push_back("");
    }

    void addBlockPins(Box& box, const FbdBlock& block) {
        const StandardFunctionBlock* standard = findStandardFunctionBlock(block.type);
        if (standard != nullptr) {
            std::vector<Pin> pins = standard->parameters;
            pins.insert(pins.begin(), standard->powerInput);
            for (const Pin& pin : pins) {
                InputPin input;
                input.label = std::string(pin.name);
                box.inputs.push_back(input);
            }
            for (const Pin& pin : standard->outputs) box.outputs.emplace_back(pin.name);
        }
        for (const FbdPin& pin : block.pins) {
            const InputPin made = makePin(pin.name, pin.input);
            const auto existing =
                std::find_if(box.inputs.begin(), box.inputs.end(),
                             [&](const InputPin& input) { return input.label == pin.name; });
            if (existing != box.inputs.end()) *existing = made;
            else box.inputs.push_back(made);
        }
    }

    InputPin makePin(const std::string& label, const FbdInput& input) {
        InputPin pin;
        pin.label = label;
        pin.isUsed = true;
        pin.isInverted = input.inverted;
        pin.value = labels_.of(input.value);
        if (const auto* flag = std::get_if<BoolLiteral>(&input.value)) pin.isTrue = flag->value;
        const auto* variable = std::get_if<Reference>(&input.value);
        if (variable == nullptr) return pin;
        pin.variable = variable->name;

        // A wire, or an output of a block further up, comes in as a line. Anything else
        // is shown by name. That includes feedback, so the one-scan delay is visible.
        const std::size_t dot = variable->name.find('.');
        const std::string base = toUpper(variable->name.substr(0, dot));
        if (dot == std::string::npos) {
            const auto found = wires_.find(base);
            if (found != wires_.end()) pin.sourceBox = found->second;
            return pin;
        }
        const auto found = instances_.find(base);
        if (found == instances_.end()) return pin;
        const std::vector<std::string>& outputs =
            boxes_[static_cast<std::size_t>(found->second)].outputs;
        for (std::size_t i = 0; i < outputs.size(); ++i) {
            if (!sameName(outputs[i], variable->name.substr(dot + 1))) continue;
            pin.sourceBox = found->second;
            pin.sourcePin = static_cast<int>(i);
        }
        return pin;
    }

    // Program.Body.Network.Box, with #2 and so on if the name was used before.
    std::string uniqueKey(const std::string& name) {
        const int count = ++keyCounts_[toUpper(name)];
        return keyPrefix_ + "." + name + (count == 1 ? "" : "#" + std::to_string(count));
    }

    // ----- Placement

    void measureBox(Box& box) const {
        const std::size_t rows =
            std::max({box.inputs.size(), box.outputs.size(), std::size_t{1}});
        int inputWidth = 0;
        int outputWidth = 0;
        int valueWidth = 0;
        int targetWidth = 0;
        for (const InputPin& pin : box.inputs) {
            inputWidth = std::max(inputWidth, measure_(pin.label));
            if (pin.isUsed && pin.sourceBox < 0) {
                valueWidth = std::max(valueWidth, measure_(pin.value.widest) + kLabelGap);
            }
        }
        for (std::size_t i = 0; i < box.outputs.size(); ++i) {
            outputWidth = std::max(outputWidth, measure_(outputLabel(box, i).widest));
        }
        for (const Label& target : box.targets) {
            targetWidth = std::max(targetWidth, measure_(target.widest) + kLabelGap);
        }
        if (box.isPlain()) {
            box.width = 2 * kLead;
            box.height = kLineHeight * static_cast<int>(std::max<std::size_t>(1, box.targets.size()));
            box.leftSpace = valueWidth;
            box.rightSpace = targetWidth;
            return;
        }
        const int labels = inputWidth + outputWidth + (inputWidth + outputWidth > 0 ? 20 : 0);
        box.width = std::max({labels, measure_(box.title), 24}) + 2 * kBoxPadding;
        box.height = kLineHeight * static_cast<int>(rows + 1) + 4;
        // Extra targets hang below the first, beside the box.
        const int targetHeight =
            kLineHeight * static_cast<int>(box.targets.size() + 1) + 4;
        box.height = std::max(box.height, targetHeight);
        box.leftSpace = kLead + valueWidth;
        box.rightSpace = std::max(kLead + targetWidth, measure_(box.name.widest) - box.width);
    }

    void placeBoxes(bool addSpace) {
        signals_.clear();
        laneOf_.clear();
        int columns = 1;
        for (Box& box : boxes_) {
            for (const InputPin& pin : box.inputs) {
                if (pin.sourceBox < 0) continue;
                box.column = std::max(box.column, at(pin.sourceBox).column + 1);
            }
            columns = std::max(columns, box.column + 1);
        }

        // Every output that feeds a wire gets its own lane beside its column. Wires that
        // skip a column may need lanes in front of the column they go to.
        std::vector<int> lanes(static_cast<std::size_t>(columns));
        std::vector<bool> isSkippedTo(static_cast<std::size_t>(columns), addSpace);
        for (const Box& box : boxes_) {
            for (const InputPin& pin : box.inputs) {
                if (pin.sourceBox < 0) continue;
                const std::pair<int, int> output{pin.sourceBox, pin.sourcePin};
                if (signals_.count(output) == 0) {
                    const int signal = static_cast<int>(signals_.size());
                    signals_[output] = signal;
                    laneOf_.push_back(lanes[column(at(pin.sourceBox))]++);
                }
                if (box.column > at(pin.sourceBox).column + 1) isSkippedTo[column(box)] = true;
            }
        }

        std::vector<int> leftSpace(static_cast<std::size_t>(columns));
        std::vector<int> width(static_cast<std::size_t>(columns));
        for (const Box& box : boxes_) {
            leftSpace[column(box)] = std::max(leftSpace[column(box)], box.leftSpace);
            width[column(box)] = std::max(width[column(box)], box.width + box.rightSpace);
        }
        std::vector<int> start(static_cast<std::size_t>(columns));
        columnStart_.resize(static_cast<std::size_t>(columns));
        columnEnd_.resize(static_cast<std::size_t>(columns));
        int x = 0;
        for (std::size_t i = 0; i < start.size(); ++i) {
            if (isSkippedTo[i]) x += kLane * (static_cast<int>(signals_.size()) + 1);
            columnStart_[i] = x;
            start[i] = x + leftSpace[i];
            columnEnd_[i] = start[i] + width[i];
            x = columnEnd_[i] + kLane * (lanes[i] + 2);
        }

        std::vector<int> nextFree(static_cast<std::size_t>(columns));
        for (Box& box : boxes_) {
            const std::size_t i = column(box);
            box.x = start[i];
            box.y = nextFree[i] + box.topSpace();
            // Line the box up with the first wire that comes in, so that it runs straight.
            for (std::size_t pin = 0; pin < box.inputs.size(); ++pin) {
                const InputPin& input = box.inputs[pin];
                if (input.sourceBox < 0) continue;
                const int sourceY =
                    at(input.sourceBox).pinY(static_cast<std::size_t>(input.sourcePin));
                box.y = std::max(box.y, box.y + sourceY - box.pinY(pin));
                break;
            }
            nextFree[i] = box.y + box.height + kBoxGap;
        }

        for (Box& box : boxes_) {
            const BoxPosition* position = layout_.find(box.key);
            if (position == nullptr) continue;
            box.isMoved = true;
            box.x = std::max(position->x, box.leftSpace);
            box.y = std::max(position->y, box.topSpace());
        }
    }

    // ----- Wires

    // Returns false if some wire had to be drawn where it may be misread.
    bool routeWires() {
        segments_.clear();
        pins_.clear();
        isEverythingClear_ = true;
        isChecked_ = boxes_.size() <= kMaxCheckedBoxes;
        int bottom = 0;
        for (const Box& box : boxes_) {
            bottom = std::max(bottom, box.y + box.height);
            if (isChecked_) reservePins(box);
        }
        for (std::size_t index = 0; index < boxes_.size(); ++index) {
            const Box& box = boxes_[index];
            for (std::size_t pin = 0; pin < box.inputs.size(); ++pin) {
                if (box.inputs[pin].sourceBox >= 0) routeWire(index, pin, bottom);
            }
        }
        return isEverythingClear_;
    }

    // Where the wires of a signal turn, to the right of the box that they come from.
    int laneX(const Box& from, int signal) const {
        const int right = from.x + from.width + kLead;
        const int edge = from.isMoved ? right : std::max(right, columnEnd_[column(from)]);
        return edge + kLane * (1 + laneOf_[static_cast<std::size_t>(signal)]);
    }

    // The line at each pin belongs to one signal, out to where an output turns. No other
    // wire may touch it.
    void reservePins(const Box& box) {
        const int right = box.x + box.width;
        for (std::size_t i = 0; i < box.inputs.size(); ++i) {
            const InputPin& pin = box.inputs[i];
            if (!pin.isUsed) continue;
            const int own = -2 - static_cast<int>(pins_.size());  // No signal has this number.
            const int signal =
                pin.sourceBox < 0 ? own : signals_.at({pin.sourceBox, pin.sourcePin});
            const int y = box.pinY(i);
            if (box.isPlain()) pins_.push_back(segment(box.x, y, right, y, signal));
            else pins_.push_back(segment(box.x - kLead, y, box.x, y, signal));
        }
        for (std::size_t i = 0; i < box.outputs.size(); ++i) {
            const auto found = signals_.find({indexOf(box), static_cast<int>(i)});
            if (found == signals_.end()) continue;
            const int y = box.pinY(i);
            pins_.push_back(segment(right, y, laneX(box, found->second), y, found->second));
        }
    }

    void routeWire(std::size_t target, std::size_t pin, int bottom) {
        const InputPin& input = boxes_[target].inputs[pin];
        const Box& from = at(input.sourceBox);
        const Box& to = boxes_[target];
        const int signal = signals_.at({input.sourceBox, input.sourcePin});

        const int x1 = from.x + from.width + kLead;
        const int y1 = from.pinY(static_cast<std::size_t>(input.sourcePin));
        const int x2 = to.x - (to.isPlain() ? 0 : kLead);
        const int y2 = to.pinY(pin);
        const int out = laneX(from, signal);

        const auto direct = [&](int turn) {
            return std::vector<Segment>{segment(x1, y1, turn, y1, signal),
                                        segment(turn, y1, turn, y2, signal),
                                        segment(turn, y2, x2, y2, signal)};
        };
        std::vector<Segment> path = direct(out);
        if (out <= x2 && isClear(path, input.sourceBox, static_cast<int>(target))) {
            keep(path);
            return;
        }
        // Go around: down below all the boxes, across, and up in front of the target.
        // Each signal has its own lanes, so that wires which do this stay apart.
        const int laneCount = std::max(1, static_cast<int>(signals_.size()));
        const int edge = to.isMoved ? to.x - to.leftSpace : columnStart_[column(to)];
        std::vector<Segment> best;
        for (int attempt = 0; attempt < laneCount; ++attempt) {
            const int in = edge - kLane * (1 + (signal + attempt) % laneCount);
            const int below = bottom + kLane * (1 + signal);
            path = {segment(x1, y1, out, y1, signal), segment(out, y1, out, below, signal),
                    segment(in, below, out, below, signal), segment(in, y2, in, below, signal),
                    segment(in, y2, x2, y2, signal)};
            if (best.empty()) best = path;
            if (!isClear(path, input.sourceBox, static_cast<int>(target))) continue;
            keep(path);
            return;
        }
        isEverythingClear_ = false;
        keep(best);
    }

    // Does the path avoid every box, and every wire of another signal?
    bool isClear(const std::vector<Segment>& path, int source, int target) const {
        if (!isChecked_) return true;
        for (const Segment& part : path) {
            for (std::size_t i = 0; i < boxes_.size(); ++i) {
                const Box& box = boxes_[i];
                // A wire may pass the names beside the boxes that it joins.
                const bool isEnd = static_cast<int>(i) == source || static_cast<int>(i) == target;
                const int left = box.x - (isEnd ? 0 : box.leftSpace);
                const int right = box.x + box.width + (isEnd ? 0 : box.rightSpace);
                const int top = box.y - (isEnd ? 0 : box.topSpace());
                if (box.isPlain() && isEnd) continue;
                if (part.x < right && part.x2 > left && part.y < box.y + box.height &&
                    part.y2 > top) {
                    return false;
                }
            }
            for (const Segment& other : segments_) {
                if (looksConnected(part, other)) return false;
            }
            for (const Segment& pin : pins_) {
                if (looksConnected(part, pin)) return false;
            }
        }
        return true;
    }

    void keep(const std::vector<Segment>& path) {
        for (const Segment& part : path) {
            if (part.x != part.x2 || part.y != part.y2) segments_.push_back(part);
        }
    }

    std::vector<Shape> wireShapes() {
        std::vector<Shape> shapes;
        const auto signal = [](const Segment& part) { return static_cast<std::size_t>(part.signal); };
        std::vector<int> powerOf(signals_.size());  // By signal.
        for (const auto& [output, number] : signals_) {
            powerOf[static_cast<std::size_t>(number)] =
                powers_.of(at(output.first).pos, output.second);
        }
        for (const Segment& part : segments_) {
            shapes.push_back(lit(wire(part.x, part.y, part.x2, part.y2), powerOf[signal(part)]));
            shapes.back().signal = part.signal;
        }
        if (!isChecked_) return shapes;
        // A dot where one signal goes three or four ways, to tell it from a crossing.
        std::map<std::pair<int, int>, int> dots;
        for (const Segment& part : segments_) {
            for (const auto& [x, y] : {std::pair{part.x, part.y}, std::pair{part.x2, part.y2}}) {
                bool goesLeft = false, goesRight = false, goesUp = false, goesDown = false;
                for (const Segment& other : segments_) {
                    if (other.signal != part.signal || !other.contains(x, y)) continue;
                    if (other.isHorizontal()) {
                        goesLeft = goesLeft || other.x < x;
                        goesRight = goesRight || other.x2 > x;
                    } else {
                        goesUp = goesUp || other.y < y;
                        goesDown = goesDown || other.y2 > y;
                    }
                }
                if (goesLeft + goesRight + goesUp + goesDown >= 3) dots[{x, y}] = part.signal;
            }
        }
        for (const auto& [point, number] : dots) {
            shapes.push_back(
                lit(line(Shape::Kind::Dot, point.first, point.second, point.first, point.second),
                    powerOf[static_cast<std::size_t>(number)]));
            shapes.back().signal = number;
        }
        return shapes;
    }

    // ----- Boxes

    // Inside the box. In a live picture, a number shows its value there.
    Label outputLabel(const Box& box, std::size_t pin) const {
        const std::string& name = box.outputs[pin];
        if (!box.instance.empty()) {
            const Label label = labels_.withValue(name + " = ", box.instance + "." + name);
            if (label.showsValue) return label;
        }
        return {name, {}, false, name};
    }

    // The power on the wire that goes into a pin, before any circle.
    int inputPower(const InputPin& pin) {
        if (pin.sourceBox >= 0) return powers_.of(at(pin.sourceBox).pos, pin.sourcePin);
        if (!pin.variable.empty()) return powers_.of(pin.variable);
        return pin.isTrue ? powers_.always() : -1;
    }

    void drawBox(const Box& box, std::vector<Shape>& shapes) {
        const int right = box.x + box.width;
        if (!box.isPlain()) {
            shapes.push_back(
                line(Shape::Kind::Box, box.x, box.y, right, box.y + box.height));
            shapes.push_back(text((box.x + right) / 2, box.y + kLineHeight / 2 + 1, box.title,
                                  Shape::Align::Center, Shape::Role::Title));
        }
        if (!box.name.text.empty()) {
            shapes.push_back(text(box.x, box.y - kLineHeight / 2, box.name, Shape::Align::Left,
                                  box.instance.empty() ? Shape::Role::RungName
                                                       : Shape::Role::Name));
        }
        for (std::size_t i = 0; i < box.inputs.size(); ++i) {
            const InputPin& pin = box.inputs[i];
            const int y = box.pinY(i);
            shapes.push_back(text(box.x + kBoxPadding, y, pin.label, Shape::Align::Left,
                                  Shape::Role::Detail));
            if (!pin.isUsed) continue;
            const int power = inputPower(pin);
            const int start = box.isPlain() ? box.x : box.x - kLead;
            const int stop = box.isPlain() ? right : box.x;
            if (pin.isInverted) {
                const int circle = stop - kCircleRadius;
                shapes.push_back(lit(wire(start, y, circle - kCircleRadius, y), power));
                shapes.push_back(line(Shape::Kind::Circle, circle, y, circle, y));
            } else {
                shapes.push_back(lit(wire(start, y, stop, y), power));
            }
            if (pin.sourceBox < 0) {
                shapes.push_back(text(start - kLabelGap, y, pin.value, Shape::Align::Right,
                                      Shape::Role::Name));
            }
        }
        for (std::size_t i = 0; i < box.outputs.size(); ++i) {
            const int y = box.pinY(i);
            shapes.push_back(text(right - kBoxPadding, y, outputLabel(box, i), Shape::Align::Right,
                                  Shape::Role::Detail));
            const std::pair<int, int> output{indexOf(box), static_cast<int>(i)};
            if (signals_.count(output) != 0 || (i == 0 && !box.targets.empty())) {
                shapes.push_back(lit(wire(right, y, right + kLead, y),
                                     powers_.of(box.pos, static_cast<int>(i))));
            }
        }
        const int end = box.isPlain() ? right : right + kLead;
        // What the targets get. A connection without a box has no output of its own.
        int power = powers_.of(box.pos);
        if (box.isPlain()) {
            const InputPin& pin = box.inputs.front();
            power = inputPower(pin);
            if (pin.isInverted) power = powers_.of(box.targets.front().live.variable);
        }
        for (std::size_t i = 0; i < box.targets.size(); ++i) {
            const int y = box.pinY(i);
            shapes.push_back(text(end + kLabelGap, y, box.targets[i], Shape::Align::Left,
                                  Shape::Role::Name));
            if (i > 0) shapes.push_back(lit(wire(end - 6, y, end, y), power));
        }
        if (box.targets.size() > 1) {
            shapes.push_back(
                lit(wire(end - 6, box.pinY(0), end - 6, box.pinY(box.targets.size() - 1)), power));
        }
    }

    Box& at(int index) { return boxes_[static_cast<std::size_t>(index)]; }
    const Box& at(int index) const { return boxes_[static_cast<std::size_t>(index)]; }
    int indexOf(const Box& box) const { return static_cast<int>(&box - boxes_.data()); }
    static std::size_t column(const Box& box) { return static_cast<std::size_t>(box.column); }

    const MeasureText& measure_;
    const Labels& labels_;
    Powers powers_;
    const Layout& layout_;
    std::string keyPrefix_;
    std::vector<Box> boxes_;  // In source order.
    std::map<std::string, int> wires_;      // Wire name to box, keyed by upper case.
    std::map<std::string, int> instances_;  // Instance name to box.
    std::map<std::string, int> keyCounts_;
    std::map<std::pair<int, int>, int> signals_;  // Box and output pin to signal number.
    std::vector<int> laneOf_;                     // By signal number.
    std::vector<int> columnStart_;  // Including the names beside the boxes.
    std::vector<int> columnEnd_;
    std::vector<Segment> segments_;
    std::vector<Segment> pins_;
    bool isChecked_ = true;
    bool isEverythingClear_ = true;
};

}  // namespace

Drawn drawNetwork(const FbdNetwork& network, const std::string& keyPrefix,
                  const MeasureText& measure, const Labels& labels, const Layout& layout) {
    return NetworkDrawer(measure, labels, layout, keyPrefix + "." + network.name).draw(network);
}

}  // namespace atropos::drawing
