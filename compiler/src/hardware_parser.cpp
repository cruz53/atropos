#include "hardware_parser.h"

#include <utility>

#include "text.h"

namespace atropos {

HardwareParser::HardwareParser(std::string_view source, Diagnostics& diagnostics)
    : lexer_(source, diagnostics), diagnostics_(diagnostics) {
    current_ = lexer_.next();
}

void HardwareParser::advance() {
    previousEnd_ = current_.end;
    current_ = lexer_.next();
}

bool HardwareParser::atWord(std::string_view word) const { return sameName(current_.text, word); }

bool HardwareParser::atSection() const {
    if (at(TokenKind::EndOfFile)) return true;
    for (std::string_view word : {"TASK", "ETHERNET", "SERIAL", "MODULE", "DEVICE", "IO",
                                  "END_HARDWARE", "HARDWARE"}) {
        if (atWord(word)) return true;
    }
    return false;
}

bool HardwareParser::accept(TokenKind kind) {
    if (!at(kind)) return false;
    advance();
    return true;
}

bool HardwareParser::acceptWord(std::string_view word) {
    if (!atWord(word)) return false;
    advance();
    return true;
}

void HardwareParser::fail(const std::string& message) {
    diagnostics_.error(current_.pos, "ATP0701", message + ", found " + describe(current_));
    throw SyntaxError{};
}

Token HardwareParser::expect(TokenKind kind, const std::string& message) {
    if (!at(kind)) fail(message);
    Token token = current_;
    advance();
    return token;
}

void HardwareParser::expectWord(std::string_view word) {
    if (!acceptWord(word)) fail("expected " + std::string(word));
}

// A forgotten ';' at the end of a line is reported there, and nothing is skipped.
void HardwareParser::expectSemicolon() {
    if (accept(TokenKind::Semicolon)) return;
    diagnostics_.error(previousEnd_, "ATP0701", "expected ';' at the end");
    if (current_.pos.line == previousEnd_.line) throw SyntaxError{};
}

void HardwareParser::recover() {
    const int line = current_.pos.line;
    while (!at(TokenKind::EndOfFile)) {
        if (accept(TokenKind::Semicolon)) return;
        if (current_.pos.line > line &&
            (atSection() || toUpper(current_.text).compare(0, 4, "END_") == 0)) {
            return;
        }
        advance();
    }
}

Reference HardwareParser::parseReference(const std::string& what) {
    const Token first = expect(TokenKind::Identifier, "expected " + what);
    Reference reference{first.text, first.pos};
    while (accept(TokenKind::Dot)) {
        reference.name += "." + expect(TokenKind::Identifier, "expected a name after '.'").text;
    }
    return reference;
}

NumberLiteral HardwareParser::parseNumber(const std::string& what) {
    const Token token = expect(TokenKind::Number, "expected " + what);
    return {token.valid ? token.text : "0", token.pos};
}

Value HardwareParser::parseValue() {
    if (at(TokenKind::Number)) return parseNumber("a number");
    if (at(TokenKind::Time)) {
        const Token token = current_;
        advance();
        return TimeLiteral{token.text, token.nanoseconds, token.pos};
    }
    if (atWord("TRUE") || atWord("FALSE")) {
        const BoolLiteral literal{atWord("TRUE"), current_.pos};
        advance();
        return literal;
    }
    return parseReference("a value");
}

HardwareFile HardwareParser::parse() {
    HardwareFile file;
    file.pos = current_.pos;
    try {
        expectWord("HARDWARE");
        const Reference name = parseReference("a name for the hardware");
        file.name = name.name;
        file.pos = name.pos;
        expect(TokenKind::Colon, "expected ':' and the kind of controller");
        const Reference target = parseReference("the kind of controller");
        file.target = toUpper(target.name);
        file.targetPos = target.pos;
        accept(TokenKind::Semicolon);
    } catch (const SyntaxError&) {
        while (!atSection()) advance();
    }
    for (;;) {
        if (acceptWord("END_HARDWARE")) break;
        if (at(TokenKind::EndOfFile)) {
            diagnostics_.error(file.pos, "ATP0701", "HARDWARE has no matching END_HARDWARE");
            return file;
        }
        if (atWord("IO")) {
            file.io.push_back(parseIo());
        } else if (atSection() && !atWord("HARDWARE")) {
            file.sections.push_back(parseSection());
        } else {
            try {
                fail("expected TASK, ETHERNET, SERIAL, MODULE, DEVICE, IO, or END_HARDWARE");
            } catch (const SyntaxError&) {
                advance();
                while (!atSection()) advance();
            }
        }
    }
    if (!at(TokenKind::EndOfFile)) {
        diagnostics_.error(current_.pos, "ATP0701",
                           "a hardware file describes one controller; there is text after "
                           "END_HARDWARE");
    }
    return file;
}

HardwareSection HardwareParser::parseSection() {
    HardwareSection section;
    section.keyword = toUpper(current_.text);
    section.pos = current_.pos;
    const SourcePos start = current_.pos;
    const std::string closing = "END_" + section.keyword;
    advance();
    try {
        const Token name = expect(TokenKind::Identifier, "expected a name after " +
                                                             section.keyword);
        section.name = name.text;
        section.pos = name.pos;
        section.typePos = name.pos;
        if (section.keyword == "MODULE" || section.keyword == "DEVICE") {
            expect(TokenKind::Colon, "expected ':' and the kind of " +
                                         std::string(section.keyword == "MODULE" ? "module"
                                                                                  : "device"));
            const Token type = expect(TokenKind::Identifier, "expected a kind after ':'");
            section.type = toUpper(type.text);
            section.typePos = type.pos;
        }
        accept(TokenKind::Semicolon);
    } catch (const SyntaxError&) {
        recover();
    }
    while (!atWord(closing)) {
        // A setting can have the same name as a section, but then ':=' follows it. No
        // section word is one, so any of them means that the END_ word is missing.
        if (atSection()) {
            diagnostics_.error(start, "ATP0701", section.keyword + " has no matching " + closing);
            return section;
        }
        try {
            parseSectionLine(section);
        } catch (const SyntaxError&) {
            recover();
        }
    }
    advance();
    return section;
}

void HardwareParser::parseSectionLine(HardwareSection& section) {
    if (section.keyword == "TASK" && acceptWord("RUN")) {
        section.programs.push_back(parseReference("the name of a program"));
        expectSemicolon();
        return;
    }
    if (section.keyword == "DEVICE" && (atWord("IN") || atWord("OUT"))) {
        HardwarePoint point;
        point.isOutput = atWord("OUT");
        advance();
        const Token name = expect(TokenKind::Identifier, "expected a name");
        point.name = name.text;
        point.pos = name.pos;
        expect(TokenKind::Colon, "expected ':' and a type");
        const Token type = expect(TokenKind::Identifier, "expected a type");
        point.typeName = type.text;
        point.typePos = type.pos;
        expectWord("AT");
        const Token area = expect(TokenKind::Identifier, "expected where it is in the device");
        point.area = toUpper(area.text);
        point.areaPos = area.pos;
        point.address = parseNumber("an address");
        expectSemicolon();
        section.points.push_back(std::move(point));
        return;
    }
    HardwareSetting setting;
    const Token name = expect(TokenKind::Identifier, "expected a setting or END_" +
                                                         section.keyword);
    setting.name = toUpper(name.text);
    setting.pos = name.pos;
    expect(TokenKind::Assign, "expected ':=' after " + name.text);
    if (at(TokenKind::String)) {
        const bool isClosed = current_.valid;
        setting.value = TextLiteral{current_.text.substr(1, current_.text.size() - 2),
                                    current_.pos, isClosed};
        advance();
        if (!isClosed) {
            // It took the rest of the line with it, ';' included.
            section.settings.push_back(std::move(setting));
            return;
        }
    } else {
        setting.value = parseValue();
    }
    section.settings.push_back(std::move(setting));
    expectSemicolon();
}

HardwareIo HardwareParser::parseIo() {
    HardwareIo io;
    const SourcePos start = current_.pos;
    io.program.pos = start;
    advance();
    try {
        io.program = parseReference("the name of a program after IO");
        accept(TokenKind::Semicolon);
    } catch (const SyntaxError&) {
        recover();
    }
    while (!atWord("END_IO")) {
        if (atSection()) {
            diagnostics_.error(start, "ATP0701", "IO has no matching END_IO");
            return io;
        }
        try {
            io.links.push_back(parseLink());
        } catch (const SyntaxError&) {
            recover();
        }
    }
    advance();
    return io;
}

HardwareLink HardwareParser::parseLink() {
    HardwareLink link;
    link.variable = parseReference("a variable or END_IO");
    if (accept(TokenKind::Arrow)) {
        link.isOutput = true;
    } else if (at(TokenKind::Less)) {
        advance();
        // The lexer has no '<-', because in Structured Text A<-1 is a comparison.
        if (!accept(TokenKind::Minus)) fail("expected '<-' or '->'");
    } else {
        fail("expected '<-' for an input or '->' for an output");
    }
    link.isInverted = accept(TokenKind::Bang);
    link.channel = parseReference("a channel, such as Local.I1");
    if (at(TokenKind::Identifier) && atWord("SCALE")) {
        HardwareScale scale;
        scale.pos = current_.pos;
        advance();
        const auto range = [this](NumberLiteral& low, NumberLiteral& high) {
            low = parseNumber("a range, such as 0.0..10.0");
            expect(TokenKind::DotDot, "expected '..'");
            high = parseNumber("the end of the range");
        };
        range(scale.fromLow, scale.fromHigh);
        expectWord("TO");
        range(scale.toLow, scale.toHigh);
        link.scale = scale;
    }
    if (acceptWord("ELSE")) link.fallback = parseValue();
    expectSemicolon();
    return link;
}

}  // namespace atropos
