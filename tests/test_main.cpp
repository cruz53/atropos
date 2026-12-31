// Front-end tests.
//
// File tests: every .atp file under tests/ is analyzed, and its diagnostics are
// compared with the "//! ID" markers in the file. To add a case, add a line.
//
// Structure tests: a rung is parsed and compared with a written-out tree, where
// (& a b) is series and (| a b) is parallel.
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "ast_json.h"
#include "commands.h"
#include "drop.h"
#include "frontend.h"
#include "hardware.h"
#include "picture.h"
#include "project.h"
#include "settings.h"
#include "simulation.h"
#include "testing.h"

namespace {

using namespace atropos;

// ---------------------------------------------------------------------------
// File tests

using Marks = std::vector<std::pair<int, std::string>>;  // Line, diagnostic ID

std::string toText(Marks marks) {
    std::sort(marks.begin(), marks.end());
    std::string text;
    for (const auto& [line, id] : marks) text += std::to_string(line) + ":" + id + " ";
    return text;
}

Marks expectedMarks(const std::string& source) {
    Marks marks;
    std::istringstream lines(source);
    std::string line;
    for (int number = 1; std::getline(lines, line); ++number) {
        // A line may carry several IDs: //! ATP0404 ATP0411
        std::size_t at = line.find("//!");
        while (at != std::string::npos && (at = line.find("ATP", at)) != std::string::npos) {
            marks.emplace_back(number, line.substr(at, 7));
            at += 7;
        }
    }
    return marks;
}

Marks actualMarks(const std::string& source) {
    Diagnostics diagnostics;
    analyze(source, diagnostics);
    Marks marks;
    for (const Diagnostic& d : diagnostics.sorted()) marks.emplace_back(d.pos.line, d.id);
    return marks;
}

void testFiles(const std::filesystem::path& root) {
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        if (entry.path().extension() == ".atp") files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());
    expectEqual("test files were found", files.empty() ? "no" : "yes", "yes");
    for (const auto& path : files) {
        std::ifstream input(path, std::ios::binary);
        const std::string source{std::istreambuf_iterator<char>(input),
                                 std::istreambuf_iterator<char>()};
        expectEqual(path.filename().string(), toText(actualMarks(source)),
                    toText(expectedMarks(source)));
    }
}

// ---------------------------------------------------------------------------
// Structure tests

std::string inRung(const std::string& text) {
    return "PROGRAM P VAR A, B, C, D, X, Auto, S1, S2, Man, Ovr, Fault : BOOL; T1 : TON; END_VAR "
           "LADDER L RUNG R1 " + text + " END_LADDER END_PROGRAM";
}

const Rung& firstRung(const SourceFile& file) {
    return std::get<LadderBody>(file.programs.at(0).bodies.at(0)).rungs.at(0);
}

std::string tree(const Expression& expression) {
    if (const auto* chain = std::get_if<Chain>(&expression.node)) {
        std::string soFar = tree(*chain->first);
        for (const Link& link : chain->links) {
            soFar = (link.kind == Link::Kind::Series ? "(& " : "(| ") + soFar + " " +
                    tree(*link.term) + ")";
        }
        return soFar;
    }
    if (const auto* contact = std::get_if<Contact>(&expression.node)) {
        return (contact->normallyClosed ? "!" : "") + contact->variable.name;
    }
    if (const auto* call = std::get_if<FunctionBlockCall>(&expression.node)) {
        return call->instance + ":" + call->type;
    }
    return std::get<Comparison>(expression.node).name;
}

void testTree(const std::string& condition, const std::string& expected) {
    Diagnostics diagnostics;
    const SourceFile file = analyze(inRung(condition + " -> X;"), diagnostics);
    if (diagnostics.hasErrors()) {
        expectEqual(condition, format("source", diagnostics.sorted().front()), expected);
        return;
    }
    expectEqual(condition, tree(*firstRung(file).condition),
                expected);
}

void testTrees() {
    // Strict left-to-right binding, with no precedence.
    testTree("A | B & C", "(& (| A B) C)");
    testTree("A | (B & C)", "(| A (& B C))");
    testTree("A & B | C & D", "(& (| (& A B) C) D)");
    // R3: the fault contact guards the whole parallel structure.
    testTree("Auto & (S1 | S2) | (Man & Ovr) & !Fault",
             "(& (| (& Auto (| S1 S2)) (& Man Ovr)) !Fault)");
    // Extra parentheses change nothing.
    testTree("((A)) & (B)", "(& A B)");
    // Keywords and standard names ignore case.
    testTree("gt(t1.et, t#1ms) & t1:ton(pt := t#1S)", "(& GT t1:TON)");
    testTree("A & T1:TON(PT := T#1s) & !T1.Q", "(& (& A T1:TON) !T1.Q)");
}

// ---------------------------------------------------------------------------
// Lexical tests

void testTime(const std::string& literal, const std::string& expected) {
    Diagnostics diagnostics;
    const SourceFile file = analyze(inRung("A -> T1:TON(PT := " + literal + ");"), diagnostics);
    if (diagnostics.hasErrors()) {
        expectEqual(literal, diagnostics.sorted().front().id, expected);
        return;
    }
    const auto& call = std::get<FunctionBlockCall>(
        firstRung(file).targets.at(0));
    expectEqual(literal,
                std::to_string(std::get<TimeLiteral>(call.parameters.at(0).value).nanoseconds),
                expected);
}

void testLexical() {
    testTime("T#3s", "3000000000");
    testTime("t#500ms", "500000000");
    testTime("T#1m30s", "90000000000");
    testTime("T#1d2h3m4s5ms6us7ns", "93784005006007");
    testTime("T#1.5s", "1500000000");
    testTime("T#0.000000001s", "1");
    testTime("T#106751d", "9223286400000000000");
    testTime("T#106752d", "ATP0103");          // Does not fit in 64 bits.
    testTime("T#99999999999999999999s", "ATP0103");
    testTime("T#0.5ns", "ATP0103");            // Finer than one nanosecond.
    testTime("T#1.5m30s", "ATP0103");          // Only the last unit may have a fraction.
    testTime("T#30s1m", "ATP0103");
    testTime("T#1s1s", "ATP0103");
    testTime("T#5", "ATP0103");
    testTime("T#", "ATP0103");

    const std::string lf = "PROGRAM P\nVAR\n  A, X : BOOL;\nEND_VAR\nLADDER L\nRUNG R1\n  A -> X;\nEND_LADDER\nEND_PROGRAM\n";
    std::string crlf;
    for (char c : lf) crlf += c == '\n' ? std::string("\r\n") : std::string(1, c);
    Diagnostics diagnostics;
    const std::string expected = toJson(analyze(lf, diagnostics));
    expectEqual("CRLF gives the same tree", toJson(analyze(crlf, diagnostics)), expected);
    expectEqual("byte order mark is ignored", toJson(analyze("\xEF\xBB\xBF" + lf, diagnostics)),
                expected);
    expectEqual("no diagnostics", std::to_string(diagnostics.sorted().size()), "0");

    // Columns count characters: the two-byte letter before '@' counts once.
    Diagnostics columns;
    analyze("(* \xC3\xA9 *) @", columns);
    expectEqual("column after a two-byte character",
                format("f", columns.sorted().at(0)).substr(0, 6), "f:1:9:");
}

