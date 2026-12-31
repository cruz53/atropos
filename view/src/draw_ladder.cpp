// Ladder drawings: contacts, coils, branches, and blocks between two power rails.
#include "drawing.h"

#include <algorithm>
#include <utility>

#include "catalog.h"

namespace atropos::drawing {

namespace {

constexpr int kJunction = 12;       // From a branch's vertical wire to its contents.
constexpr int kBranchGap = 6;       // Between one branch and the next.

// A drawn piece of a rung. Its shapes are placed relative to the point where its
// wire enters on the left. The wire leaves at (width, 0).
struct Piece {
    int width = 0;
    int above = 0;  // Space needed above the wire.
    int below = 0;  // Space needed below the wire.
    std::vector<Shape> shapes;
    std::vector<Slot> slots;
};

// Adds a piece to a list of shapes and slots, moved by (dx, dy).
void place(std::vector<Shape>& shapes, std::vector<Slot>& slots, Piece&& piece, int dx, int dy) {
    append(shapes, std::move(piece.shapes), dx, dy);
    for (Slot slot : piece.slots) {
        slot.x += dx;
        slot.y += dy;
        slots.push_back(slot);
    }
}

class Drawer {
public:
    explicit Drawer(const MeasureText& measure) : measure_(measure) {}

    Piece draw(const Expression& expression) const {
        if (const auto* chain = std::get_if<Chain>(&expression.node)) return drawChain(*chain);
        Piece piece = drawElement(expression);
        Slot slot;
        slot.y = -piece.above;
        slot.width = piece.width;
        slot.height = piece.above + piece.below;
        slot.pos = expression.pos;
        slot.end = expression.end;
        piece.slots.push_back(slot);
        return piece;
    }

    Piece drawElement(const Expression& expression) const {
        if (const auto* contact = std::get_if<Contact>(&expression.node)) {
            return drawSymbol(contact->normallyClosed ? Shape::Kind::ClosedContact
                                                      : Shape::Kind::OpenContact,
                              kContactHalfWidth, contact->variable.name, "");
        }
        if (const auto* call = std::get_if<FunctionBlockCall>(&expression.node)) {
            return drawCall(*call, true);
        }
        const auto& comparison = std::get<Comparison>(expression.node);
        return drawBox("", comparison.name, "", "",
                       {toText(comparison.left), toText(comparison.right)}, true);
    }

    Piece draw(const Target& target) const {
        if (const auto* coil = std::get_if<Coil>(&target)) {
            const char* letter = coil->kind == Coil::Kind::Set     ? "S"
                                 : coil->kind == Coil::Kind::Reset ? "R"
                                                                   : "";
            return drawSymbol(Shape::Kind::Coil, kCoilHalfWidth, coil->variable.name, letter);
        }
        if (const auto* call = std::get_if<FunctionBlockCall>(&target)) {
            return drawCall(*call, false);
        }
        const auto& move = std::get<MoveAction>(target);
        return drawBox("", "MOVE", "", "",
                       {"From: " + toText(move.source), "To: " + move.destination.name}, false);
    }

private:
    // Power-flow binding: a series term goes to the right of everything so far, and
    // a parallel term becomes a branch below everything so far.
    Piece drawChain(const Chain& chain) const {
        Piece soFar = draw(*chain.first);
        for (std::size_t i = 0; i < chain.links.size();) {
            if (chain.links[i].kind == Link::Kind::Series) {
                Piece next = draw(*chain.links[i].term);
                const int nextWidth = next.width;
                const int nextAbove = next.above;
                const int nextBelow = next.below;
                place(soFar.shapes, soFar.slots, std::move(next), soFar.width, 0);
                soFar.width += nextWidth;
                soFar.above = std::max(soFar.above, nextAbove);
                soFar.below = std::max(soFar.below, nextBelow);
                ++i;
                continue;
            }
            // Branches that follow one another share the same vertical wires.
            std::vector<Piece> branches;
            branches.push_back(std::move(soFar));
            while (i < chain.links.size() && chain.links[i].kind == Link::Kind::Parallel) {
                const Expression& term = *chain.links[i].term;
                branches.push_back(draw(term));
                if (!std::holds_alternative<Chain>(term.node)) {
                    branches.back().slots.front().isBranch = true;
                }
                ++i;
            }
            soFar = stackBranches(std::move(branches));
        }
        return soFar;
    }

