#include "parser.h"

#include <utility>

#include "catalog.h"
#include "text.h"

namespace atropos {

namespace {

// Limits far beyond any real rung. They keep damaged or hostile input from
// exhausting the stack or memory. Each level of parentheses is a level of recursion.
constexpr int kMaxNesting = 100;
constexpr int kMaxElements = 1000;

template <typename Node>
std::unique_ptr<Expression> makeExpression(Node node) {
    auto expression = std::make_unique<Expression>();
    expression->node = std::move(node);
    return expression;
}

}  // namespace

Parser::Parser(std::string_view source, Diagnostics& diagnostics)
    : lexer_(source, diagnostics), diagnostics_(diagnostics) {
    current_ = lexer_.next();
}

// ---------------------------------------------------------------------------
// Token handling

void Parser::advance() {
    previousEnd_ = current_.end;
    current_ = lexer_.next();
}

bool Parser::atWord(std::string_view word) const { return sameName(current_.text, word); }

bool Parser::atEndWord() const { return isClosingWord(current_.text); }

bool Parser::atProgramWord() const {
    switch (current_.kind) {
        case TokenKind::EndOfFile:
        case TokenKind::KwProgram:
        case TokenKind::KwEndProgram:
        case TokenKind::KwLadder:
        case TokenKind::KwEndLadder:
        case TokenKind::KwRung:
        case TokenKind::KwVar:
        case TokenKind::KwEndVar:
            return true;
        default:
            return false;
    }
}

bool Parser::acceptWord(std::string_view word) {
    if (!atWord(word)) return false;
    advance();
    return true;
}

void Parser::expectWord(std::string_view word, const std::string& context) {
    if (acceptWord(word)) return;
    fail(current_.pos, "ATP0224",
         "expected " + std::string(word) + " " + context + ", found " + describe(current_));
}

bool Parser::accept(TokenKind kind) {
    if (!at(kind)) return false;
    advance();
    return true;
}

Token Parser::expect(TokenKind kind, const std::string& id, const std::string& message) {
    if (!at(kind)) fail(current_.pos, id, message + ", found " + describe(current_));
    Token token = current_;
    advance();
    return token;
}

// A forgotten ';' is common and harmless to repair: if the next thing clearly starts
// something new, report it and keep what was read. That avoids a string of false
// errors about names that were in fact declared.
void Parser::expectSemicolon(const std::string& after) {
    if (accept(TokenKind::Semicolon)) return;
    const std::string message = "expected ';' to end " + after;
    const bool startsSomethingNew =
        current_.pos.line > previousEnd_.line || atProgramWord() || atEndWord();
    // Point at the end of the statement, not at whatever follows it.
    if (!startsSomethingNew) fail(previousEnd_, "ATP0208", message);
    diagnostics_.error(previousEnd_, "ATP0208", message);
}

void Parser::fail(SourcePos pos, const std::string& id, const std::string& message) {
    diagnostics_.error(pos, id, message);
    throw SyntaxError{};
}

// ---------------------------------------------------------------------------
// Names

void Parser::rejectReservedName(const Token& name) {
    const std::string text = toUpper(name.text);
    if (language_ == Language::Ladder && (text == "AND" || text == "OR" || text == "NOT")) {
        const char* symbol = text == "AND" ? "&" : text == "OR" ? "|" : "!";
        fail(name.pos, "ATP0204",
             "'" + text + "' is a Structured Text operator; ladder uses '" + symbol + "'");
    }
    if (text == "TRUE" || text == "FALSE") {
        fail(name.pos, "ATP0205", "'" + text + "' cannot be used as a contact, a coil, or a name");
    }
    // The same words are reserved in every language, so that a variable can be used in
    // all of them (spec/language.md 3.4).
    if (isReservedWord(text)) {
        fail(name.pos, "ATP0206", "'" + text + "' is a reserved word and cannot be used as a name");
    }
    ElementaryType type{};
    if (isActionName(text) || isComparisonName(text) || findElementaryType(text, type) ||
        findStandardFunctionBlock(text) != nullptr) {
        fail(name.pos, "ATP0206",
             "'" + text + "' is a standard name and cannot be used as a variable, instance, or "
                          "other name");
    }
}

Token Parser::expectName(const std::string& what) {
    Token name = expect(TokenKind::Identifier, "ATP0201", "expected " + what);
    rejectReservedName(name);
    return name;
}

Reference Parser::finishReference(const Token& first) {
    rejectReservedName(first);
    Reference reference{first.text, first.pos};
    while (accept(TokenKind::Dot)) {
        const Token member =
            expect(TokenKind::Identifier, "ATP0201", "expected a member name after '.'");
        reference.name += "." + member.text;
    }
    return reference;
}

// ---------------------------------------------------------------------------
// Program structure

SourceFile Parser::parseFile() {
    SourceFile file;
    while (!at(TokenKind::EndOfFile)) {
        if (at(TokenKind::KwProgram)) {
            file.programs.push_back(parseProgram());
        } else {
            diagnostics_.error(current_.pos, "ATP0202",
                               "expected PROGRAM, found " + describe(current_));
            while (!at(TokenKind::EndOfFile) && !at(TokenKind::KwProgram)) advance();
        }
    }
    return file;
}

Program Parser::parseProgram() {
    Program program;
    const SourcePos start = current_.pos;
    advance();  // PROGRAM
    program.pos = start;
    try {
        const Token name = expectName("a program name");
        program.name = name.text;
        program.pos = name.pos;
    } catch (const SyntaxError&) {
        recoverInProgram();
    }

    for (;;) {
        if (accept(TokenKind::KwEndProgram)) return program;
        if (at(TokenKind::EndOfFile) || at(TokenKind::KwProgram)) {
            diagnostics_.error(start, "ATP0203", "PROGRAM has no matching END_PROGRAM");
            return program;
        }
        if (at(TokenKind::KwVar)) {
            if (!program.bodies.empty()) {
                diagnostics_.error(current_.pos, "ATP0221",
                                   "VAR must come before the first control language body");
            }
            parseVarBlock(program.declarations);
        } else if (at(TokenKind::KwLadder)) {
            program.bodies.push_back(parseLadderBody());
        } else if (atWord("ST")) {
            program.bodies.push_back(parseStBody());
        } else if (atWord("FBD")) {
            program.bodies.push_back(parseFbdBody());
        } else if (atWord("SFC")) {
            program.bodies.push_back(parseSfcBody());
        } else {
            diagnostics_.error(current_.pos, "ATP0202",
                               "expected VAR, a control language body, or END_PROGRAM, found " +
                                   describe(current_));
            advance();
            recoverInProgram();
        }
    }
}

void Parser::parseVarBlock(std::vector<Declaration>& declarations) {
    const SourcePos start = current_.pos;
    advance();  // VAR
    for (const char* word : {"RETAIN", "NON_RETAIN", "PERSISTENT", "CONSTANT"}) {
        if (atWord(word)) {
            diagnostics_.error(current_.pos, "ATP0902",
                               std::string("VAR ") + word + " is not supported yet");
            advance();
        }
    }
    for (;;) {
        if (accept(TokenKind::KwEndVar)) return;
        if (at(TokenKind::EndOfFile) || at(TokenKind::KwEndProgram) ||
            at(TokenKind::KwProgram) || at(TokenKind::KwLadder) || at(TokenKind::KwEndLadder) ||
            at(TokenKind::KwRung) || at(TokenKind::KwVar)) {
            diagnostics_.error(start, "ATP0203", "VAR has no matching END_VAR");
            return;
        }
        try {
            declarations.push_back(parseDeclaration());
        } catch (const SyntaxError&) {
            recoverToSemicolon();
        }
    }
}

Declaration Parser::parseDeclaration() {
    Declaration declaration;
    do {
        const Token name = expectName("a variable name");
        declaration.names.push_back(Reference{name.text, name.pos});
    } while (accept(TokenKind::Comma));
    expect(TokenKind::Colon, "ATP0222",
           "expected ':' and a type after '" + declaration.names.back().name + "'");

    const Token type = expect(TokenKind::Identifier, "ATP0222", "expected a type after ':'");
    declaration.typeName = type.text;
    declaration.typePos = type.pos;

    if (accept(TokenKind::Assign)) {
        Value value = parseValue();
        if (std::holds_alternative<Reference>(value)) {
            fail(positionOf(value), "ATP0223",
                 "an initial value must be a constant, such as 100, T#3s, or TRUE");
        }
        declaration.initialValue = std::move(value);
    }
    expectSemicolon("the declaration");
    return declaration;
}

void Parser::parseBodyHeader(std::string& name, SourcePos& pos) {
    const Token language = current_;
    pos = language.pos;
    advance();
    try {
        const Token token = expectName("a name for the " + toUpper(language.text) + " body");
        name = token.text;
        pos = token.pos;
    } catch (const SyntaxError&) {
        // Go on without a name. The error is already reported.
    }
}

void Parser::expectClosing(const std::string& word, const std::string& what, SourcePos start) {
    if (acceptWord(word)) return;
    diagnostics_.error(start, "ATP0203", what + " has no matching " + word);
}

LadderBody Parser::parseLadderBody() {
    LadderBody body;
    language_ = Language::Ladder;
    const SourcePos start = current_.pos;
    parseBodyHeader(body.name, body.pos);
    parseRungs(body.rungs, "END_LADDER");
    expectClosing("END_LADDER", "LADDER", start);
    return body;
}

void Parser::parseRungs(std::vector<Rung>& rungs, std::string_view closing) {
    for (;;) {
        if (atWord(closing) || at(TokenKind::EndOfFile) || at(TokenKind::KwEndProgram) ||
            at(TokenKind::KwProgram) || at(TokenKind::KwLadder)) {
            return;
        }
        if (!at(TokenKind::KwRung)) {
            diagnostics_.error(current_.pos, "ATP0202",
                               "expected RUNG or " + std::string(closing) + ", found " +
                                   describe(current_));
            advance();  // Always move on, or a stray VAR would be seen forever.
            recoverToSemicolon();
            continue;
        }

        Rung rung;
        try {
            parseRung(rung);
        } catch (const SyntaxError&) {
            rung.condition = nullptr;
            rung.targets.clear();
            recoverToSemicolon();
        }
        rung.end = previousEnd_;
        if (!rung.name.empty()) rungs.push_back(std::move(rung));
    }
}

// Skips to the next thing that can start or end a body.
void Parser::recoverInProgram() {
    while (!at(TokenKind::EndOfFile) && !at(TokenKind::KwEndProgram) &&
           !at(TokenKind::KwProgram) && !at(TokenKind::KwLadder) && !at(TokenKind::KwVar) &&
           !atWord("ST") && !atWord("FBD") && !atWord("SFC")) {
        advance();
    }
}

// Skips to the end of the damaged rung, statement, or declaration.
void Parser::recoverToSemicolon() {
    while (!atProgramWord() && !atEndWord()) {
        const bool isSemicolon = at(TokenKind::Semicolon);
        advance();
        if (isSemicolon) return;
    }
}

// ---------------------------------------------------------------------------
// Ladder

void Parser::parseRung(Rung& rung) {
    advance();  // RUNG
    const Token name = expectName("a rung name");
    rung.name = name.text;
    rung.pos = name.pos;
    rung.condition = parseContactExpression();

    if (!at(TokenKind::Arrow)) {
        fail(current_.pos, "ATP0207",
             "expected '&', '|', or '->' and a target, found " + describe(current_));
    }
    while (accept(TokenKind::Arrow)) rung.targets.push_back(parseTarget());

    expectSemicolon("rung '" + rung.name + "'");
}

std::unique_ptr<Expression> Parser::parseContactExpression() {
    nestingDepth_ = 0;
    elementCount_ = 0;
    const SourcePos start = current_.pos;
    std::unique_ptr<Expression> condition = parseExpression();
    condition->pos = start;
    condition->end = previousEnd_;
    return condition;
}

// Power-flow binding (spec/ladder.md 4.1): there is no operator precedence.
// Each operator joins everything built so far to the next single term.
std::unique_ptr<Expression> Parser::parseExpression() {
    std::unique_ptr<Expression> soFar = parseTerm();
    while (at(TokenKind::Amp) || at(TokenKind::Pipe)) {
        const auto kind = at(TokenKind::Amp) ? Link::Kind::Series : Link::Kind::Parallel;
        advance();
        std::unique_ptr<Expression> next = parseTerm();
        // If the rung began with a group, soFar is already a chain, and adding to
        // it is right: (A | B) & C means the same as A | B & C.
        if (!std::holds_alternative<Chain>(soFar->node)) {
            Chain chain;
            chain.first = std::move(soFar);
            soFar = makeExpression(std::move(chain));
        }
        std::get<Chain>(soFar->node).links.push_back(Link{kind, std::move(next)});
    }
    if (atWord("AND") || atWord("OR") || atWord("NOT")) rejectReservedName(current_);
    return soFar;
}

std::unique_ptr<Expression> Parser::parseTerm() {
    if (!at(TokenKind::LParen)) {
        if (++elementCount_ > kMaxElements) {
            fail(current_.pos, "ATP0209",
                 "rung has more than " + std::to_string(kMaxElements) + " elements");
        }
        const SourcePos start = current_.pos;
        std::unique_ptr<Expression> element =
            at(TokenKind::Bang) ? parseNegatedContact() : parseContactOrElement();
        element->pos = start;
        element->end = previousEnd_;
        return element;
    }

    const SourcePos open = current_.pos;
    if (++nestingDepth_ > kMaxNesting) {
        fail(open, "ATP0209",
             "parentheses are nested more than " + std::to_string(kMaxNesting) + " deep");
    }
    advance();
    std::unique_ptr<Expression> group = parseExpression();
    if (!at(TokenKind::RParen)) {
        fail(current_.pos, "ATP0210",
             "expected ')' to close the '(' at " + std::to_string(open.line) + ":" +
                 std::to_string(open.column) + ", found " + describe(current_));
    }
    advance();
    --nestingDepth_;
    return group;
}

// '!' is the normally-closed contact, not a general NOT (spec/ladder.md 4.7).
std::unique_ptr<Expression> Parser::parseNegatedContact() {
    const SourcePos bang = current_.pos;
    advance();
    const std::string rule = "'!' applies to a single contact only; ";
    if (at(TokenKind::LParen)) {
        fail(bang, "ATP0211",
             rule + "write !(A | B) as !A & !B, and !(A & B) as (!A | !B)");
    }
    if (at(TokenKind::Bang)) fail(bang, "ATP0211", rule + "remove the double '!'");

    const Token name = expect(TokenKind::Identifier, "ATP0201", "expected a variable after '!'");
    if (isComparisonName(name.text)) {
        fail(bang, "ATP0211",
             rule + "use the opposite comparison, or drive a coil from " + name.text +
                 " and use that coil's normally-closed contact");
    }
    if (at(TokenKind::Colon)) {
        fail(bang, "ATP0211",
             rule + "run " + name.text +
                 " in its own rung, then use a normally-closed contact on its output");
    }
    return makeExpression(Contact{finishReference(name), true});
}

std::unique_ptr<Expression> Parser::parseContactOrElement() {
    const Token name =
        expect(TokenKind::Identifier, "ATP0212", "expected a contact, an element, or '('");

    if (isComparisonName(name.text)) return makeExpression(parseComparison(name));
    if (isActionName(name.text) && at(TokenKind::LParen)) {
        fail(name.pos, "ATP0213",
             "'" + name.text + "' passes no power, so it can only follow '->'");
    }
    if (at(TokenKind::Colon)) return makeExpression(parseFunctionBlockCall(name));

    Reference variable = finishReference(name);
    if (at(TokenKind::LParen)) {
        fail(name.pos, "ATP0214",
             "'" + variable.name +
                 "' is not a standard boolean element; a function block is written "
                 "Instance:Type(...)");
    }
    return makeExpression(Contact{std::move(variable), false});
}

Target Parser::parseTarget() {
    if (at(TokenKind::Bang)) {
        fail(current_.pos, "ATP0211", "'!' applies to contacts; a coil cannot be negated");
    }
    if (++elementCount_ > kMaxElements) {
        fail(current_.pos, "ATP0209",
             "rung has more than " + std::to_string(kMaxElements) + " elements");
    }
    const Token name = expect(TokenKind::Identifier, "ATP0215",
                              "expected a coil, a function block, or an action after '->'");
    if (isActionName(name.text)) return parseMove(name);
    if (isComparisonName(name.text)) {
        fail(name.pos, "ATP0213",
             "'" + name.text + "' is a condition, so it cannot follow '->'");
    }
    if (at(TokenKind::Colon)) return parseFunctionBlockCall(name);

    Coil coil;
    coil.variable = finishReference(name);
    if (!parseCoilQualifier(coil)) {
        fail(name.pos, "ATP0216",
             "'" + coil.variable.name +
                 "' is not a standard action, and a coil can only be followed by (S) to set or "
                 "(R) to reset");
    }
    return coil;
}

// Reads an optional (S) or (R). Returns false if there is something else in the
// parentheses.
bool Parser::parseCoilQualifier(Coil& coil) {
    if (!accept(TokenKind::LParen)) return true;
    if (atWord("S")) {
        coil.kind = Coil::Kind::Set;
    } else if (atWord("R")) {
        coil.kind = Coil::Kind::Reset;
    } else {
        return false;
    }
    advance();
    expect(TokenKind::RParen, "ATP0210", "expected ')' after S or R");
    return true;
}

FunctionBlockCall Parser::parseFunctionBlockCall(const Token& instance) {
    rejectReservedName(instance);
    advance();  // :
    FunctionBlockCall call;
    call.instance = instance.text;
    call.pos = instance.pos;
    const Token type =
        expect(TokenKind::Identifier, "ATP0201", "expected a function block type after ':'");
    call.type = toUpper(type.text);
    call.typePos = type.pos;
    expect(TokenKind::LParen, "ATP0217",
           "expected '(' after function block type '" + call.type + "'");
    if (accept(TokenKind::RParen)) return call;
    do {
        const Token name =
            expect(TokenKind::Identifier, "ATP0201", "expected an input name such as PT");
        expect(TokenKind::Assign, "ATP0218", "expected ':=' after input '" + name.text + "'");
        call.parameters.push_back(Parameter{toUpper(name.text), name.pos, parseValue()});
    } while (accept(TokenKind::Comma));
    expect(TokenKind::RParen, "ATP0210", "expected ',' or ')' in the input list");
    return call;
}

MoveAction Parser::parseMove(const Token& name) {
    const std::string usage = " in MOVE(source, destination)";
    expect(TokenKind::LParen, "ATP0217", "expected '('" + usage);
    Value source = parseValue();
    expect(TokenKind::Comma, "ATP0219", "expected ',' and a destination" + usage);
    const Token destination =
        expect(TokenKind::Identifier, "ATP0201", "expected a destination variable" + usage);
    MoveAction move{name.pos, std::move(source), finishReference(destination)};
    expect(TokenKind::RParen, "ATP0210", "expected ')'" + usage);
    return move;
}

Comparison Parser::parseComparison(const Token& name) {
    const std::string usage = " in " + name.text + "(left, right)";
    expect(TokenKind::LParen, "ATP0217", "expected '('" + usage);
    Value left = parseValue();
    expect(TokenKind::Comma, "ATP0219", "expected ',' and a second value" + usage);
    Value right = parseValue();
    expect(TokenKind::RParen, "ATP0210", "expected ')'" + usage);
    return Comparison{toUpper(name.text), name.pos, std::move(left), std::move(right)};
}

Value Parser::parseValue() {
    const Token token = current_;
    if (!token.valid) throw SyntaxError{};  // The lexer already reported it.
    if (accept(TokenKind::Number)) return NumberLiteral{token.text, token.pos};
    if (accept(TokenKind::Time)) return TimeLiteral{token.text, token.nanoseconds, token.pos};
    expect(TokenKind::Identifier, "ATP0220", "expected a variable, number, time, TRUE, or FALSE");
    if (sameName(token.text, "TRUE")) return BoolLiteral{true, token.pos};
    if (sameName(token.text, "FALSE")) return BoolLiteral{false, token.pos};
    return finishReference(token);
}

}  // namespace atropos
