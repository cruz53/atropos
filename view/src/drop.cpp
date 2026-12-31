#include "drop.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace atropos {

namespace {

using Place = Command::Place;

Drop refuse(const std::string& reason) {
    Drop drop;
    drop.reason = reason;
    return drop;
}

template <typename Area>
Drop at(const Area& area, Drop::Kind kind) {
    Drop drop;
    drop.kind = kind;
    drop.x = area.x;
    drop.y = area.y;
    drop.width = area.width;
    drop.height = area.height;
    return drop;
}

// 0 inside, and otherwise how far away the point is.
template <typename Area>
int distance(const Area& area, int x, int y) {
    const int dx = std::max({area.x - x, 0, x - (area.x + area.width)});
    const int dy = std::max({area.y - y, 0, y - (area.y + area.height)});
    return dx + dy;
}

template <typename Area>
const Area* closest(const std::vector<Area>& areas, int x, int y) {
    const Area* best = nullptr;
    int bestDistance = 0;
    for (const Area& area : areas) {
        const int length = distance(area, x, y);
        // Among those the point is inside of, the last is on top.
        if (best != nullptr && length > bestDistance) continue;
        best = &area;
        bestDistance = length;
    }
    return best;
}

const SfcTransition* findTransition(const SourceFile& file, SourcePos pos) {
    for (const Program& program : file.programs) {
        for (const Body& body : program.bodies) {
            const auto* chart = std::get_if<SfcBody>(&body);
            if (chart == nullptr) continue;
            for (const SfcTransition& transition : chart->transitions) {
                if (transition.pos.line == pos.line && transition.pos.column == pos.column) {
                    return &transition;
                }
            }
        }
    }
    return nullptr;
}

const SfcBody* findChart(const SourceFile& file, int line) {
    const SfcBody* found = nullptr;
    for (const Program& program : file.programs) {
        for (const Body& body : program.bodies) {
            const auto* chart = std::get_if<SfcBody>(&body);
            if (chart != nullptr && chart->pos.line <= line) found = chart;
        }
    }
    return found;
}

// "& `Input`" gives "`Input`".
std::string withoutOperator(const std::string& text) {
    return text.substr(0, 2) == "& " || text.substr(0, 2) == "| " ? text.substr(2) : text;
}

// A contact, comparison, or block goes in series, on the side it is dropped on.
Drop dropBeside(const Slot& slot, int x, const Command& command) {
    Drop drop = at(slot, Drop::Kind::InsideLine);
    drop.pos = slot.pos;
    drop.end = slot.end;
    if (command.symbol == "|") {
        // A branch around the element.
        drop.before = "(";
        drop.after = " | `Input`)";
        return drop;
    }
    const std::string text = withoutOperator(command.insert);
    if (x < slot.x + slot.width / 2) {
        drop.before = text + " & ";
        drop.width = std::min(8, slot.width);
    } else {
        drop.after = " & " + text;
        drop.x += std::max(0, slot.width - 8);
        drop.width = std::min(8, slot.width);
    }
    if (slot.isBranch) {
        drop.before = "(" + drop.before;
        drop.after += ")";
    }
    return drop;
}

Drop dropOnLadder(const Picture& picture, const Spot& rung, int x, int y,
                  const Command& command) {
    // A rung with an error has no elements.
    std::vector<Slot> slots;
    for (const Slot& slot : picture.slots) {
        if (slot.y >= rung.y && slot.y < rung.y + rung.height) slots.push_back(slot);
    }
    const Slot* slot = closest(slots, x, y);
    if (slot == nullptr) return refuse("Fix the error in this rung first.");
    if (command.place != Place::Output) return dropBeside(*slot, x, command);
    Drop drop = at(rung, Drop::Kind::InsideLine);
    drop.pos = rung.end;
    --drop.pos.column;  // Before the ';'.
    drop.end = drop.pos;
    drop.before = " " + command.insert;
    return drop;
}

Drop dropOnChart(const SourceFile& file, const Spot& spot, const Command& command) {
    const SfcTransition* transition = findTransition(file, spot.pos);
    if (command.place == Place::Statement) {
        if (transition != nullptr) return refuse("Drop it on a step.");
        Drop drop = at(spot, Drop::Kind::OwnLines);
        drop.caretLine = spot.end.line;  // END_STEP, so it goes at the end of the step.
        return drop;
    }
    if (transition == nullptr || transition->condition == nullptr) {
        return refuse("Drop it on a transition.");
    }
    Drop drop = at(spot, Drop::Kind::InsideLine);
    drop.pos = transition->condition->pos;
    drop.end = transition->condition->end;
    // Operators are read from left to right, so this applies to the whole condition.
    drop.after = (command.symbol == "|" ? " | " : " & ") + withoutOperator(command.insert);
    return drop;
}

}  // namespace

Drop placeChartHeading(const SourceFile& file, int line, const Command& command) {
    const SfcBody* chart = findChart(file, line);
    if (chart == nullptr) return refuse("It belongs in a Sequential Function Chart.");
    // They are written in this order.
    const std::pair<const char*, const Expression*> conditions[] = {
        {"RESET", chart->reset.get()}, {"CLEAR", chart->clear.get()}, {"HOLD", chart->hold.get()}};
    Drop drop;
    drop.kind = Drop::Kind::InsideLine;
    drop.pos = chart->pos;
    drop.pos.column += static_cast<int>(chart->name.size());
    for (const auto& [word, condition] : conditions) {
        if (command.symbol == word) {
            if (condition != nullptr) {
                return refuse("This chart already has " + command.name + ".");
            }
            drop.end = drop.pos;
            drop.before = " " + command.insert;
            return drop;
        }
        if (condition != nullptr) drop.pos = condition->end;
    }
    return refuse("It belongs in the first line of a chart.");
}

Drop dropOnPicture(const SourceFile& file, const Picture& picture, int x, int y,
                   const Command& command) {
    const Spot* spot = closest(picture.spots, x, y);
    if (spot == nullptr) return refuse("There is nothing here yet. Drop it in the text.");

    // Programs and variables have one right place, wherever they are dropped.
    if (command.set == CommandSet::Structure) {
        Drop drop = at(*spot, Drop::Kind::OwnLines);
        drop.caretLine = spot->end.line;
        if (command.place == Place::Declaration) drop.width = drop.height = 0;
        return drop;
    }
    if (commandSetAt(file, spot->pos.line) != command.set) {
        return refuse("Drop it on " + titleOf(command.set) + " logic.");
    }
    if (command.place == Place::Item) {
        Drop drop = at(*spot, Drop::Kind::OwnLines);
        drop.caretLine = spot->end.line;
        return drop;
    }
    if (command.place == Place::ChartHeading) {
        return placeChartHeading(file, spot->pos.line, command);
    }
    // Everything else goes in or beside what it is dropped on.
    if (distance(*spot, x, y) > 30) return refuse("Drop it closer to something in the drawing.");
    switch (command.set) {
        case CommandSet::Ladder: return dropOnLadder(picture, *spot, x, y, command);
        case CommandSet::SequentialFunctionChart: return dropOnChart(file, *spot, command);
        default: break;
    }
    if (command.place != Place::Statement) {
        return refuse("Type " + command.symbol + " in front of the input in the text.");
    }
    Drop drop = at(*spot, Drop::Kind::OwnLines);
    drop.caretLine = spot->end.line;
    return drop;
}

}  // namespace atropos