// ---------------------------------------------------------------------------
// Messages where the hint is the point

void testMessage(const std::string& text, const std::string& expected) {
    Diagnostics diagnostics;
    analyze(inRung(text), diagnostics);
    expectEqual(text, diagnostics.sorted().empty() ? "" : diagnostics.sorted().front().message,
                expected);
}

void testMessages() {
    testMessage("Atuo -> X;", "'Atuo' is not declared; did you mean 'Auto'?");
    testMessage("Falt -> X;", "'Falt' is not declared; did you mean 'Fault'?");
    testMessage("Conveyor -> X;", "'Conveyor' is not declared");
    testMessage("T1 -> X;", "a contact needs a BOOL, but 'T1' is a TON; did you mean 'T1.Q'?");
}

// ---------------------------------------------------------------------------
// Input that ends early or is far too large must be reported, not crash. Windows
// gives a program 1 MB of stack, so rungs at the size limits are tested as well.

void testId(const std::string& what, const std::string& source, const std::string& id) {
    std::string found = "none";
    for (const auto& [line, actual] : actualMarks(source)) {
        if (found == "none" || actual == id) found = actual;
    }
    expectEqual(what, found, id);
}

void testDamagedInput() {
    testId("unclosed comment", "PROGRAM P (* never closed", "ATP0102");
    testId("missing END_PROGRAM", "PROGRAM P", "ATP0203");
    testId("missing END_LADDER", "PROGRAM P LADDER L END_PROGRAM", "ATP0203");
    testId("missing END_VAR", "PROGRAM P VAR A : BOOL; LADDER L END_LADDER END_PROGRAM", "ATP0203");
    testId("missing END_ST", "PROGRAM P ST S x := 1;", "ATP0203");
    testId("deep nesting", inRung(std::string(100000, '(')), "ATP0209");
    std::string longRung = "A";
    for (int i = 0; i < 100000; ++i) longRung += " & A";
    testId("very long rung", inRung(longRung + " -> X;"), "ATP0209");
    testId("empty file", "", "none");

    std::string atLimit = "A";  // 999 contacts and a coil: the most allowed.
    for (int i = 1; i < 999; ++i) atLimit += i % 2 ? " & B" : " | C";
    testId("longest legal rung", inRung(atLimit + " -> X;"), "none");
    std::string nested = "A";
    for (int i = 0; i < 100; ++i) nested = "B & (" + nested + ")";
    testId("deepest legal rung", inRung(nested + " -> X;"), "none");
    Diagnostics diagnostics;
    const std::string json = toJson(analyze(inRung(nested + " -> X;"), diagnostics));
    expectEqual("deepest legal rung as JSON", json.empty() ? "empty" : "written", "written");
}

// ---------------------------------------------------------------------------
// Picture tests
//
// A ladder drawing is a circuit. These tests follow the drawn wires from the left
// rail to the coil and check that power arrives exactly when the logic says so.

using Inputs = std::map<std::string, bool>;

bool evaluate(const Expression& expression, const Inputs& inputs) {
    if (const auto* contact = std::get_if<Contact>(&expression.node)) {
        return inputs.at(contact->variable.name) != contact->normallyClosed;
    }
    const auto& chain = std::get<Chain>(expression.node);
    bool power = evaluate(*chain.first, inputs);
    for (const Link& link : chain.links) {
        const bool term = evaluate(*link.term, inputs);
        power = link.kind == Link::Kind::Series ? power && term : power || term;
    }
    return power;
}

bool touches(const Shape& a, const Shape& b) {
    // All lines are horizontal or vertical, so overlap in both directions is contact.
    return std::min(a.x, a.x2) <= std::max(b.x, b.x2) && std::min(b.x, b.x2) <= std::max(a.x, a.x2) &&
           std::min(a.y, a.y2) <= std::max(b.y, b.y2) && std::min(b.y, b.y2) <= std::max(a.y, a.y2);
}

// Does the drawing carry power from the left rail to the coil?
// 'reached' gets every wire that it reaches on the way.
bool conducts(const PictureItem& rung, const Inputs& inputs, bool& isSound,
              std::vector<Shape>& reached) {
    std::vector<Shape> lines;
    Shape coil;
    int leftRail = 1 << 30;
    for (const Shape& shape : rung.shapes) {
        if (shape.kind == Shape::Kind::Rail) leftRail = std::min(leftRail, shape.x);
        if (shape.kind == Shape::Kind::Coil) coil = shape;
        if (shape.kind == Shape::Kind::Wire) {
            isSound = isSound && (shape.x == shape.x2 || shape.y == shape.y2);
            lines.push_back(shape);
        }
        if (shape.kind == Shape::Kind::OpenContact || shape.kind == Shape::Kind::ClosedContact) {
            // The contact's name is the text centered above it.
            std::string name;
            for (const Shape& label : rung.shapes) {
                if (label.kind == Shape::Kind::Text && label.role == Shape::Role::Name &&
                    label.x == shape.x && label.y < shape.y && label.y > shape.y - 30) {
                    name = label.text;
                }
            }
            isSound = isSound && inputs.count(name) == 1;
            if (!isSound) return false;
            if (inputs.at(name) != (shape.kind == Shape::Kind::ClosedContact)) {
                Shape bridge = shape;  // A closed contact joins the wires beside it.
                bridge.x -= kContactHalfWidth;
                bridge.x2 += kContactHalfWidth;
                lines.push_back(bridge);
            }
        }
    }
    std::vector<bool> live(lines.size());
    for (bool changed = true; changed;) {
        changed = false;
        for (std::size_t i = 0; i < lines.size(); ++i) {
            if (live[i]) continue;
            bool powered = std::min(lines[i].x, lines[i].x2) == leftRail;
            for (std::size_t j = 0; j < lines.size() && !powered; ++j) {
                powered = live[j] && touches(lines[i], lines[j]);
            }
            if (powered) live[i] = changed = true;
        }
    }
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (live[i]) reached.push_back(lines[i]);
    }
    Shape terminal = coil;
    terminal.x = terminal.x2 = coil.x - kCoilHalfWidth;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (live[i] && touches(lines[i], terminal)) return true;
    }
    return false;
}

