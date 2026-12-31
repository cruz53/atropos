// Sequential Function Chart drawings (spec/sequential-function-chart.md section 9).
//
// The chart is followed from its initial step. Each step is drawn once. A transition to
// a step that is already drawn ends in an arrow with the name of that step.
#include <algorithm>
#include <map>
#include <set>
#include <utility>

#include "drawing.h"
#include "text.h"

namespace atropos::drawing {

namespace {

constexpr int kStepHeight = 32;
constexpr int kStepGap = 12;        // Of line between a step and what follows it.
constexpr int kBarHalfWidth = 12;   // Of a transition.
constexpr int kBranchSpace = 28;    // Between paths that run side by side.
constexpr int kMaxDepth = 40;       // Of paths inside paths. More are drawn separately.
constexpr std::size_t kMaxCondition = 70;  // Letters of a condition to show.

// Part of a chart. The line into it enters at (0, 0).
struct Flow {
    int left = 0;   // Space needed to the left of the line, as a positive number.
    int right = 0;
    int height = 0;
    std::vector<Shape> shapes;
    std::vector<Spot> spots;

    void widen(int toLeft, int toRight) {
        left = std::max(left, toLeft);
        right = std::max(right, toRight);
    }
    void add(Flow flow, int dx, int dy) {
        append(shapes, std::move(flow.shapes), dx, dy);
        for (Spot& spot : flow.spots) {
            spot.x += dx;
            spot.y += dy;
            spots.push_back(std::move(spot));
        }
        widen(flow.left - dx, flow.right + dx);
        height = std::max(height, dy + flow.height);
    }
};

class ChartDrawer {
public:
    ChartDrawer(const SfcBody& chart, const MeasureText& measure, const Labels& labels)
        : chart_(chart), measure_(measure), labels_(labels) {
        for (std::size_t i = 0; i < chart.steps.size(); ++i) {
            stepIndex_.emplace(toUpper(chart.steps[i].name), static_cast<int>(i));
        }
        isDrawn_.resize(chart.steps.size());
        isTransitionDrawn_.resize(chart.transitions.size());
    }

    Drawn draw() {
        Drawn drawn;
        drawn.item.name = chart_.name;
        int y = 4;
        int width = 0;
        int number = 0;
        for (const auto& [word, condition] :
             {std::pair{"RESET", chart_.reset.get()}, std::pair{"CLEAR", chart_.clear.get()},
              std::pair{"HOLD", chart_.hold.get()}}) {
            const int pin = number++;
            if (condition == nullptr) continue;
            interrupts_.push_back({"", chart_.pos, pin});
            const std::string content = std::string(word) + " WHEN " + shorten(toText(*condition));
            Shape line = lit(text(kMargin + kBoxPadding, y + kLineHeight / 2, content,
                                  Shape::Align::Left, Shape::Role::Detail),
                             powers_.of(chart_.pos, pin));
            line.isAlert = true;
            drawn.item.shapes.push_back(std::move(line));
            width = std::max(width, measure_(content) + 2 * kMargin + kBoxPadding);
            y += kLineHeight;
        }
        y += kStepGap;

        std::vector<int> order;  // The initial step first, then any that nothing leads to.
        for (std::size_t i = 0; i < chart_.steps.size(); ++i) {
            if (chart_.steps[i].initial) order.insert(order.begin(), static_cast<int>(i));
            else order.push_back(static_cast<int>(i));
        }
        for (int step : order) {
            if (isDrawn_[index(step)]) continue;
            Flow flow = follow(step, -1, 0);
            const int x = kMargin + kBoxPadding + flow.left;
            append(drawn.item.shapes, std::move(flow.shapes), x, y);
            for (Spot& spot : flow.spots) {
                spot.x += x;
                spot.y += y;
                drawn.spots.push_back(std::move(spot));
            }
            width = std::max(width, x + flow.right + kMargin);
            y += flow.height + 2 * kStepGap;
        }
        drawn.item.height = y;
        drawn.item.powers = powers_.take();
        drawn.width = width;
        return drawn;
    }

private:
    // Draws from a step, or from a transition if 'transition' is not -1, down to where
    // the path ends or joins another.
    Flow follow(int step, int transition, int depth) {
        Flow flow;
        int y = 0;
        std::vector<int> choices;
        if (transition >= 0) choices.push_back(transition);

        for (;;) {
            if (choices.empty()) {
                y = drawStep(step, y, flow);
                choices = transitionsFrom(step);
                if (choices.empty()) break;  // The end, or the start of a join.
                y = down(flow, y, kStepGap);
            }
            const int chosen = drawChoices(choices, y, depth, flow);
            choices.clear();
            if (chosen < 0) break;

            const std::vector<Reference>& targets = chart_.transitions[index(chosen)].to;
            if (targets.size() == 1) {
                step = find(targets.front());
                if (step < 0 || isDrawn_[index(step)]) {
                    y = drawJump(targets.front().name, 0, y, flow);
                    break;
                }
                continue;
            }
            // Joins that can only happen after these paths continue the chart.
            choices = drawParallel(targets, y, depth, flow);
            if (choices.empty()) break;
        }
        flow.height = std::max(flow.height, y);
        return flow;
    }

