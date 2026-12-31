// Structured Text (spec/structured-text.md section 8).
#include <utility>

#include "parser.h"
#include "text.h"

namespace atropos {

namespace {

// Limits far beyond any real program. They keep damaged or hostile input from
// exhausting the stack, since each level of nesting is a level of recursion.
constexpr int kMaxNesting = 100;
constexpr int kMaxOperands = 1000;
constexpr int kMaxBlocks = 50;

// Precedence, from loosest to tightest.
constexpr int kLevelOr = 1;
constexpr int kLevelXor = 2;
constexpr int kLevelAnd = 3;
constexpr int kLevelCompare = 4;
constexpr int kLevelSum = 5;
constexpr int kLevelProduct = 6;

template <typename Node>
StExpressionPtr makeExpression(SourcePos pos, Node node) {
    auto expression = std::make_unique<StExpression>();
    expression->pos = pos;
    expression->node = std::move(node);
    return expression;
}

}  // namespace

StBody Parser::parseStBody() {
    StBody body;
    language_ = Language::StructuredText;
    const SourcePos start = current_.pos;
    parseBodyHeader(body.name, body.pos);
    for (;;) {
        parseStStatements(body.statements);
        if (atWord("END_ST") || atProgramWord()) break;
        // For example an END_IF or ELSE that belongs to nothing.
        diagnostics_.error(current_.pos, "ATP0202",
                           "expected a statement or END_ST, found " + describe(current_));
        advance();
        accept(TokenKind::Semicolon);
    }
    expectClosing("END_ST", "ST", start);
    return body;
}

// ---------------------------------------------------------------------------
// Statements

// Reads statements up to a word that ends or divides a block, or a CASE label.
void Parser::parseStStatements(StStatements& statements) {
    while (!atProgramWord() && !atEndWord() && !atWord("ELSE") && !atWord("ELSIF") &&
           !atWord("UNTIL") && !at(TokenKind::Number)) {
        if (accept(TokenKind::Semicolon)) continue;  // An empty statement.
        const SourcePos before = current_.pos;
        try {
            statements.push_back(parseStStatement());
        } catch (const SyntaxError&) {
            recoverToSemicolon();
            const bool moved =
                current_.pos.line != before.line || current_.pos.column != before.column;
            if (!moved && !atProgramWord() && !atEndWord()) advance();
        }
    }
}

// The statements inside IF, FOR, and so on.
void Parser::parseStNested(StStatements& statements) {
    if (++blockDepth_ > kMaxBlocks) {
        --blockDepth_;
        fail(current_.pos, "ATP0209",
             "statements are nested more than " + std::to_string(kMaxBlocks) + " deep");
    }
    parseStStatements(statements);  // Reports its own errors and does not throw.
    --blockDepth_;
}

// Reads END_IF; and the like. If it is missing, that is the only error to report.
void Parser::closeStBlock(const std::string& what, SourcePos start) {
    if (atWord("END_" + what)) {
        advance();
        expectSemicolon("END_" + what);
    } else {
        diagnostics_.error(start, "ATP0203", what + " has no matching END_" + what);
    }
}

std::unique_ptr<StStatement> Parser::parseStStatement() {
    auto statement = std::make_unique<StStatement>();
    const Token first = current_;
    statement->pos = first.pos;

    if (acceptWord("IF")) {
        statement->node = parseStIf(first.pos);
        return statement;
    }
    if (acceptWord("CASE")) {
        statement->node = parseStCase(first.pos);
        return statement;
    }
    if (acceptWord("FOR")) {
        statement->node = parseStFor(first.pos);
        return statement;
    }
    if (acceptWord("WHILE")) {
        StWhile loop;
        loop.condition = parseStHeader("DO");
        parseStNested(loop.statements);
        closeStBlock("WHILE", first.pos);
        statement->node = std::move(loop);
        return statement;
    }
    if (acceptWord("REPEAT")) {
        StRepeat loop;
        parseStNested(loop.statements);
        expectWord("UNTIL", "and a condition to end REPEAT");
        loop.until = parseStHeader("END_REPEAT");
        statement->node = std::move(loop);
        expectSemicolon("END_REPEAT");
        return statement;
    }
    if (acceptWord("EXIT")) {
        statement->node = StExit{};
        expectSemicolon("EXIT");
        return statement;
    }
    if (acceptWord("CONTINUE")) {
        statement->node = StContinue{};
        expectSemicolon("CONTINUE");
        return statement;
    }
    if (atWord("RETURN")) fail(first.pos, "ATP0902", "RETURN is not supported yet");

    expect(TokenKind::Identifier, "ATP0230", "expected a statement");
    if (at(TokenKind::LParen)) {
        rejectReservedName(first);
        advance();
        nestingDepth_ = 0;
        StBlockCall call;
        call.instance = first.text;
        if (!accept(TokenKind::RParen)) {
            do {
                const Token name =
                    expect(TokenKind::Identifier, "ATP0201", "expected an input name such as PT");
                expect(TokenKind::Assign, "ATP0218",
                       "expected ':=' after input '" + name.text + "'");
                call.parameters.push_back(
                    StParameter{toUpper(name.text), name.pos, parseStExpression()});
            } while (accept(TokenKind::Comma));
            expect(TokenKind::RParen, "ATP0210", "expected ',' or ')' in the input list");
        }
        statement->node = std::move(call);
        expectSemicolon("the call of '" + first.text + "'");
        return statement;
    }

    StAssignment assignment;
    assignment.target = finishReference(first);
    if (at(TokenKind::Equal)) {
        fail(current_.pos, "ATP0231", "'=' compares two values; use ':=' to assign");
    }
    if (at(TokenKind::Colon)) {
        fail(current_.pos, "ATP0232",
             "Structured Text calls a block without its type: " + first.text + "(...)");
    }
    if (at(TokenKind::Arrow)) {
        fail(current_.pos, "ATP0232", "'->' is not used in Structured Text; write " +
                                          assignment.target.name + " := value");
    }
    expect(TokenKind::Assign, "ATP0231", "expected ':=' after '" + assignment.target.name + "'");
    assignment.value = parseStExpression();
    statement->node = std::move(assignment);
    expectSemicolon("the statement");
    return statement;
}

// Reads an expression and the word after it. After an error, skips the rest of the
// line, so that the block itself can still be read.
StExpressionPtr Parser::parseStHeader(std::string_view closing) {
    const int line = current_.pos.line;
    try {
        StExpressionPtr expression = parseStExpression();
        expectWord(closing, "after the expression");
        return expression;
    } catch (const SyntaxError&) {
        while (current_.pos.line == line && !atWord(closing) && !at(TokenKind::Semicolon) &&
               !atProgramWord()) {
            advance();
        }
        acceptWord(closing);
        return nullptr;
    }
}

StIf Parser::parseStIf(SourcePos start) {
    StIf statement;
    do {
        StIf::Branch branch;
        branch.condition = parseStHeader("THEN");
        parseStNested(branch.statements);
        statement.branches.push_back(std::move(branch));
    } while (acceptWord("ELSIF"));
    const Token divider = current_;
    if (acceptWord("ELSE")) {
        const bool isElseIf = atWord("IF") && current_.pos.line == divider.pos.line;
        parseStNested(statement.otherwise);
        if (isElseIf && !atWord("END_IF")) {
            fail(divider.pos, "ATP0203",
                 "'ELSE IF' starts a second IF, which needs its own END_IF; did you mean ELSIF?");
        }
    }
    closeStBlock("IF", start);
    return statement;
}

StCase Parser::parseStCase(SourcePos start) {
    StCase statement;
    statement.selector = parseStHeader("OF");
    while (at(TokenKind::Number)) {
        StCase::Branch branch;
        try {
            do {
                branch.labels.push_back(parseStLabel());
            } while (accept(TokenKind::Comma));
            expect(TokenKind::Colon, "ATP0233", "expected ':' after the CASE label");
        } catch (const SyntaxError&) {
            recoverToSemicolon();
        }
        parseStNested(branch.statements);
        statement.branches.push_back(std::move(branch));
    }
    if (statement.branches.empty() && !atWord("END_CASE")) {
        diagnostics_.error(current_.pos, "ATP0233",
                           "expected a CASE label such as 1: or 4..9:, found " +
                               describe(current_));
        parseStNested(statement.otherwise);
        statement.otherwise.clear();
    }
    if (acceptWord("ELSE")) parseStNested(statement.otherwise);
    closeStBlock("CASE", start);
    return statement;
}

StCase::Label Parser::parseStLabel() {
    if (!current_.valid) {
        advance();
        throw SyntaxError{};  // The lexer already reported it.
    }
    const Token low = expect(TokenKind::Number, "ATP0233", "expected a whole number");
    StCase::Label label{NumberLiteral{low.text, low.pos}, NumberLiteral{low.text, low.pos}};
    if (accept(TokenKind::DotDot)) {
        if (!current_.valid) {
            advance();
            throw SyntaxError{};
        }
        const Token high = expect(TokenKind::Number, "ATP0233", "expected the end of the range");
        label.high = NumberLiteral{high.text, high.pos};
    }
    return label;
}

StFor Parser::parseStFor(SourcePos start) {
    StFor loop;
    const int line = current_.pos.line;
    try {
        const Token name = expectName("a loop variable after FOR");
        loop.variable = Reference{name.text, name.pos};
        expect(TokenKind::Assign, "ATP0231", "expected ':=' after the loop variable");
        loop.from = parseStExpression();
        expectWord("TO", "and the last value");
        loop.to = parseStExpression();
        if (acceptWord("BY")) loop.by = parseStExpression();
        expectWord("DO", "to start the loop");
    } catch (const SyntaxError&) {
        loop.from = nullptr;
        loop.to = nullptr;
        loop.by = nullptr;
        while (current_.pos.line == line && !atWord("DO") && !at(TokenKind::Semicolon) &&
               !atProgramWord()) {
            advance();
        }
        acceptWord("DO");
    }
    parseStNested(loop.statements);
    closeStBlock("FOR", start);
    return loop;
}

// ---------------------------------------------------------------------------
// Expressions

StExpressionPtr Parser::parseStExpression() {
    nestingDepth_ = 0;
    elementCount_ = 0;
    return parseStOperation(kLevelOr);
}

// Is the current token an operator? The lexer reads the "-1" of "A-1" as a number, so
// that is split here, where it can only be a subtraction.
bool Parser::atStOperator(std::string& op, int& level) {
    if (at(TokenKind::Number) && current_.valid && current_.text[0] == '-') {
        op = "-";
        level = kLevelSum;
        return true;
    }
    switch (current_.kind) {
        case TokenKind::Plus:
        case TokenKind::Minus:
            level = kLevelSum;
            break;
        case TokenKind::Star:
        case TokenKind::Slash:
            level = kLevelProduct;
            break;
        case TokenKind::Less:
        case TokenKind::LessEqual:
        case TokenKind::Greater:
        case TokenKind::GreaterEqual:
        case TokenKind::Equal:
        case TokenKind::NotEqual:
            level = kLevelCompare;
            break;
        case TokenKind::Identifier:
            if (atWord("MOD")) level = kLevelProduct;
            else if (atWord("AND")) level = kLevelAnd;
            else if (atWord("XOR")) level = kLevelXor;
            else if (atWord("OR")) level = kLevelOr;
            else return false;
            break;
        case TokenKind::Amp:
        case TokenKind::Pipe:
            fail(current_.pos, "ATP0204",
                 "'" + current_.text + "' is a ladder operator; Structured Text uses " +
                     (at(TokenKind::Amp) ? "AND" : "OR"));
        default:
            return false;
    }
    op = toUpper(current_.text);
    return true;
}

// Reads operators at this level of precedence or tighter.
StExpressionPtr Parser::parseStOperation(int lowestLevel) {
    StExpressionPtr soFar = parseStUnary();
    int chainLevel = 0;  // The level of the operation that soFar holds, if any.
    std::string op;
    int level = 0;
    while (atStOperator(op, level) && level >= lowestLevel) {
        const SourcePos pos = current_.pos;
        if (level == kLevelCompare && chainLevel == kLevelCompare) {
            fail(pos, "ATP0234", "comparisons cannot be chained; use parentheses or AND");
        }
        if (at(TokenKind::Number)) {
            current_.text.erase(0, 1);  // Take the '-' and leave the number.
            ++current_.pos.column;
        } else {
            advance();
        }
        if (op == "*" && at(TokenKind::Star)) {
            fail(pos, "ATP0234", "'**' is not supported; use EXPT(base, exponent)");
        }
        StExpressionPtr operand = parseStOperation(level + 1);
        if (chainLevel != level) {
            const SourcePos start = soFar->pos;
            StOperation operation;
            operation.first = std::move(soFar);
            soFar = makeExpression(start, std::move(operation));
            chainLevel = level;
        }
        std::get<StOperation>(soFar->node)
            .steps.push_back(StOperationStep{op, pos, std::move(operand)});
    }
    return soFar;
}

StExpressionPtr Parser::parseStUnary() {
    const SourcePos pos = current_.pos;
    if (accept(TokenKind::Minus)) {
        return makeExpression(pos, StNegation{StNegation::Kind::Minus, parseStPrimary()});
    }
    if (acceptWord("NOT")) {
        return makeExpression(pos, StNegation{StNegation::Kind::Not, parseStPrimary()});
    }
    return parseStPrimary();
}

StExpressionPtr Parser::parseStPrimary() {
    const Token token = current_;
    if (++elementCount_ > kMaxOperands) {
        fail(token.pos, "ATP0209",
             "expression has more than " + std::to_string(kMaxOperands) + " operands");
    }
    if (at(TokenKind::Bang)) {
        fail(token.pos, "ATP0204", "'!' is a ladder operator; Structured Text uses NOT");
    }
    if (accept(TokenKind::LParen)) {
        if (++nestingDepth_ > kMaxNesting) {
            fail(token.pos, "ATP0209",
                 "parentheses are nested more than " + std::to_string(kMaxNesting) + " deep");
        }
        StExpressionPtr group = parseStOperation(kLevelOr);
        expect(TokenKind::RParen, "ATP0210",
               "expected ')' to close the '(' at " + std::to_string(token.pos.line) + ":" +
                   std::to_string(token.pos.column));
        --nestingDepth_;
        return group;
    }
    if (!token.valid) throw SyntaxError{};  // The lexer already reported it.
    if (!at(TokenKind::Identifier)) {
        if (at(TokenKind::Number) || at(TokenKind::Time)) {
            return makeExpression(token.pos, parseValue());
        }
        fail(token.pos, "ATP0220", "expected a value, found " + describe(token));
    }

    advance();
    if (sameName(token.text, "TRUE")) {
        return makeExpression(token.pos, Value(BoolLiteral{true, token.pos}));
    }
    if (sameName(token.text, "FALSE")) {
        return makeExpression(token.pos, Value(BoolLiteral{false, token.pos}));
    }
    if (!accept(TokenKind::LParen)) {
        return makeExpression(token.pos, Value(finishReference(token)));
    }

    if (++nestingDepth_ > kMaxNesting) {
        fail(token.pos, "ATP0209",
             "calls are nested more than " + std::to_string(kMaxNesting) + " deep");
    }
    StFunctionCall call;
    call.name = toUpper(token.text);
    if (!accept(TokenKind::RParen)) {
        do {
            call.arguments.push_back(parseStOperation(kLevelOr));
        } while (accept(TokenKind::Comma));
        expect(TokenKind::RParen, "ATP0210", "expected ',' or ')' in the call of " + call.name);
    }
    --nestingDepth_;
    return makeExpression(token.pos, std::move(call));
}

}  // namespace atropos