int measure(const std::string& content) { return static_cast<int>(content.size()) * 7; }

LiveValues valuesOf(const Simulation& simulation) {
    return {[&simulation](const std::string& program, const LivePoint& point) {
                return simulation.isOn(program, point.variable, point.pos, point.pin);
            },
            [&simulation](const std::string& program, const LivePoint& point) {
                return simulation.textAt(program, point.variable, point.pos, point.pin);
            }};
}

// What a chart shows while RESET holds it: the reason is lit, and the way on is not, even
// though its condition is TRUE.
void testLiveChart() {
    Diagnostics diagnostics;
    const SourceFile file = analyze(
        "PROGRAM P\nVAR Go, Healthy : BOOL; END_VAR\n"
        "SFC Chart RESET WHEN !Healthy\n  STEP A INITIAL END_STEP\n  STEP B END_STEP\n"
        "  TRANSITION First FROM A TO B WHEN Go;\n  TRANSITION Back FROM B TO A WHEN !Go;\n"
        "END_SFC\nEND_PROGRAM\n",
        diagnostics);
    Simulation simulation({&file}, nullptr, {});
    const Picture picture = drawPicture(file, measure, 600, {}, true);
    const LiveValues values = valuesOf(simulation);
    // For RESET and then each transition: on, waiting, or off.
    const auto state = [&] {
        std::string text;
        for (const PictureItem& item : picture.items) {
            for (const Shape& shape : item.shapes) {
                if (!shape.isAlert && shape.kind != Shape::Kind::Bar) continue;
                text += isOn(item, shape.power, values)     ? "on "
                        : isOn(item, shape.waiting, values) ? "waiting "
                                                            : "off ";
            }
        }
        return text;
    };
    simulation.setText(simulation.find("P", "Go"), "TRUE");
    simulation.scan();
    expectEqual("a chart held by RESET", state(), "on waiting off ");
    simulation.setText(simulation.find("P", "Healthy"), "TRUE");
    simulation.setText(simulation.find("P", "Go"), "FALSE");
    simulation.scan();
    expectEqual("a chart that waits", state(), "off off waiting ");
    simulation.setText(simulation.find("P", "Go"), "TRUE");
    expectEqual("before it moves", state(), "off off waiting ");
    simulation.scan();
    expectEqual("after it moved", state(), "off waiting off ");
}

// The same rung in the simulator. Its live drawing has to agree with the wires as they are
// drawn: whatever is lit is connected to the left rail through closed contacts.
std::string runCircuit(const SourceFile& file, const PictureItem& picture, const Inputs& inputs,
                       bool expected, const std::vector<Shape>& reached) {
    Simulation simulation({&file}, nullptr, {});
    for (const auto& [name, value] : inputs) {
        ir::Cell cell;
        cell.whole = value ? 1 : 0;
        simulation.set(simulation.find("P", name), cell);
    }
    simulation.scan();
    if ((simulation.text(simulation.find("P", "X")) == "TRUE") != expected) return "runs wrong";
    const LiveValues values = valuesOf(simulation);
    bool isCoilLit = false;
    int coilX = 0;
    for (const Shape& shape : picture.shapes) {
        const bool isLit = isOn(picture, shape.power, values);
        if (shape.kind == Shape::Kind::Coil) {
            isCoilLit = isLit;
            coilX = shape.x;
        }
    }
    for (const Shape& shape : picture.shapes) {
        if (shape.kind != Shape::Kind::Wire || !isOn(picture, shape.power, values)) continue;
        if (shape.x > coilX) continue;  // The search above stops at the coil.
        const bool isReached =
            std::any_of(reached.begin(), reached.end(), [&shape](const Shape& other) {
                return other.kind == Shape::Kind::Wire && other.x == shape.x &&
                       other.y == shape.y && other.x2 == shape.x2 && other.y2 == shape.y2;
            });
        if (!isReached) return "lights a wire without power";
    }
    return isCoilLit == expected ? "" : "lights the coil wrong";
}

void testCircuit(const std::string& condition) {
    Diagnostics diagnostics;
    const SourceFile file = analyze(inRung(condition + " -> X;"), diagnostics);
    const Rung& rung = firstRung(file);
    const PictureItem picture = drawPicture(file, measure, 0).items.at(0);
    std::string result = "matches the logic";
    for (int bits = 0; bits < 16; ++bits) {
        const Inputs inputs = {
            {"A", bits & 1}, {"B", bits & 2}, {"C", bits & 4}, {"D", bits & 8}};
        bool isSound = true;
        std::vector<Shape> reached;
        const bool drawn = conducts(picture, inputs, isSound, reached);
        const bool expected = evaluate(*rung.condition, inputs);
        if (!isSound) result = "has a bad wire or label";
        if (drawn != expected) result = "differs for inputs " + std::to_string(bits);
        const std::string problem = runCircuit(file, picture, inputs, expected, reached);
        if (!problem.empty()) result = problem;
    }
    expectEqual("circuit: " + condition, result, "matches the logic");
}

std::string randomCondition(std::mt19937& random, int depth) {
    std::string condition;
    const unsigned terms = 1 + random() % 4;
    for (unsigned i = 0; i < terms; ++i) {
        if (i > 0) condition += random() % 2 ? " & " : " | ";
        if (depth > 0 && random() % 3 == 0) {
            condition += "(" + randomCondition(random, depth - 1) + ")";
        } else {
            condition += random() % 3 == 0 ? "!" : "";
            condition += static_cast<char>('A' + random() % 4);
        }
    }
    return condition;
}