    int drawStep(int step, int y, Flow& flow) {
        const SfcStep& source = chart_.steps[index(step)];
        isDrawn_[index(step)] = true;
        const Label label = labels_.isLive() ? labels_.withValue(source.name + "   ", source.name + ".T")
                                             : Label{source.name, {}, false, source.name};
        const int width = std::max(measure_(label.widest) + 28, 72);
        const int isActive = powers_.of(source.name + ".X");
        const int left = -width / 2;

        std::vector<std::string> rows;
        for (const auto& item : source.items) {
            if (const auto* coil = std::get_if<Coil>(&item)) {
                rows.push_back(coil->variable.name +
                               (coil->kind == Coil::Kind::Set     ? " (S)"
                                : coil->kind == Coil::Kind::Reset ? " (R)"
                                                                  : ""));
            } else {
                const auto& run = std::get<SfcRun>(item);
                rows.push_back("DO " + run.action.name +
                               (run.when == SfcRun::When::Entry  ? " (ENTRY)"
                                : run.when == SfcRun::When::Exit ? " (EXIT)"
                                                                 : ""));
            }
        }
        const int rowsHeight = static_cast<int>(rows.size()) * kLineHeight + 6;
        const int height = std::max(kStepHeight, rows.empty() ? 0 : rowsHeight);

        flow.shapes.push_back(
            lit(line(Shape::Kind::Box, left, y, left + width, y + height), isActive));
        if (source.initial) {
            flow.shapes.push_back(
                lit(line(Shape::Kind::Box, left + 3, y + 3, left + width - 3, y + height - 3),
                    isActive));
        }
        flow.shapes.push_back(text(0, y + height / 2, label, Shape::Align::Center,
                                   Shape::Role::Title));
        int right = left + width;
        if (!rows.empty()) {
            int rowWidth = 0;
            for (const std::string& row : rows) rowWidth = std::max(rowWidth, measure_(row));
            const int boxLeft = right + kLead;
            const int middle = y + height / 2;
            const int boxRight = boxLeft + rowWidth + 2 * kBoxPadding;
            flow.shapes.push_back(wire(right, middle, boxLeft, middle));
            const int boxTop = middle - rowsHeight / 2;
            flow.shapes.push_back(
                line(Shape::Kind::Box, boxLeft, boxTop, boxRight, boxTop + rowsHeight));
            for (std::size_t i = 0; i < rows.size(); ++i) {
                flow.shapes.push_back(text(
                    boxLeft + kBoxPadding,
                    boxTop + 3 + static_cast<int>(i) * kLineHeight + kLineHeight / 2, rows[i],
                    Shape::Align::Left, Shape::Role::Detail));
            }
            right = boxRight;
        }
        flow.widen(-left, right);
        addSpot(flow, left - 3, y - 3, right - left + 6, height + 6, source.pos, source.end);
        return y + height;
    }

