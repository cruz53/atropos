// Parser: turns tokens into a syntax tree (spec/ladder.md section 6).
#pragma once

#include <string_view>
#include <vector>

#include "ast.h"
#include "diagnostic.h"
#include "lexer.h"

namespace atropos {

class Parser {
public:
    // The source text must outlive the parser.
    Parser(std::string_view source, Diagnostics& diagnostics);

    // Always returns a tree. If there were errors, it holds the parts that parsed.
    SourceFile parseFile();

private:
    // Thrown after a syntax error has been reported. Caught where parsing can
    // safely pick up again, so one mistake does not hide the rest.
    struct SyntaxError {};

    // Token handling
    void advance();
    bool at(TokenKind kind) const { return current_.kind == kind; }
    bool atWord(std::string_view word) const;
    bool accept(TokenKind kind);
    Token expect(TokenKind kind, const std::string& id, const std::string& message);
    void expectSemicolon(const std::string& after);
    [[noreturn]] void fail(SourcePos pos, const std::string& id, const std::string& message);

    // Program structure
    Program parseProgram();
    void parseVarBlock(std::vector<Declaration>& declarations);
    Declaration parseDeclaration();
    LadderBody parseLadderBody();
    void skipUnsupportedBody();
    void recoverInProgram();
    void recoverToSemicolon();

    // Rungs
    void parseRung(Rung& rung);
    std::unique_ptr<Expression> parseExpression();
    std::unique_ptr<Expression> parseTerm();
    std::unique_ptr<Expression> parseContactOrElement();
    std::unique_ptr<Expression> parseNegatedContact();
    Target parseTarget();
    FunctionBlockCall parseFunctionBlockCall(const Token& instance);
    MoveAction parseMove(const Token& name);
    Comparison parseComparison(const Token& name);
    Value parseValue();

    // Names
    Token expectName(const std::string& what);
    void rejectReservedName(const Token& name);
    Reference finishReference(const Token& first);

    Lexer lexer_;
    Diagnostics& diagnostics_;
    Token current_;
    SourcePos previousEnd_;   // Where the last consumed token ended.
    int nestingDepth_ = 0;    // Open parentheses in the current rung.
    int elementCount_ = 0;    // Elements in the current rung.
};

}  // namespace atropos
