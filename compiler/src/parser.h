// Parser: turns tokens into a syntax tree.
//
// parser.cpp has what all languages share, and ladder. The other languages are in
// parser_st.cpp, parser_fbd.cpp, and parser_sfc.cpp. Each follows the draft grammar
// near the end of its specification.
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

    enum class Language { Ladder, StructuredText, FunctionBlockDiagram, SequentialFunctionChart };

    // Token handling
    void advance();
    bool at(TokenKind kind) const { return current_.kind == kind; }
    // At this word, ignoring case. Works for reserved and ordinary words.
    bool atWord(std::string_view word) const;
    bool atEndWord() const;       // At a word that closes something, such as END_IF.
    bool atProgramWord() const;   // At a word that cannot appear inside a body.
    bool acceptWord(std::string_view word);
    void expectWord(std::string_view word, const std::string& context);
    bool accept(TokenKind kind);
    Token expect(TokenKind kind, const std::string& id, const std::string& message);
    void expectSemicolon(const std::string& after);
    [[noreturn]] void fail(SourcePos pos, const std::string& id, const std::string& message);

    // Program structure
    Program parseProgram();
    void parseVarBlock(std::vector<Declaration>& declarations);
    Declaration parseDeclaration();
    void recoverInProgram();
    // Reads the language word and the name that start a body.
    void parseBodyHeader(std::string& name, SourcePos& pos);
    // Reads the closing word, or reports that the construct at 'start' has none.
    void expectClosing(const std::string& word, const std::string& what, SourcePos start);
    void recoverToSemicolon();

    // Ladder
    LadderBody parseLadderBody();
    void parseRungs(std::vector<Rung>& rungs, std::string_view closing);
    void parseRung(Rung& rung);
    std::unique_ptr<Expression> parseContactExpression();  // A whole one, from the start.
    std::unique_ptr<Expression> parseExpression();
    std::unique_ptr<Expression> parseTerm();
    std::unique_ptr<Expression> parseContactOrElement();
    std::unique_ptr<Expression> parseNegatedContact();
    Target parseTarget();
    FunctionBlockCall parseFunctionBlockCall(const Token& instance);
    MoveAction parseMove(const Token& name);
    Comparison parseComparison(const Token& name);
    Value parseValue();

    // Structured Text
    StBody parseStBody();
    void parseStStatements(StStatements& statements);
    std::unique_ptr<StStatement> parseStStatement();
    void parseStNested(StStatements& statements);
    void closeStBlock(const std::string& what, SourcePos start);
    StExpressionPtr parseStHeader(std::string_view closing);  // Up to THEN, OF, or DO.
    StIf parseStIf(SourcePos start);
    StCase parseStCase(SourcePos start);
    StCase::Label parseStLabel();
    StFor parseStFor(SourcePos start);
    StExpressionPtr parseStExpression();
    StExpressionPtr parseStOperation(int lowestLevel);
    StExpressionPtr parseStUnary();
    StExpressionPtr parseStPrimary();
    bool atStOperator(std::string& op, int& level);

    // Function Block Diagram
    FbdBody parseFbdBody();
    void parseFbdNetworks(std::vector<FbdNetwork>& networks, std::string_view closing);
    FbdStatement parseFbdStatement();
    FbdFunction parseFbdFunction(const Token& name);
    FbdBlock parseFbdBlock(const Token& instance);
    FbdInput parseFbdInput();
    void parseFbdTargets(FbdOutput& output);

    // Sequential Function Chart
    SfcBody parseSfcBody();
    void parseSfcStep(SfcStep& step);
    SfcTransition parseSfcTransition();
    std::vector<Reference> parseSfcStepList();
    SfcAction parseSfcAction();
    bool parseCoilQualifier(Coil& coil);

    // Names
    Token expectName(const std::string& what);
    void rejectReservedName(const Token& name);
    Reference finishReference(const Token& first);

    Lexer lexer_;
    Diagnostics& diagnostics_;
    Token current_;
    SourcePos previousEnd_;   // Where the last consumed token ended.
    Language language_ = Language::Ladder;  // Decides the wording of some messages.
    int nestingDepth_ = 0;    // Open parentheses in the current rung or expression.
    int elementCount_ = 0;    // Elements in the current rung or expression.
    int blockDepth_ = 0;      // Structured Text statements inside one another.
};

}  // namespace atropos