void testPictures() {
    testCircuit("A");
    testCircuit("(A | B) & !C");
    testCircuit("A | (B & C)");
    testCircuit("A | B & C");
    testCircuit("A & (B | C) | (D & A) & !B");
    std::mt19937 random(1);  // Fixed seed: the same rungs on every run.
    for (int i = 0; i < 300; ++i) testCircuit(randomCondition(random, 3));

    // A rung with a syntax error keeps its place in the picture.
    Diagnostics diagnostics;
    const SourceFile file = analyze(
        "PROGRAM P LADDER L RUNG R1 A & -> X; RUNG R2 A -> X; END_LADDER END_PROGRAM", diagnostics);
    const Picture picture = drawPicture(file, measure, 0);
    expectEqual("damaged rung is kept", std::to_string(picture.items.size()), "2");
    expectEqual("damaged rung is marked", picture.items.at(0).damaged ? "yes" : "no", "yes");
    expectEqual("next rung is drawn", picture.items.at(1).damaged ? "no" : "yes", "yes");
}

// ---------------------------------------------------------------------------
// FBD picture tests
//
// Random networks are drawn, and the lines are then read the way a person would: lines
// that touch are connected, and lines that cross without a dot are not. Every input
// must turn out to be connected to the output that the source says, and to no other.

struct NetworkBox {
    std::string name;
    std::vector<int> sources;  // Box number for each input, or -1 for a variable.
};

std::vector<NetworkBox> randomNetwork(std::mt19937& random) {
    std::vector<NetworkBox> boxes(2 + random() % 9);
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        boxes[i].name = "W" + std::to_string(i);
        const unsigned inputs = 2 + random() % 3;
        for (unsigned k = 0; k < inputs; ++k) {
            const bool isWire = i > 0 && random() % 3 != 0;
            boxes[i].sources.push_back(isWire ? static_cast<int>(random() % i) : -1);
        }
    }
    return boxes;
}

std::string networkSource(const std::vector<NetworkBox>& boxes) {
    std::string source =
        "PROGRAM P VAR A : BOOL; END_VAR FBD F NETWORK N ";
    for (const NetworkBox& box : boxes) {
        source += "WIRE " + box.name + " := AND(";
        for (std::size_t i = 0; i < box.sources.size(); ++i) {
            source += i > 0 ? ", " : "";
            source += box.sources[i] < 0 ? "A" : "W" + std::to_string(box.sources[i]);
        }
        source += "); ";
    }
    return source + "END_FBD END_PROGRAM";
}

bool isHorizontal(const Shape& shape) { return shape.y == shape.y2; }

// Do two lines look connected? Lines that only cross do not.
bool joins(const Shape& a, const Shape& b) {
    if (!touches(a, b)) return false;
    const bool aIsPoint = a.x == a.x2 && a.y == a.y2;
    const bool bIsPoint = b.x == b.x2 && b.y == b.y2;
    if (aIsPoint || bIsPoint || isHorizontal(a) == isHorizontal(b)) return true;
    const Shape& across = isHorizontal(a) ? a : b;
    const Shape& down = isHorizontal(a) ? b : a;
    const bool isCrossing =
        down.x > std::min(across.x, across.x2) && down.x < std::max(across.x, across.x2) &&
        across.y > std::min(down.y, down.y2) && across.y < std::max(down.y, down.y2);
    return !isCrossing;
}

Shape point(int x, int y) {
    Shape shape;
    shape.x = shape.x2 = x;
    shape.y = shape.y2 = y;
    return shape;
}

std::string readNetwork(const std::vector<NetworkBox>& boxes, const Picture& picture) {
    const PictureItem& item = picture.items.at(0);
    std::vector<Shape> lines;
    std::vector<Shape> outlines;
    for (const Shape& shape : item.shapes) {
        if (shape.kind == Shape::Kind::Wire && shape.signal >= 0) lines.push_back(shape);
        if (shape.kind == Shape::Kind::Box) outlines.push_back(shape);
    }
    for (const Shape& wire : lines) {
        if (wire.x != wire.x2 && wire.y != wire.y2) return "a wire is slanted";
        for (const Shape& box : outlines) {
            if (std::min(wire.x, wire.x2) < box.x2 && std::max(wire.x, wire.x2) > box.x &&
                std::min(wire.y, wire.y2) < box.y2 && std::max(wire.y, wire.y2) > box.y) {
                return "a wire runs through a box";
            }
        }
    }

    // Where the pins are, from the outlines, which are in source order.
    const auto pinY = [&](std::size_t box, std::size_t pin) {
        return outlines[box].y + 18 + 9 + static_cast<int>(pin) * 18;
    };
    for (std::size_t box = 0; box < boxes.size(); ++box) {
        // Everything that can be reached from the output of this box.
        std::vector<Shape> reached = {point(outlines[box].x2 + 14, pinY(box, 0))};
        std::vector<bool> isUsed(lines.size());
        for (std::size_t next = 0; next < reached.size(); ++next) {
            for (std::size_t i = 0; i < lines.size(); ++i) {
                if (isUsed[i] || !joins(reached[next], lines[i])) continue;
                isUsed[i] = true;
                reached.push_back(lines[i]);
            }
        }
        for (std::size_t other = 0; other < boxes.size(); ++other) {
            for (std::size_t pin = 0; pin < boxes[other].sources.size(); ++pin) {
                const Shape end = point(outlines[other].x - 14, pinY(other, pin));
                const bool isConnected =
                    std::any_of(reached.begin(), reached.end(),
                                [&](const Shape& shape) { return joins(shape, end); });
                const bool isExpected = boxes[other].sources[pin] == static_cast<int>(box);
                if (isConnected != isExpected) {
                    return boxes[box].name + (isExpected ? " does not reach " : " reaches ") +
                           boxes[other].name + " input " + std::to_string(pin);
                }
            }
        }
    }
    return "matches the source";
}

