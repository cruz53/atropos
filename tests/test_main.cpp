// Front-end tests.
//
// File tests: every .atp file under tests/ is analyzed, and its diagnostics are
// compared with the "//! ID" markers in the file. To add a case, add a line.
//
// Structure tests: a rung is parsed and compared with a written-out tree, where
// (& a b) is series and (| a b) is parallel.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "ast_json.h"
#include "frontend.h"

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
    std::cout << passed << " passed, " << failures << " failed\n";
    return failures == 0 ? 0 : 1;
}