    static Piece stackBranches(std::vector<Piece> branches) {
        Piece result;
        for (const Piece& branch : branches) result.width = std::max(result.width, branch.width);
        result.width += 2 * kJunction;
        result.above = branches.front().above;

        int y = 0;
        for (std::size_t i = 0; i < branches.size(); ++i) {
            Piece& branch = branches[i];
            if (i > 0) y += branches[i - 1].below + kBranchGap + branch.above;
            result.shapes.push_back(wire(0, y, kJunction, y));
            result.shapes.push_back(wire(kJunction + branch.width, y, result.width, y));
            place(result.shapes, result.slots, std::move(branch), kJunction, y);
        }
        result.below = y + branches.back().below;
        result.shapes.push_back(wire(0, 0, 0, y));
        result.shapes.push_back(wire(result.width, 0, result.width, y));
        return result;
    }

    // A contact or coil with its name above it.
    Piece drawSymbol(Shape::Kind kind, int halfWidth, const std::string& name,
                     const std::string& letter) const {
        Piece piece;
        piece.width = std::max(measure_(name) + kLead, 2 * (halfWidth + kLead));
        piece.above = kSymbolHalfHeight + kLineHeight;
        piece.below = kSymbolHalfHeight + 2;
        const int center = piece.width / 2;
        piece.shapes.push_back(wire(0, 0, center - halfWidth, 0));
        piece.shapes.push_back(wire(center + halfWidth, 0, piece.width, 0));
        Shape symbol = line(kind, center, 0, center, 0);
        symbol.text = letter;
        piece.shapes.push_back(symbol);
        piece.shapes.push_back(text(center, -kSymbolHalfHeight - kLineHeight / 2, name,
                                    Shape::Align::Center, Shape::Role::Name));
        return piece;
    }

    Piece drawCall(const FunctionBlockCall& call, bool continues) const {
        const StandardFunctionBlock* block = findStandardFunctionBlock(call.type);
        const std::string input = block ? std::string(block->powerInput.name) : "";
        const std::string output = block ? std::string(block->powerOutput().name) : "";
        std::vector<std::string> rows;
        for (const Parameter& parameter : call.parameters) {
            rows.push_back(parameter.name + ": " + toText(parameter.value));
        }
        return drawBox(call.instance, call.type, input, output, rows, continues);
    }

    // A box with an optional name above it. If it has pins, they sit level with the
    // wire and the title goes above them; otherwise the title is level with the wire.
    Piece drawBox(const std::string& name, const std::string& title, const std::string& input,
                  const std::string& output, const std::vector<std::string>& rows,
                  bool continues) const {
        const bool hasPins = !input.empty();
        int inner = std::max(measure_(title), measure_(input) + 3 * kBoxPadding + measure_(output));
        for (const std::string& row : rows) inner = std::max(inner, measure_(row));
        inner = std::max(inner, measure_(name));

        const int left = kLead;
        const int right = left + inner + 2 * kBoxPadding;
        const int center = (left + right) / 2;
        const int top = -kLineHeight / 2 - 3 - (hasPins ? kLineHeight : 0);
        const int bottom = kLineHeight / 2 + 3 + static_cast<int>(rows.size()) * kLineHeight;

        Piece piece;
        piece.width = right + kLead;
        piece.above = -top + (name.empty() ? 2 : kLineHeight);
        piece.below = bottom + 2;
        piece.shapes.push_back(line(Shape::Kind::Box, left, top, right, bottom));
        piece.shapes.push_back(wire(0, 0, left, 0));
        if (continues) piece.shapes.push_back(wire(right, 0, piece.width, 0));
        if (!name.empty()) {
            piece.shapes.push_back(text(center, top - kLineHeight / 2, name, Shape::Align::Center,
                                        Shape::Role::Name));
        }
        piece.shapes.push_back(text(center, hasPins ? -kLineHeight : 0, title,
                                    Shape::Align::Center, Shape::Role::Title));
        if (hasPins) {
            piece.shapes.push_back(text(left + kBoxPadding, 0, input, Shape::Align::Left,
                                        Shape::Role::Detail));
            piece.shapes.push_back(text(right - kBoxPadding, 0, output, Shape::Align::Right,
                                        Shape::Role::Detail));
        }
        int y = kLineHeight;
        for (const std::string& row : rows) {
            piece.shapes.push_back(
                text(left + kBoxPadding, y, row, Shape::Align::Left, Shape::Role::Detail));
            y += kLineHeight;
        }
        return piece;
    }