void testNetworkPictures() {
    std::mt19937 random(2);
    for (int i = 0; i < 300; ++i) {
        const std::vector<NetworkBox> boxes = randomNetwork(random);
        const std::string source = networkSource(boxes);
        Diagnostics diagnostics;
        const SourceFile file = analyze(source, diagnostics);
        expectEqual("no errors in the network", std::to_string(diagnostics.errorCount()), "0");
        expectEqual("network: " + source, readNetwork(boxes, drawPicture(file, measure, 0)),
                    "matches the source");
    }

    // A moved box goes where it was put, and the layout file keeps it there.
    const std::vector<NetworkBox> boxes = {{"W0", {-1, -1}}, {"W1", {0, -1}}, {"W2", {0, 1}}};
    Diagnostics diagnostics;
    const SourceFile file = analyze(networkSource(boxes), diagnostics);
    Layout layout;
    layout.set("P.F.N.W1", {400, 200});
    const Layout reread = Layout::parse(layout.toText());
    const Picture picture = drawPicture(file, measure, 0, reread);
    const Spot& spot = picture.spots.at(1);
    expectEqual("key of a box", spot.boxKey, "P.F.N.W1");
    expectEqual("moved box", std::to_string(spot.x - spot.originX) + ", " +
                                 std::to_string(spot.y - spot.originY), "400, 200");
    expectEqual("wires follow a moved box", readNetwork(boxes, picture), "matches the source");
    expectEqual("damaged layout is ignored",
                Layout::parse("nonsense\nP.F.N.W1 x 5\n# note\n\xFF").isEmpty() ? "yes" : "no",
                "yes");

    Layout repeated;
    repeated.set("P.F.N.Out#2", {30, 40});
    const Layout repeatedAgain = Layout::parse(repeated.toText());
    const BoxPosition* second = repeatedAgain.find("P.F.N.Out#2");
    expectEqual("repeated name in a layout", second ? std::to_string(second->x) : "lost", "30");

    // Wherever boxes are put, drawing must not fail.
    for (int i = 0; i < 200; ++i) {
        const std::vector<NetworkBox> some = randomNetwork(random);
        Layout moved;
        for (const NetworkBox& box : some) {
            if (random() % 2) {
                moved.set("P.F.N." + box.name, {static_cast<int>(random() % 900) - 100,
                                                static_cast<int>(random() % 900) - 100});
            }
        }
        Diagnostics ignored;
        drawPicture(analyze(networkSource(some), ignored), measure, 0, moved);
    }
    ++passed;
}

// ---------------------------------------------------------------------------
// SFC picture tests: every step and transition is drawn once, and no two overlap.

std::string readChart(const Picture& picture, std::size_t expected) {
    if (picture.spots.size() != expected) {
        return std::to_string(picture.spots.size()) + " parts instead of " +
               std::to_string(expected);
    }
    std::vector<int> lines;
    for (const Spot& spot : picture.spots) lines.push_back(spot.pos.line);
    std::sort(lines.begin(), lines.end());
    if (std::adjacent_find(lines.begin(), lines.end()) != lines.end()) return "drawn twice";
    for (std::size_t i = 0; i < picture.spots.size(); ++i) {
        const Spot& a = picture.spots[i];
        if (a.x < 0 || a.x + a.width > picture.width || a.y + a.height > picture.height) {
            return "outside the picture";
        }
        for (std::size_t j = i + 1; j < picture.spots.size(); ++j) {
            const Spot& b = picture.spots[j];
            if (a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height &&
                b.y < a.y + a.height) {
                return "parts from lines " + std::to_string(a.pos.line) + " and " +
                       std::to_string(b.pos.line) + " overlap";
            }
        }
    }
    return "complete";
}

void testChartPictures() {
    std::mt19937 random(3);
    for (int i = 0; i < 300; ++i) {
        // Not always a sound chart, but it must still be drawn in full.
        const unsigned steps = 1 + random() % 9;
        std::string source = "PROGRAM P VAR A, B : BOOL; END_VAR SFC C\n";
        for (unsigned step = 0; step < steps; ++step) {
            source += "STEP S" + std::to_string(step) + (step == 0 ? " INITIAL" : "");
            for (unsigned k = random() % 4; k > 0; --k) source += " -> B;";
            source += " END_STEP\n";
        }
        const unsigned transitions = random() % 14;
        for (unsigned t = 0; t < transitions; ++t) {
            const auto list = [&] {
                const unsigned first = random() % steps;
                if (steps < 2 || random() % 4 != 0) return "S" + std::to_string(first);
                return "(S" + std::to_string(first) + ", S" +
                       std::to_string((first + 1) % steps) + ")";
            };
            source += "TRANSITION T" + std::to_string(t) + " FROM " + list() + " TO " + list() +
                      " WHEN A & (B | !A);\n";
        }
        Diagnostics diagnostics;
        const SourceFile file = analyze(source + "END_SFC END_PROGRAM", diagnostics);
        const Picture picture = drawPicture(file, measure, 0);
        // A join is drawn only below the paths that it joins, so some may be left out.
        std::size_t joinCount = 0;
        for (const SfcTransition& transition :
             std::get<SfcBody>(file.programs.at(0).bodies.at(0)).transitions) {
            joinCount += transition.from.size() > 1;
        }
        std::string result = "wrong number of parts";
        for (std::size_t missing = 0; missing <= joinCount; ++missing) {
            if (picture.spots.size() == steps + transitions - missing) {
                result = readChart(picture, picture.spots.size());
            }
        }
        expectEqual("chart: " + source, result, "complete");
    }
}

// ---------------------------------------------------------------------------
// Project settings

void testSettings() {
    const auto overflow = [](const std::string& text) {
        Diagnostics diagnostics;
        const ProjectSettings settings = parseSettings(text, diagnostics);
        return diagnostics.hasErrors() ? diagnostics.sorted().front().id
                                       : std::string(nameOf(settings.integerOverflow));
    };
    expectEqual("no settings", overflow(""), "wrap");
    expectEqual("setting", overflow("# Note\r\n[execution]\r\ninteger_overflow = HOLD # why\r\n"),
                "hold");
    expectEqual("wrong value", overflow("[execution]\ninteger_overflow = explode"), "ATP0602");
    expectEqual("wrong name", overflow("[execution]\ninteger_overflo = hold"), "ATP0603");
    expectEqual("wrong section", overflow("integer_overflow = hold"), "ATP0603");
    expectEqual("nonsense", overflow("hello"), "ATP0601");

    const auto change = [](const std::string& text) {
        return withSetting(text, "execution", "integer_overflow", "fault");
    };
    expectEqual("new file", change(""), "[execution]\ninteger_overflow = fault\n");
    expectEqual("changed setting", change("# Keep\n[execution]\ninteger_overflow = wrap  # why\n"),
                "# Keep\n[execution]\ninteger_overflow = fault  # why\n");
    expectEqual("added setting", change("[execution]\n[other]\nx = 1\n"),
                "[execution]\ninteger_overflow = fault\n[other]\nx = 1\n");
    expectEqual("round trip", overflow(change("")), "fault");
}