    // Draws the transitions that leave one place. If the chart goes on below, returns
    // the transition that it goes on from; if not, returns -1.
    int drawChoices(const std::vector<int>& choices, int& y, int depth, Flow& flow) {
        for (int choice : choices) isTransitionDrawn_[index(choice)] = true;
        const bool isChoice = choices.size() > 1;

        std::vector<int> goingOn;  // Those that lead to a step that is not drawn yet.
        for (int choice : choices) {
            for (const Reference& target : chart_.transitions[index(choice)].to) {
                const int step = find(target);
                if (step < 0 || isDrawn_[index(step)]) continue;
                goingOn.push_back(choice);
                break;
            }
        }

        if (goingOn.size() > 1 && depth < kMaxDepth) {
            // Several real paths: side by side, in source order.
            std::vector<Flow> paths;
            for (std::size_t i = 0; i < choices.size(); ++i) {
                priority_ = static_cast<int>(i) + 1;
                paths.push_back(follow(-1, choices[i], depth + 1));
            }
            const std::vector<int> positions = spread(paths);
            flow.shapes.push_back(wire(positions.front(), y, positions.back(), y));
            for (std::size_t i = 0; i < paths.size(); ++i) {
                flow.add(std::move(paths[i]), positions[i], y);
            }
            y = flow.height;
            return -1;
        }

        // One path goes on, straight down. The others only jump, so they fit beside it.
        const int main = goingOn.empty() ? choices.front() : goingOn.front();
        const int top = y;
        int x = 0;
        for (std::size_t i = 0; i < choices.size(); ++i) {
            if (choices[i] == main) {
                const int number =
                    isChoice ? static_cast<int>(i) + 1 : std::exchange(priority_, 0);
                x = drawTransition(main, number, 0, top, flow);
            }
        }
        int bottom = top + 2 * kStepGap;
        for (std::size_t i = 0; i < choices.size(); ++i) {
            if (choices[i] == main) continue;
            x += kBranchSpace + kBarHalfWidth;
            flow.shapes.push_back(wire(0, top, x, top));
            const int right = drawTransition(choices[i], static_cast<int>(i) + 1, x, top, flow);
            std::string names;
            for (const Reference& target : chart_.transitions[index(choices[i])].to) {
                names += (names.empty() ? "" : ", ") + target.name;
            }
            bottom = std::max(bottom, drawJump(names, x, top + 2 * kStepGap, flow));
            x = right;
        }
        y = down(flow, top + 2 * kStepGap, bottom - top - 2 * kStepGap);
        return main;
    }

    // A transition is only lit when it is about to fire. If its condition is TRUE but it has
    // to wait for something else, it is dim.
    int canFire(const SfcTransition& transition) {
        Power power;
        power.from.push_back({"", transition.pos, 0});
        for (const Reference& step : transition.from) {
            power.needs.push_back({step.name + ".X", {}, 0});
        }
        power.blockedBy = interrupts_;
        return powers_.of(std::move(power));
    }

    // The bar and its label. Returns how far right they reach.
    int drawTransition(int transition, int number, int x, int y, Flow& flow) {
        const SfcTransition& source = chart_.transitions[index(transition)];
        const int bar = y + kStepGap;
        flow.shapes.push_back(wire(x, y, x, y + 2 * kStepGap));
        flow.shapes.push_back(
            lit(line(Shape::Kind::Bar, x - kBarHalfWidth, bar, x + kBarHalfWidth, bar),
                canFire(source)));
        flow.shapes.back().waiting = powers_.of(source.pos);
        const std::string label = (number > 0 ? std::to_string(number) + ". " : "") +
                                  source.name + ": " + shorten(toText(*source.condition));
        const int labelLeft = x + kBarHalfWidth + 6;
        flow.shapes.push_back(
            text(labelLeft, bar, label, Shape::Align::Left, Shape::Role::Detail));
        const int right = labelLeft + measure_(label);
        flow.widen(kBarHalfWidth - x, right);
        addSpot(flow, x - kBarHalfWidth - 4, bar - kLineHeight / 2, right - x + kBarHalfWidth + 8,
                kLineHeight, source.pos, source.end);
        return right;
    }

