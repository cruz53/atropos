// Lexer: turns source text into tokens (spec/language.md section 3.4).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "diagnostic.h"

namespace atropos {

enum class TokenKind {
    EndOfFile,
    Identifier,
    Number,
    Time,
    String,  // 'text', on one line. The quotes are part of the token.
    // Keywords
    KwProgram,
    KwEndProgram,
    KwLadder,
    KwEndLadder,
    KwRung,
    KwVar,
    KwEndVar,
    // Symbols
    Arrow,      // ->
    Assign,     // :=
    Colon,      // :
    Semicolon,  // ;
    Comma,      // ,
    Dot,        // .
    Amp,        // &
    Pipe,       // |
    Bang,       // !
    LParen,     // (
    RParen,     // )
    // Structured Text only
    DotDot,        // ..
    Plus,          // +
    Minus,         // -
    Star,          // *
    Slash,         // /
    Less,          // <
    LessEqual,     // <=
    Greater,       // >
    GreaterEqual,  // >=
    Equal,         // =
    NotEqual,      // <>
};

struct Token {
    TokenKind kind = TokenKind::EndOfFile;
    std::string text;  // Exactly as written in the source.
    SourcePos pos;     // First character.
    SourcePos end;     // Just past the last character.
    std::int64_t nanoseconds = 0;  // Value of a Time token.
    bool valid = true;  // False for a malformed literal, already reported.
};

// How to describe a token in a message, e.g. "';'" or "'Motor'".
std::string describe(const Token& token);

class Lexer {
public:
    // The source text must outlive the lexer.
    Lexer(std::string_view source, Diagnostics& diagnostics);

    Token next();

private:
    bool atEnd() const { return offset_ >= source_.size(); }
    char peek(std::size_t ahead = 0) const;
    void advance();

    bool skipComment();  // True if a comment was skipped.
    void skipSpaceAndComments();
    std::string takeWord();
    void lexNumber(Token& token);
    void lexTime(Token& token);
    void lexString(Token& token);

    std::string_view source_;
    Diagnostics& diagnostics_;
    std::size_t offset_ = 0;
    SourcePos pos_;
};

}  // namespace atropos