// ---------------------------------------------------------------------------
// Commands

// Whatever the command pane inserts has to be correct where it belongs. Its names are
// not declared, so only problems with the syntax count.
void testCommands() {
    const auto wrap = [](CommandSet set, const Command& command) -> std::string {
        const std::string text = command.insertText();
        using Place = Command::Place;
        if (command.place == Place::File) return text;
        if (command.place == Place::Program) return "PROGRAM P\n" + text + "\nEND_PROGRAM";
        if (command.place == Place::Declaration) {
            return "PROGRAM P\nVAR\n" + text + "\nEND_VAR\nEND_PROGRAM";
        }
        std::string body;
        switch (set) {
            case CommandSet::Ladder:
                body = "LADDER L\n" +
                       (command.place == Place::Item     ? text
                        : command.place == Place::Value  ? "RUNG R " + text + " -> X;"
                        : command.place == Place::Output ? "RUNG R A " + text + ";"
                                                         : "RUNG R A " + text + " -> X;") +
                       "\nEND_LADDER";
                break;
            case CommandSet::StructuredText:
                body = command.place == Place::Statement      ? text
                       : command.place == Place::Continuation ? "X := A " + text + ";"
                                                              : "X := " + text + ";";
                body = "ST S\nFOR n := 1 TO 2 DO\n" + body + "\nEND_FOR;\nEND_ST";
                break;
            case CommandSet::FunctionBlockDiagram:
                body = "FBD F\n" +
                       (command.place == Place::Item    ? text
                        : command.place == Place::Value ? "NETWORK N AND(" + text + ", B) -> X;"
                                                        : "NETWORK N " + text) +
                       "\nEND_FBD";
                break;
            default: {
                const bool isHeading = command.place == Place::ChartHeading;
                const std::string condition = command.place == Place::Continuation ? "A " + text
                                              : command.place == Place::Value      ? text
                                                                                   : "A";
                body = "SFC C " + (isHeading ? text : "") + "\n" +
                       (command.place == Place::Item ? text : "") + "\nSTEP Q INITIAL\n" +
                       (command.place == Place::Statement ? text : "") +
                       "\nEND_STEP\nTRANSITION Z FROM Q TO Q WHEN " + condition +
                       ";\nEND_SFC";
            }
        }
        return "PROGRAM P\n" + body + "\nEND_PROGRAM";
    };

    for (CommandSet set :
         {CommandSet::Structure, CommandSet::Ladder, CommandSet::StructuredText,
          CommandSet::FunctionBlockDiagram, CommandSet::SequentialFunctionChart}) {
        for (const Command& command : commandsOf(set)) {
            const std::string name = titleOf(set) + ": " + command.name;
            Diagnostics diagnostics;
            analyze(wrap(set, command), diagnostics);
            std::string problems;
            for (const Diagnostic& diagnostic : diagnostics.sorted()) {
                // 02: syntax. 0414: not a function. 0406: no such input.
                const std::string id = diagnostic.id;
                if (id.substr(0, 5) == "ATP02" || id == "ATP0414" || id == "ATP0406") {
                    problems += id + " " + diagnostic.message + "; ";
                }
            }
            expectEqual(name + " is correct", problems, "");
            const auto marks = std::count(command.insert.begin(), command.insert.end(), '`');
            const bool hasBlank = command.insert != "EXIT;" && command.insert != "CONTINUE;";
            expectEqual(name + " has one part to fill in", std::to_string(marks),
                        hasBlank ? "2" : "0");
            bool fits = !command.icon.empty() && !command.summary.empty();
            for (const Shape& shape : command.icon) {
                fits = fits && shape.x >= 0 && shape.x <= kIconWidth && shape.y >= 0 &&
                       shape.y <= kIconHeight;
            }
            expectEqual(name + " has an icon and a summary", fits ? "yes" : "no", "yes");
        }
    }

    Diagnostics diagnostics;
    const SourceFile file = analyze(
        "PROGRAM P\nVAR\nEND_VAR\nLADDER L\nRUNG R A & !B -> X(S);\nEND_LADDER\nSFC C\n"
        "ACTION A : ST\nX := 1;\nEND_ACTION\nSTEP S INITIAL\nEND_STEP\nEND_SFC\nEND_PROGRAM",
        diagnostics);
    std::string sets;
    for (int line : {2, 5, 7, 9, 11}) sets += titleOf(commandSetAt(file, line)).substr(0, 3) + " ";
    expectEqual("language at a line", sets, "Pro Lad Seq Str Seq ");
    const auto find = [](CommandSet set, const std::string& symbol) {
        const Command* command = findCommand(set, symbol);
        return command == nullptr ? std::string("nothing") : command->name;
    };
    expectEqual("find a symbol", find(CommandSet::Ladder, "!"), "Normally-closed contact");
    expectEqual("find ignores case", find(CommandSet::Ladder, "ton"), "TON  On-delay timer");
    expectEqual("find a type", find(CommandSet::StructuredText, "real"), "REAL");
    expectEqual("a variable is not a command", find(CommandSet::StructuredText, "Step"),
                "nothing");

    const auto symbols = [](const std::string& line) {
        std::string found;
        for (std::size_t i = 0; i < line.size(); ++i) found += symbolAt(line, i) + " ";
        return found;
    };
    expectEqual("symbols in a line", symbols("!A->X(S);"), "! A -> -> X ( (S) ) ; ");
    expectEqual("member in a line", symbols("S.T>=1"), "S . .T >= >= 1 ");

    // Wherever the caret is, a rung, step, variable, or body must land between others.
    const std::string source =
        "PROGRAM P\n\nVAR\n    A, B : BOOL;\nEND_VAR\n\nLADDER L\n\n    RUNG R1\n        A &\n"
        "        B -> A;\n    RUNG R2 A -> B;\n\nEND_LADDER\nST T\n    IF A THEN\n\n"
        "        B := A;\n    END_IF;\nEND_ST\n\nFBD F\n    NETWORK N\n        A -> B;\n\n"
        "        B -> A;\nEND_FBD\n\nSFC C\n\n    STEP S INITIAL\n        -> A;\n\n"
        "    END_STEP\n    TRANSITION Q FROM S TO S\n        WHEN A;\n    ACTION D : LADDER\n"
        "        RUNG R3\n            A -> B;\n    END_ACTION\n\nEND_SFC\n\nEND_PROGRAM\n";
    Diagnostics unused;
    const SourceFile whole = analyze(source, unused);
    std::vector<std::string> lines;
    std::istringstream stream(source);
    for (std::string line; std::getline(stream, line);) lines.push_back(line);
    std::string wrong;
    int tried = 0;
    for (std::size_t caret = 1; caret <= lines.size(); ++caret) {
        const CommandSet here = commandSetAt(whole, static_cast<int>(caret));
        for (CommandSet set :
             {CommandSet::Structure, CommandSet::Ladder, CommandSet::StructuredText,
              CommandSet::FunctionBlockDiagram, CommandSet::SequentialFunctionChart}) {
            for (const Command& command : commandsOf(set)) {
                if (!command.hasOwnLine()) continue;
                if (command.place == Command::Place::Item && set != here) continue;
                const Insertion insertion = placeCommand(source, static_cast<int>(caret), command);
                std::string changed;
                for (std::size_t i = 0; i <= lines.size(); ++i) {
                    if (i > 0) changed += lines[i - 1] + "\n";
                    if (static_cast<int>(i) == insertion.afterLine) changed += insertion.text + "\n";
                }
                Diagnostics found;
                analyze(changed, found);
                ++tried;
                for (const Diagnostic& diagnostic : found.sorted()) {
                    if (std::string(diagnostic.id).substr(0, 5) != "ATP02") continue;
                    wrong += command.name + " at line " + std::to_string(caret) + ": " +
                             diagnostic.message + "\n";
                    break;
                }
            }
        }
    }
    expectEqual("inserting anywhere keeps the source correct", wrong, "");
    expectEqual("insertions were tried", tried > 500 ? "yes" : "no", "yes");

    const Command& ifCommand = *findCommand(CommandSet::StructuredText, "IF");
    const Insertion nested = placeCommand(source, 17, ifCommand);
    expectEqual("statement on a blank line", nested.text,
                "        IF Condition THEN\n            Output := TRUE;\n        END_IF;");
    expectEqual("part to fill in",
                std::to_string(nested.afterLine) + " " + (nested.replacesNext ? "replaces " : "") +
                    std::to_string(nested.selectLine) + ":" + std::to_string(nested.selectColumn) +
                    "+" + std::to_string(nested.selectLength),
                "16 replaces 0:11+9");

    const Command& contact = *findCommand(CommandSet::Ladder, "!");
    // The editor has one more line than the source, after the last line end.
    for (const std::string& text : {source, std::string()}) {
        const int last = static_cast<int>(std::count(text.begin(), text.end(), '\n')) + 1;
        expectEqual("nothing belongs after the end", belongsAt(text, last, contact) ? "yes" : "no",
                    "no");
        expectEqual("statement at the end",
                    placeCommand(text, last, ifCommand).afterLine < last ? "inside" : "after",
                    text.empty() ? "after" : "inside");
    }
    std::string places;
    for (std::size_t line = 1; line <= lines.size(); ++line) {
        if (belongsAt(source, static_cast<int>(line), contact)) places += std::to_string(line) + " ";
    }
    expectEqual("lines where a contact can go", places, "8 9 10 11 12 13 38 39 ");

    const Picture picture = drawPicture(file, measure, 400);
    std::string elements;
    for (const Shape& shape : picture.items.front().shapes) {
        if (shape.kind == Shape::Kind::Wire || shape.kind == Shape::Kind::Rail ||
            shape.kind == Shape::Kind::Text) {
            continue;
        }
        const Command* command = commandAt(picture, shape.x, shape.y);
        elements += (command == nullptr ? "nothing" : command->name) + ", ";
    }
    expectEqual("elements of a drawing", elements,
                "Normally-open contact, Normally-closed contact, Set coil, ");
}

