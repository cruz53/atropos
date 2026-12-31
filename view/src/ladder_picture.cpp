#include "ladder_picture.h"

#include <algorithm>
#include <utility>

#include "catalog.h"

namespace atropos {

namespace {

constexpr int kMargin = 16;         // Around the whole picture.
constexpr int kLead = 14;           // Shortest wire on each side of an element.
constexpr int kLineHeight = 18;     // One line of text.
constexpr int kJunction = 12;       // From a branch's vertical wire to its contents.
constexpr int kBranchGap = 6;       // Between one branch and the next.
constexpr int kBoxPadding = 8;
constexpr int kRungPadding = 10;    // Below a rung.

// A drawn piece of a rung. Its shapes are placed relative to the point where its
// wire enters on the left. The wire leaves at (width, 0).
struct Piece {
    int width = 0;
    int above = 0;  // Space needed above the wire.
    int below = 0;  // Space needed below the wire.
    std::vector<Shape> shapes;
};

Shape line(Shape::Kind kind, int x, int y, int x2, int y2) {
    Shape shape;
    shape.kind = kind;
    shape.x = x;
    shape.y = y;
    shape.x2 = x2;
    shape.y2 = y2;
    return shape;
}

Shape wire(int x, int y, int x2, int y2) { return line(Shape::Kind::Wire, x, y, x2, y2); }

Shape text(int x, int y, std::string content, Shape::Align align, Shape::Role role) {
    Shape shape;
    shape.kind = Shape::Kind::Text;
    shape.x = x;
    shape.y = y;
    shape.text = std::move(content);
    shape.align = align;
    shape.role = role;
    return shape;
}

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

class Drawer {
public:
    explicit Drawer(const MeasureText& measure) : measure_(measure) {}

    Piece draw(const Expression& expression) const {
        if (const auto* chain = std::get_if<Chain>(&expression.node)) return drawChain(*chain);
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
                append(soFar.shapes, std::move(next.shapes), soFar.width, 0);
                soFar.width += next.width;
                soFar.above = std::max(soFar.above, next.above);
                soFar.below = std::max(soFar.below, next.below);
                ++i;
                continue;
            }
            // Branches that follow one another share the same vertical wires.
            std::vector<Piece> branches;
            branches.push_back(std::move(soFar));
            while (i < chain.links.size() && chain.links[i].kind == Link::Kind::Parallel) {
                branches.push_back(draw(*chain.links[i].term));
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
            append(result.shapes, std::move(branch.shapes), kJunction, y);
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

RungPicture placeRung(const Rung& rung, RungPieces pieces, int top, int left, int right) {
    RungPicture picture;
    picture.name = rung.name;
    picture.pos = rung.pos;
    picture.end = rung.end;
    picture.top = top;
    std::vector<Shape>& shapes = picture.shapes;
    shapes.push_back(text(left + kBoxPadding, top + kLineHeight / 2 + 2, rung.name,
                          Shape::Align::Left, Shape::Role::RungName));
    const int contentTop = top + kLineHeight + 6;

    if (!rung.condition) {
        picture.damaged = true;
        shapes.push_back(text(left + kBoxPadding, contentTop + kLineHeight / 2,
                              "This rung has an error, so it cannot be drawn.",
                              Shape::Align::Left, Shape::Role::Error));
        picture.height = contentTop + kLineHeight + kRungPadding - top;
    } else {
        const int axis =
            contentTop + std::max(pieces.condition.above, pieces.targets.front().above);
        int bottom = axis + pieces.condition.below;
        append(shapes, std::move(pieces.condition.shapes), left, axis);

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
        picture.height = bottom + kRungPadding - top;
    }

    shapes.push_back(line(Shape::Kind::Rail, left, top, left, top + picture.height));
    shapes.push_back(line(Shape::Kind::Rail, right, top, right, top + picture.height));
    return picture;
}

}  // namespace

LadderPicture drawLadder(const SourceFile& file, const MeasureText& measure, int minimumWidth) {
    const Drawer drawer(measure);
    LadderPicture picture;
    picture.width = std::max(minimumWidth, 200);
    int y = kMargin;

    auto heading = [&](const std::string& content) {
        picture.headings.push_back(text(kMargin, y + kLineHeight / 2, content, Shape::Align::Left,
                                        Shape::Role::Heading));
        y += kLineHeight + 8;
    };

    // First pass: draw the pieces, to learn how wide the picture has to be.
    std::vector<std::vector<RungPieces>> bodies;
    for (const Program& program : file.programs) {
        for (const LadderBody& body : program.bodies) {
            bodies.emplace_back();
            for (const Rung& rung : body.rungs) {
                RungPieces pieces;
                if (rung.condition) {
                    pieces.condition = drawer.draw(*rung.condition);
                    for (const Target& target : rung.targets) {
                        pieces.targets.push_back(drawer.draw(target));
                    }
                    picture.width = std::max(picture.width, pieces.width() + 2 * kMargin);
                }
                bodies.back().push_back(std::move(pieces));
            }
        }
    }

    // Second pass: put everything in its place.
    std::size_t bodyIndex = 0;
    for (const Program& program : file.programs) {
        heading("PROGRAM " + program.name);
        for (const LadderBody& body : program.bodies) {
            heading("LADDER " + body.name);
            std::vector<RungPieces>& pieces = bodies[bodyIndex++];
            for (std::size_t i = 0; i < body.rungs.size(); ++i) {
                picture.rungs.push_back(placeRung(body.rungs[i], std::move(pieces[i]), y, kMargin,
                                                  picture.width - kMargin));
                y += picture.rungs.back().height;
            }
            y += kMargin;
        }
    }
    picture.height = y + kMargin;
    return picture;
}

}  // namespace atropos