    const MeasureText& measure_;
};

// The two halves of a rung, before the right rail is placed.
struct RungPieces {
    Piece condition;
    std::vector<Piece> targets;

    int targetWidth() const {
        int width = 0;
        for (const Piece& target : targets) width = std::max(width, target.width);
        return width;
    }
    int width() const { return condition.width + kJunction + targetWidth(); }
};

}  // namespace

Drawn drawRung(const Rung& rung, const MeasureText& measure, int pictureWidth) {
    const int left = kMargin;
    const int right = pictureWidth - kMargin;
    const int contentTop = kLineHeight + 6;

    Drawn drawn;
    PictureItem& item = drawn.item;
    std::vector<Shape>& shapes = item.shapes;
    item.name = rung.name;
    shapes.push_back(text(left + kBoxPadding, kLineHeight / 2 + 2, rung.name, Shape::Align::Left,
                          Shape::Role::RungName));

    if (!rung.condition) {
        item.damaged = true;
        shapes.push_back(text(left + kBoxPadding, contentTop + kLineHeight / 2,
                              "This rung has an error, so it cannot be drawn.",
                              Shape::Align::Left, Shape::Role::Error));
        item.height = contentTop + kLineHeight + kItemPadding;
    } else {
        const Drawer drawer(measure);
        RungPieces pieces;
        pieces.condition = drawer.draw(*rung.condition);
        for (const Target& target : rung.targets) pieces.targets.push_back(drawer.draw(target));
        drawn.width = pieces.width() + 2 * kMargin;

        const int axis =
            contentTop + std::max(pieces.condition.above, pieces.targets.front().above);
        int bottom = axis + pieces.condition.below;
        place(shapes, drawn.slots, std::move(pieces.condition), left, axis);

        // Targets end at the right rail. If there are several, they hang from one
        // vertical wire.
        const int split = right - pieces.targetWidth() - kJunction;
        shapes.push_back(wire(left + pieces.condition.width, axis, split, axis));
        int y = axis;
        for (std::size_t i = 0; i < pieces.targets.size(); ++i) {
            Piece& target = pieces.targets[i];
            if (i > 0) y += pieces.targets[i - 1].below + kBranchGap + target.above;
            shapes.push_back(wire(split, y, right - target.width, y));
            append(shapes, std::move(target.shapes), right - target.width, y);
            bottom = std::max(bottom, y + target.below);
        }
        if (y > axis) shapes.push_back(wire(split, axis, split, y));
        item.height = bottom + kItemPadding;
    }

    shapes.push_back(line(Shape::Kind::Rail, left, 0, left, item.height));
    shapes.push_back(line(Shape::Kind::Rail, right, 0, right, item.height));

    Spot spot;
    spot.width = pictureWidth;
    spot.height = item.height;
    spot.pos = rung.pos;
    spot.end = rung.end;
    drawn.spots.push_back(spot);
    return drawn;
}

}  // namespace atropos::drawing