// Makes the change that a drop asks for.
std::string applyDrop(const std::string& source, const Drop& drop, const Command& command) {
    std::vector<std::string> lines;
    std::istringstream stream(source);
    for (std::string line; std::getline(stream, line);) lines.push_back(line);
    if (drop.kind == Drop::Kind::OwnLines) {
        const Insertion insertion = placeCommand(source, drop.caretLine, command);
        auto position = lines.begin() + insertion.afterLine;
        if (insertion.replacesNext) *position = insertion.text;
        else lines.insert(position, insertion.text);
    } else if (drop.kind == Drop::Kind::InsideLine) {
        const auto insert = [&lines](SourcePos pos, std::string text) {
            text.erase(std::remove(text.begin(), text.end(), '`'), text.end());
            lines[static_cast<std::size_t>(pos.line - 1)].insert(
                static_cast<std::size_t>(pos.column - 1), text);
        };
        insert(drop.end, drop.after);
        insert(drop.pos, drop.before);
    }
    std::string result;
    for (const std::string& line : lines) result += line + "\n";
    return result;
}

// Dropping a contact on an element has to put it in series with that element alone, and
// dropping a branch has to put it in parallel, wherever the element is in the rung.
void testDropOnLadder(std::mt19937& random) {
    const Command& contact = commandsOf(CommandSet::Ladder)[1];
    const Command& branch = *findCommand(CommandSet::Ladder, "|");
    const std::string text = randomCondition(random, 2);
    const std::string source = inRung(text + " -> X;");
    Diagnostics diagnostics;
    const SourceFile file = analyze(source, diagnostics);
    const Picture picture = drawPicture(file, measure, 500);
    for (const Slot& slot : picture.slots) {
        for (int kind = 0; kind < 3; ++kind) {
            const Command& command = kind == 2 ? branch : contact;
            const Drop drop = dropOnPicture(
                file, picture, slot.x + (kind == 0 ? slot.width / 4 : 3 * slot.width / 4),
                slot.y + slot.height / 2, command);
            const std::string changed = applyDrop(source, drop, command);
            Diagnostics unused;
            const SourceFile after = analyze(changed, unused);
            // Read the text by hand: put parentheses around the element and the new part.
            const auto start = static_cast<std::size_t>(slot.pos.column - 1);
            const auto length = static_cast<std::size_t>(slot.end.column - slot.pos.column);
            std::string line = source;  // It is all on one line.
            const std::string element = line.substr(start, length);
            line.replace(start, length, "(" + element + (kind == 2 ? " | Input)" : " & Input)"));
            const SourceFile expected = analyze(line, unused);
            bool isSame = firstRung(after).condition != nullptr &&
                          firstRung(expected).condition != nullptr;
            for (int bits = 0; isSame && bits < 64; ++bits) {
                Inputs inputs;
                const char* const names[] = {"A", "B", "C", "D", "Input", "Unused"};
                for (int i = 0; i < 6; ++i) inputs[names[i]] = (bits >> i & 1) != 0;
                isSame = evaluate(*firstRung(after).condition, inputs) ==
                         evaluate(*firstRung(expected).condition, inputs);
            }
            expectEqual("drop " + std::to_string(kind) + " on " + element + " in " + text,
                        isSame ? "correct" : changed, "correct");
        }
    }
}

