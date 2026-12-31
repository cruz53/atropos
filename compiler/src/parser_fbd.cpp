// Function Block Diagram (spec/function-block-diagram.md section 6).
#include <utility>

#include "parser.h"
#include "text.h"

namespace atropos {

FbdBody Parser::parseFbdBody() {
    FbdBody body;
    language_ = Language::FunctionBlockDiagram;
    const SourcePos start = current_.pos;
    parseBodyHeader(body.name, body.pos);
    parseFbdNetworks(body.networks, "END_FBD");
    expectClosing("END_FBD", "FBD", start);
    return body;
}

void Parser::parseFbdNetworks(std::vector<FbdNetwork>& networks, std::string_view closing) {
    while (!atWord(closing) && !atProgramWord()) {
        if (!atWord("NETWORK")) {
            diagnostics_.error(current_.pos, "ATP0202",
                               "expected NETWORK or " + std::string(closing) + ", found " +
                                   describe(current_));
            advance();
            recoverToSemicolon();
            continue;
        }
        advance();
        FbdNetwork network;
        try {
            const Token name = expectName("a network name");
            network.name = name.text;
            network.pos = name.pos;
        } catch (const SyntaxError&) {
            network.pos = previousEnd_;
            network.damaged = true;
        }
        while (!atWord(closing) && !atWord("NETWORK") && !atProgramWord() && !atEndWord()) {
            const SourcePos start = current_.pos;
            try {
                FbdStatement statement = parseFbdStatement();
                statement.pos = start;
                statement.end = previousEnd_;
                network.statements.push_back(std::move(statement));
            } catch (const SyntaxError&) {
                network.damaged = true;
                recoverToSemicolon();
            }
        }
        network.end = previousEnd_;
        if (network.statements.empty() && !network.damaged) {
            diagnostics_.error(network.pos, "ATP0240",
                               "network '" + network.name + "' has nothing in it");
        }
        networks.push_back(std::move(network));
    }
}

// Each statement is one box, or a plain connection.
FbdStatement Parser::parseFbdStatement() {
    FbdStatement statement;

    if (at(TokenKind::Identifier)) {
        const Token first = current_;
        advance();
        if (sameName(first.text, "WIRE") && at(TokenKind::Identifier)) {
            FbdWire wire;
            wire.name = expectName("a wire name").text;
            expect(TokenKind::Assign, "ATP0218", "expected ':=' after the wire name");
            const Token function =
                expect(TokenKind::Identifier, "ATP0241", "expected a function such as AND(...)");
            if (!at(TokenKind::LParen)) {
                fail(function.pos, "ATP0241",
                     "a wire carries the result of a function; use '" + function.text +
                         "' directly instead");
            }
            wire.function = parseFbdFunction(function);
            statement.node = std::move(wire);
            expectSemicolon("the wire");
            return statement;
        }
        if (at(TokenKind::Colon)) {
            FbdBlock block = parseFbdBlock(first);
            if (at(TokenKind::Arrow)) {
                fail(current_.pos, "ATP0242",
                     "connect an output of the block on its own line, such as " + block.instance +
                         ".Q -> Variable;");
            }
            statement.node = std::move(block);
            expectSemicolon("the block");
            return statement;
        }
        FbdOutput output;
        if (at(TokenKind::LParen)) {
            output.source = parseFbdFunction(first);
        } else if (sameName(first.text, "TRUE") || sameName(first.text, "FALSE")) {
            output.source =
                FbdInput{false, Value(BoolLiteral{sameName(first.text, "TRUE"), first.pos})};
        } else {
            Reference reference = finishReference(first);
            if (at(TokenKind::Assign)) {
                fail(current_.pos, "ATP0242",
                     "use '-> " + reference.name + "' to drive a variable, or WIRE " +
                         reference.name + " := ... to name a new wire");
            }
            output.source = FbdInput{false, Value(std::move(reference))};
        }
        parseFbdTargets(output);
        statement.node = std::move(output);
        return statement;
    }

    FbdOutput output;
    output.source = parseFbdInput();
    parseFbdTargets(output);
    statement.node = std::move(output);
    return statement;
}

void Parser::parseFbdTargets(FbdOutput& output) {
    if (!at(TokenKind::Arrow)) {
        fail(current_.pos, "ATP0242",
             std::holds_alternative<FbdFunction>(output.source)
                 ? "the result is not used; add '-> Variable', or name it with WIRE"
                 : "expected '->' and a variable, found " + describe(current_));
    }
    while (accept(TokenKind::Arrow)) {
        const Token name =
            expect(TokenKind::Identifier, "ATP0215", "expected a variable after '->'");
        output.targets.push_back(finishReference(name));
        if (at(TokenKind::LParen)) {
            fail(current_.pos, "ATP0242",
                 "(S) and (R) are ladder coils; in FBD use an SR or RS block");
        }
    }
    expectSemicolon("the connection");
}

FbdFunction Parser::parseFbdFunction(const Token& name) {
    FbdFunction function;
    function.name = toUpper(name.text);
    function.pos = name.pos;
    expect(TokenKind::LParen, "ATP0217", "expected '(' after " + function.name);
    if (accept(TokenKind::RParen)) return function;
    do {
        function.inputs.push_back(parseFbdInput());
    } while (accept(TokenKind::Comma));
    expect(TokenKind::RParen, "ATP0210", "expected ',' or ')' in the inputs of " + function.name);
    return function;
}

FbdBlock Parser::parseFbdBlock(const Token& instance) {
    rejectReservedName(instance);
    advance();  // :
    FbdBlock block;
    block.instance = instance.text;
    const Token type =
        expect(TokenKind::Identifier, "ATP0201", "expected a function block type after ':'");
    block.type = toUpper(type.text);
    block.typePos = type.pos;
    expect(TokenKind::LParen, "ATP0217", "expected '(' after " + block.type);
    if (accept(TokenKind::RParen)) return block;
    do {
        const Token name =
            expect(TokenKind::Identifier, "ATP0201", "expected an input name such as IN");
        expect(TokenKind::Assign, "ATP0218", "expected ':=' after input '" + name.text + "'");
        block.pins.push_back(FbdPin{toUpper(name.text), name.pos, parseFbdInput()});
    } while (accept(TokenKind::Comma));
    expect(TokenKind::RParen, "ATP0210", "expected ',' or ')' in the inputs of " + block.type);
    return block;
}

FbdInput Parser::parseFbdInput() {
    FbdInput input;
    input.inverted = accept(TokenKind::Bang);
    const Token first = current_;
    if (!at(TokenKind::Identifier)) {
        input.value = parseValue();
        return input;
    }
    advance();
    if (at(TokenKind::LParen)) {
        fail(first.pos, "ATP0243",
             "one box per line: give this " + toUpper(first.text) +
                 " its own line, WIRE name := " + toUpper(first.text) +
                 "(...);, and use the name here");
    }
    if (sameName(first.text, "TRUE")) input.value = BoolLiteral{true, first.pos};
    else if (sameName(first.text, "FALSE")) input.value = BoolLiteral{false, first.pos};
    else input.value = finishReference(first);
    return input;
}

}  // namespace atropos
