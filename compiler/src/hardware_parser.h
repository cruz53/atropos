// Turns the text of a hardware file into a tree. Used only by hardware.cpp.
#pragma once

#include <string>
#include <string_view>

#include "hardware.h"
#include "lexer.h"

namespace atropos {

class HardwareParser {
public:
    HardwareParser(std::string_view source, Diagnostics& diagnostics);
    HardwareFile parse();

private:
    struct SyntaxError {};  // Thrown after an error has been reported.

    void advance();
    bool at(TokenKind kind) const { return current_.kind == kind; }
    bool atWord(std::string_view word) const;
    bool atSection() const;  // At a word that starts a section, or ends the file.
    bool accept(TokenKind kind);
    bool acceptWord(std::string_view word);
    [[noreturn]] void fail(const std::string& message);
    Token expect(TokenKind kind, const std::string& message);
    void expectWord(std::string_view word);
    void expectSemicolon();
    void recover();  // To the next line of a section, or the next section.

    Reference parseReference(const std::string& what);
    NumberLiteral parseNumber(const std::string& what);
    Value parseValue();
    HardwareSection parseSection();
    void parseSectionLine(HardwareSection& section);
    HardwareIo parseIo();
    HardwareLink parseLink();

    Lexer lexer_;
    Diagnostics& diagnostics_;
    Token current_;
    SourcePos previousEnd_;
};

}  // namespace atropos