// Whatever is dropped wherever on a drawing, the source stays correct.
void testDrops(const std::filesystem::path& root) {
    std::mt19937 random(5);
    for (int i = 0; i < 100; ++i) testDropOnLadder(random);

    int accepted = 0;
    std::string wrong;
    for (const char* name : {"declarations", "function_block_diagram", "sequential_function_chart"}) {
        std::ifstream input(root / "conformance" / (std::string(name) + ".atp"));
        const std::string source{std::istreambuf_iterator<char>(input), {}};
        Diagnostics diagnostics;
        const SourceFile file = analyze(source, diagnostics);
        const Picture picture = drawPicture(file, measure, 500);
        for (int i = 0; i < 1500; ++i) {
            const CommandSet set = static_cast<CommandSet>(random() % 5);
            const std::vector<Command>& commands = commandsOf(set);
            const Command& command = commands[random() % commands.size()];
            const Drop drop = dropOnPicture(
                file, picture, static_cast<int>(random() % static_cast<unsigned>(picture.width)),
                static_cast<int>(random() % static_cast<unsigned>(picture.height)), command);
            if (drop.kind == Drop::Kind::Refused) {
                if (drop.reason.empty()) wrong += command.name + " refused without a reason\n";
                continue;
            }
            ++accepted;
            const std::string changed = applyDrop(source, drop, command);
            Diagnostics found;
            analyze(changed, found);
            for (const Diagnostic& diagnostic : found.sorted()) {
                if (diagnostic.id.substr(0, 5) != "ATP02") continue;
                wrong += command.name + " in " + name + ": " + format("", diagnostic) + "\n";
                break;
            }
        }
    }
    expectEqual("dropping anywhere keeps the source correct", wrong, "");
    expectEqual("drops were accepted", accepted > 1000 ? "yes" : std::to_string(accepted), "yes");
}

// ---------------------------------------------------------------------------
// Hardware files

void testHardware(const std::filesystem::path& root) {
    const std::filesystem::path folder = root / "hardware";
    const ProjectPrograms project = readProjectPrograms(folder.u8string());
    expectEqual("programs in the folder", std::to_string(project.programs.size()), "2");
    int files = 0;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        if (!isHardwareFile(entry.path().u8string())) continue;
        ++files;
        const std::string source = readText(entry.path());
        Diagnostics diagnostics;
        analyzeHardware(source, &project.programs, diagnostics);
        Marks marks;
        std::string messages;
        for (const Diagnostic& d : diagnostics.sorted()) {
            marks.emplace_back(d.pos.line, d.id);
            messages += "\n    " + format("", d);
        }
        const std::string expected = toText(expectedMarks(source));
        const std::string actual = toText(marks);
        expectEqual(entry.path().filename().string(), actual == expected ? actual : actual + messages,
                    expected);
    }
    expectEqual("hardware files", std::to_string(files), "5");

    // Every hardware command, inserted at every line of a file, has to be read correctly.
    const std::string whole = readText(folder / "correct.hardware");
    const int lines = static_cast<int>(std::count(whole.begin(), whole.end(), '\n'));
    std::string wrong;
    for (const Command& command : commandsOf(CommandSet::Hardware)) {
        for (int line = 1; line <= lines; ++line) {
            Drop drop;
            drop.kind = Drop::Kind::OwnLines;
            drop.caretLine = line;
            Diagnostics diagnostics;
            analyzeHardware(applyDrop(whole, drop, command), nullptr, diagnostics);
            for (const Diagnostic& d : diagnostics.sorted()) {
                if (d.id != "ATP0701" && d.id != "ATP0702" && d.id != "ATP0703" &&
                    d.id != "ATP0705") {
                    continue;
                }
                wrong += command.name + " at line " + std::to_string(line) + ": " + d.message + "\n";
                break;
            }
        }
    }
    expectEqual("inserting hardware anywhere", wrong, "");

    // Every template has to be correct as it is, and also after its suggestions are used.
    for (const HardwareTarget& target : hardwareTargets()) {
        for (bool isUsed : {false, true}) {
            std::string text = hardwareTemplate(target, "Machine", project.programs);
            if (isUsed) {
                std::istringstream stream(text);
                text.clear();
                for (std::string line; std::getline(stream, line);) {
                    const std::size_t slashes = line.find("// ");
                    const bool isSuggestion =
                        slashes != std::string::npos && line.find("?;") == std::string::npos &&
                        (line.find("<-") != std::string::npos ||
                         line.find("->") != std::string::npos ||
                         line.find(":= '") != std::string::npos ||
                         line.find("ETHERNET") != std::string::npos);
                    if (isSuggestion) line.erase(slashes, 3);
                    text += line + "\n";
                }
            }
            Diagnostics diagnostics;
            analyzeHardware(text, &project.programs, diagnostics);
            std::string problems;
            for (const Diagnostic& d : diagnostics.sorted()) problems += format("", d) + "\n";
            expectEqual(std::string(target.name) + (isUsed ? " with suggestions" : " template"),
                        problems, "");
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: atropos_tests TESTS_DIRECTORY\n";
        return 2;
    }
    testFiles(argv[1]);
    testTrees();
    testLexical();
    testMessages();
    testDamagedInput();
    testPictures();
    testNetworkPictures();
    testChartPictures();
    testSettings();
    testCommands();
    testDrops(argv[1]);
    testHardware(argv[1]);
    testSimulation(argv[1]);
    testLiveChart();
    std::cout << passed << " passed, " << failures << " failed\n";
    return failures == 0 ? 0 : 1;
}
