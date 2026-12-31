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
#include "frontend.h"
#include "ladder_picture.h"

namespace {

using namespace atropos;

int failures = 0;
int passed = 0;

void expectEqual(const std::string& what, const std::string& actual, const std::string& expected) {
    if (actual == expected) {
        ++passed;
        return;
    }
    ++failures;
    std::cerr << "FAIL " << what << "\n  expected: " << expected << "\n  actual:   " << actual
              << "\n";
}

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
    expectEqual(condition, tree(*file.programs.at(0).bodies.at(0).rungs.at(0).condition),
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
        file.programs.at(0).bodies.at(0).rungs.at(0).targets.at(0));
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
bool conducts(const RungPicture& rung, const Inputs& inputs, bool& isSound) {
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
    Shape terminal = coil;
    terminal.x = terminal.x2 = coil.x - kCoilHalfWidth;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (live[i] && touches(lines[i], terminal)) return true;
    }
    return false;
}

int measure(const std::string& content) { return static_cast<int>(content.size()) * 7; }

void testCircuit(const std::string& condition) {
    Diagnostics diagnostics;
    const SourceFile file = analyze(inRung(condition + " -> X;"), diagnostics);
    const Rung& rung = file.programs.at(0).bodies.at(0).rungs.at(0);
    const RungPicture picture = drawLadder(file, measure, 0).rungs.at(0);
    std::string result = "matches the logic";
    for (int bits = 0; bits < 16; ++bits) {
        const Inputs inputs = {
            {"A", bits & 1}, {"B", bits & 2}, {"C", bits & 4}, {"D", bits & 8}};
        bool isSound = true;
        const bool drawn = conducts(picture, inputs, isSound);
        if (!isSound) result = "has a bad wire or label";
        if (drawn != evaluate(*rung.condition, inputs)) {
            result = "differs for inputs " + std::to_string(bits);
        }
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
    const LadderPicture picture = drawLadder(file, measure, 0);
    expectEqual("damaged rung is kept", std::to_string(picture.rungs.size()), "2");
    expectEqual("damaged rung is marked", picture.rungs.at(0).damaged ? "yes" : "no", "yes");
    expectEqual("next rung is drawn", picture.rungs.at(1).damaged ? "no" : "yes", "yes");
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
    std::cout << passed << " passed, " << failures << " failed\n";
    return failures == 0 ? 0 : 1;
}