    // Draws paths that run at the same time. Returns the transitions that join them.
    std::vector<int> drawParallel(const std::vector<Reference>& targets, int& y, int depth,
                                  Flow& flow) {
        const std::vector<bool> before = isDrawn_;
        std::vector<Flow> paths;
        for (const Reference& target : targets) {
            const int step = find(target);
            if (step < 0 || isDrawn_[index(step)] || depth >= kMaxDepth) {
                Flow jump;
                jump.height = drawJump(target.name, 0, 0, jump);
                paths.push_back(std::move(jump));
            } else {
                paths.push_back(follow(step, -1, depth + 1));
            }
        }
        const std::vector<int> positions = spread(paths);
        doubleLine(flow, positions.front(), positions.back(), y);
        y += kStepGap;
        int height = 0;
        for (const Flow& path : paths) height = std::max(height, path.height);
        std::vector<int> ends;
        for (std::size_t i = 0; i < paths.size(); ++i) {
            flow.shapes.push_back(wire(positions[i], y - kStepGap, positions[i], y));
            ends.push_back(y + paths[i].height);
            flow.add(std::move(paths[i]), positions[i], y);
        }
        y += height + kStepGap;

        std::vector<int> joins;
        for (std::size_t i = 0; i < chart_.transitions.size(); ++i) {
            const std::vector<Reference>& from = chart_.transitions[i].from;
            if (from.size() < 2 || isTransitionDrawn_[i]) continue;
            const bool isHere = std::all_of(from.begin(), from.end(), [&](const Reference& name) {
                const int step = find(name);
                return step >= 0 && isDrawn_[index(step)] && !before[index(step)];
            });
            if (isHere) joins.push_back(static_cast<int>(i));
        }
        if (joins.empty()) return joins;
        for (std::size_t i = 0; i < ends.size(); ++i) {
            flow.shapes.push_back(wire(positions[i], ends[i], positions[i], y));
        }
        doubleLine(flow, positions.front(), positions.back(), y);
        y += 4;
        return joins;
    }

    // An arrow with the name of the step to go to. Returns the bottom.
    int drawJump(const std::string& name, int x, int y, Flow& flow) {
        flow.shapes.push_back(wire(x, y, x, y + 6));
        flow.shapes.push_back(line(Shape::Kind::Arrow, x, y + 12, x, y + 12));
        flow.shapes.push_back(
            text(x, y + 14 + kLineHeight / 2, name, Shape::Align::Center, Shape::Role::Name));
        const int half = measure_(name) / 2 + 4;
        flow.widen(half - x, half + x);
        return y + 14 + kLineHeight;
    }

    static int down(Flow& flow, int y, int length) {
        if (length > 0) flow.shapes.push_back(wire(0, y, 0, y + length));
        return y + length;
    }

    static void doubleLine(Flow& flow, int left, int right, int y) {
        flow.shapes.push_back(wire(left - 10, y, right + 10, y));
        flow.shapes.push_back(wire(left - 10, y + 4, right + 10, y + 4));
        flow.widen(10 - left, right + 10);
    }

    // Places paths side by side, centered on the line above them.
    static std::vector<int> spread(const std::vector<Flow>& paths) {
        std::vector<int> positions;
        int x = 0;
        for (const Flow& path : paths) {
            positions.push_back(x + path.left);
            x += path.left + path.right + kBranchSpace;
        }
        const int center = (positions.front() + positions.back()) / 2;
        for (int& position : positions) position -= center;
        return positions;
    }

    static void addSpot(Flow& flow, int x, int y, int width, int height, SourcePos pos,
                        SourcePos end) {
        Spot spot;
        spot.x = x;
        spot.y = y;
        spot.width = width;
        spot.height = height;
        spot.pos = pos;
        spot.end = end;
        flow.spots.push_back(spot);
    }

    static std::string shorten(const std::string& content) {
        return content.size() <= kMaxCondition ? content
                                               : content.substr(0, kMaxCondition) + "...";
    }

    // Transitions from this step alone, in source order.
    std::vector<int> transitionsFrom(int step) const {
        std::vector<int> found;
        for (std::size_t i = 0; i < chart_.transitions.size(); ++i) {
            const SfcTransition& transition = chart_.transitions[i];
            if (transition.from.size() == 1 && find(transition.from.front()) == step &&
                !isTransitionDrawn_[i]) {
                found.push_back(static_cast<int>(i));
            }
        }
        return found;
    }

    int find(const Reference& step) const {
        const auto found = stepIndex_.find(toUpper(step.name));
        return found == stepIndex_.end() ? -1 : found->second;
    }

    static std::size_t index(int value) { return static_cast<std::size_t>(value); }

    const SfcBody& chart_;
    const MeasureText& measure_;
    const Labels& labels_;
    Powers powers_;
    std::vector<LivePoint> interrupts_;  // RESET, CLEAR, and HOLD, if they are used.
    std::map<std::string, int> stepIndex_;  // Keyed by upper-case name.
    std::vector<bool> isDrawn_;             // By step.
    std::vector<bool> isTransitionDrawn_;
    int priority_ = 0;  // The number for the first transition of the next path, or 0.
};

}  // namespace

Drawn drawChart(const SfcBody& chart, const MeasureText& measure, const Labels& labels) {
    return ChartDrawer(chart, measure, labels).draw();
}

}  // namespace atropos::drawing
