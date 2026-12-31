#include "lexer.h"

#include <limits>
#include <map>

#include "text.h"

namespace atropos {

namespace {

// These replace the <cctype> functions, whose results depend on the locale.
bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isLetter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool isWordStart(char c) { return isLetter(c) || c == '_'; }
bool isWordPart(char c) { return isWordStart(c) || isDigit(c); }

// UTF-8 characters after the first byte look like 10xxxxxx.
bool isUtf8Continuation(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

const std::map<std::string, TokenKind>& keywords() {
    static const std::map<std::string, TokenKind> table = {
        {"PROGRAM", TokenKind::KwProgram}, {"END_PROGRAM", TokenKind::KwEndProgram},
        {"LADDER", TokenKind::KwLadder},   {"END_LADDER", TokenKind::KwEndLadder},
        {"RUNG", TokenKind::KwRung},       {"VAR", TokenKind::KwVar},
        {"END_VAR", TokenKind::KwEndVar},
    };
    return table;
}

struct TimeUnit {
    std::string_view name;
    std::int64_t nanoseconds;
};

// Largest first: a literal must list its units in this order.
constexpr TimeUnit kTimeUnits[] = {
    {"d", 86'400'000'000'000}, {"h", 3'600'000'000'000}, {"m", 60'000'000'000},
    {"s", 1'000'000'000},      {"ms", 1'000'000},        {"us", 1'000},
    {"ns", 1},
};
constexpr int kTimeUnitCount = 7;

// Parses the part after "T#", such as "1m30s" or "1.5s".
// Returns false if it is malformed or does not fit in 64 bits.
bool parseDuration(std::string_view text, std::int64_t& result) {
    constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
    std::int64_t total = 0;
    int previousUnit = -1;
    std::size_t i = 0;
    if (text.empty()) return false;

    while (i < text.size()) {
        std::int64_t whole = 0;
        if (!isDigit(text[i])) return false;
        while (i < text.size() && isDigit(text[i])) {
            const int digit = text[i++] - '0';
            if (whole > (kMax - digit) / 10) return false;
            whole = whole * 10 + digit;
        }

        std::string_view fraction;
        if (i < text.size() && text[i] == '.') {
            const std::size_t start = ++i;
            while (i < text.size() && isDigit(text[i])) ++i;
            fraction = text.substr(start, i - start);
            if (fraction.empty()) return false;
        }

        const std::size_t unitStart = i;
        while (i < text.size() && isLetter(text[i])) ++i;
        const std::string_view unitName = text.substr(unitStart, i - unitStart);
        int unit = 0;
        while (unit < kTimeUnitCount && !sameName(kTimeUnits[unit].name, unitName)) ++unit;
        if (unit == kTimeUnitCount) return false;  // Unknown or missing unit.
        if (unit <= previousUnit) return false;    // Repeated or out of order.
        previousUnit = unit;

        const std::int64_t scale = kTimeUnits[unit].nanoseconds;
        if (whole > (kMax - total) / scale) return false;
        total += whole * scale;

        if (!fraction.empty()) {
            if (i != text.size()) return false;  // Only the last unit may have one.
            std::int64_t digitValue = scale;
            for (char c : fraction) {
                const int digit = c - '0';
                // Finer than one nanosecond cannot be represented exactly.
                if (digitValue % 10 != 0) {
                    if (digit != 0) return false;
                    continue;
                }
                digitValue /= 10;
                if (digit * digitValue > kMax - total) return false;
                total += digit * digitValue;
            }
        }
    }
    result = total;
    return true;
}

}  // namespace

std::string describe(const Token& token) {
    if (token.kind == TokenKind::EndOfFile) return "end of file";
    if (token.kind == TokenKind::String) return token.text;  // It has quotes already.
    return "'" + token.text + "'";
}

Lexer::Lexer(std::string_view source, Diagnostics& diagnostics)
    : source_(source), diagnostics_(diagnostics) {
    // Some Windows editors put a UTF-8 byte order mark at the start of a file.
    if (source_.substr(0, 3) == "\xEF\xBB\xBF") offset_ = 3;
}

char Lexer::peek(std::size_t ahead) const {
    return offset_ + ahead < source_.size() ? source_[offset_ + ahead] : '\0';
}

void Lexer::advance() {
    if (atEnd()) return;
    const char c = source_[offset_++];
    if (c == '\n') {
        ++pos_.line;
        pos_.column = 1;
    } else if (!isUtf8Continuation(c)) {
        ++pos_.column;
    }
}

bool Lexer::skipComment() {
    if (peek() == '/' && peek(1) == '/') {
        while (!atEnd() && peek() != '\n') advance();
        return true;
    }
    if (peek() == '(' && peek(1) == '*') {
        const SourcePos start = pos_;
        advance();
        advance();
        while (!atEnd() && !(peek() == '*' && peek(1) == ')')) advance();
        if (atEnd()) {
            diagnostics_.error(start, "ATP0102", "comment is never closed; expected '*)'");
        }
        advance();
        advance();
        return true;
    }
    return false;
}

void Lexer::skipSpaceAndComments() {
    while (!atEnd()) {
        const char c = peek();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance();
        } else if (!skipComment()) {
            return;
        }
    }
}

std::string Lexer::takeWord() {
    std::string word;
    while (isWordPart(peek())) {
        word += peek();
        advance();
    }
    return word;
}

void Lexer::lexNumber(Token& token) {
    token.kind = TokenKind::Number;
    auto take = [&] {
        token.text += peek();
        advance();
    };
    if (peek() == '-') take();
    while (isDigit(peek())) take();
    if (peek() == '.' && isDigit(peek(1))) {
        take();
        while (isDigit(peek())) take();
    }
    if (peek() == 'e' || peek() == 'E') {
        const std::size_t sign = (peek(1) == '+' || peek(1) == '-') ? 1 : 0;
        if (isDigit(peek(1 + sign))) {
            for (std::size_t i = 0; i < 1 + sign; ++i) take();
            while (isDigit(peek())) take();
        }
    }
    if (isWordPart(peek())) {
        // For example "3s" or "2ndPump": report it once, as a whole.
        while (isWordPart(peek())) take();
        token.valid = false;
        diagnostics_.error(token.pos, "ATP0104",
                           "'" + token.text +
                               "' is not a valid number; names cannot start with a digit, and "
                               "times are written like T#3s");
    }
}

void Lexer::lexTime(Token& token) {
    token.kind = TokenKind::Time;
    auto take = [&] {
        token.text += peek();
        advance();
    };
    take();  // T
    take();  // #
    while (isWordPart(peek()) || (peek() == '.' && isDigit(peek(1)))) take();
    if (!parseDuration(std::string_view(token.text).substr(2), token.nanoseconds)) {
        token.valid = false;
        diagnostics_.error(token.pos, "ATP0103",
                           "'" + token.text +
                               "' is not a valid time; write units largest first, like T#1m30s, "
                               "T#500ms, or T#1.5s");
    }
}

void Lexer::lexString(Token& token) {
    token.kind = TokenKind::String;
    do {
        token.text += peek();
        advance();
    } while (!atEnd() && peek() != '\'' && peek() != '\n' && peek() != '\r');
    if (peek() == '\'') {
        token.text += peek();
        advance();
        return;
    }
    token.valid = false;
    token.text += '\'';
    diagnostics_.error(token.pos, "ATP0105", "text is never closed; expected \"'\"");
}

Token Lexer::next() {
    for (;;) {
        skipSpaceAndComments();
        Token token;
        token.pos = pos_;
        if (atEnd()) {
            token.end = pos_;
            return token;
        }

        const char c = peek();
        if ((c == 'T' || c == 't') && peek(1) == '#') {
            lexTime(token);
        } else if (c == '\'') {
            lexString(token);
        } else if (isWordStart(c)) {
            token.text = takeWord();
            const auto keyword = keywords().find(toUpper(token.text));
            token.kind = keyword != keywords().end() ? keyword->second : TokenKind::Identifier;
        } else if (isDigit(c) || (c == '-' && isDigit(peek(1)))) {
            lexNumber(token);
        } else {
            auto symbol = [&](TokenKind kind, int length) {
                token.kind = kind;
                for (int i = 0; i < length; ++i) {
                    token.text += peek();
                    advance();
                }
            };
            if (c == '-' && peek(1) == '>') symbol(TokenKind::Arrow, 2);
            else if (c == ':' && peek(1) == '=') symbol(TokenKind::Assign, 2);
            else if (c == ':') symbol(TokenKind::Colon, 1);
            else if (c == ';') symbol(TokenKind::Semicolon, 1);
            else if (c == ',') symbol(TokenKind::Comma, 1);
            else if (c == '.' && peek(1) == '.') symbol(TokenKind::DotDot, 2);
            else if (c == '.') symbol(TokenKind::Dot, 1);
            else if (c == '&') symbol(TokenKind::Amp, 1);
            else if (c == '|') symbol(TokenKind::Pipe, 1);
            else if (c == '!') symbol(TokenKind::Bang, 1);
            else if (c == '(') symbol(TokenKind::LParen, 1);
            else if (c == ')') symbol(TokenKind::RParen, 1);
            else if (c == '+') symbol(TokenKind::Plus, 1);
            else if (c == '-') symbol(TokenKind::Minus, 1);
            else if (c == '*') symbol(TokenKind::Star, 1);
            else if (c == '/') symbol(TokenKind::Slash, 1);
            else if (c == '<' && peek(1) == '=') symbol(TokenKind::LessEqual, 2);
            else if (c == '<' && peek(1) == '>') symbol(TokenKind::NotEqual, 2);
            else if (c == '<') symbol(TokenKind::Less, 1);
            else if (c == '>' && peek(1) == '=') symbol(TokenKind::GreaterEqual, 2);
            else if (c == '>') symbol(TokenKind::Greater, 1);
            else if (c == '=') symbol(TokenKind::Equal, 1);
            else {
                // Take the whole character, which may be several bytes of UTF-8.
                std::string character(1, c);
                advance();
                while (!atEnd() && isUtf8Continuation(peek())) {
                    character += peek();
                    advance();
                }
                const bool printable = static_cast<unsigned char>(c) >= 0x20 && c != 0x7F;
                diagnostics_.error(token.pos, "ATP0101",
                                   printable ? "unexpected character '" + character + "'"
                                             : "unexpected control character");
                continue;
            }
        }
        token.end = pos_;
        return token;
    }
}

}  // namespace atropos
