// Sequential Function Chart (spec/sequential-function-chart.md section 10).
#include <utility>

#include "parser.h"
#include "text.h"

namespace atropos {

SfcBody Parser::parseSfcBody() {
    SfcBody body;
    // Conditions are ladder contact expressions, and so are their messages.
    language_ = Language::Ladder;
    const SourcePos start = current_.pos;
    parseBodyHeader(body.name, body.pos);
    for (const auto& [word, condition] : {std::pair{"RESET", &body.reset},
                                          std::pair{"CLEAR", &body.clear},
                                          std::pair{"HOLD", &body.hold}}) {
        if (!acceptWord(word)) continue;
        try {
            expectWord("WHEN", std::string("after ") + word);
            *condition = parseContactExpression();
        } catch (const SyntaxError&) {
            const int line = previousEnd_.line;
            while (current_.pos.line == line && !atProgramWord() && !atEndWord()) advance();
        }
    }

    while (!atWord("END_SFC") && !atProgramWord()) {
        language_ = Language::Ladder;
        if (acceptWord("STEP")) {
            SfcStep step;
            parseSfcStep(step);
            if (!step.name.empty()) body.steps.push_back(std::move(step));
        } else if (acceptWord("TRANSITION")) {
            try {
                body.transitions.push_back(parseSfcTransition());
            } catch (const SyntaxError&) {
                recoverToSemicolon();
            }
        } else if (acceptWord("ACTION")) {
            try {
                body.actions.push_back(parseSfcAction());
            } catch (const SyntaxError&) {
                while (!atWord("END_ACTION") && !atWord("END_SFC") && !atProgramWord()) advance();
                acceptWord("END_ACTION");
            }
        } else {
            diagnostics_.error(current_.pos, "ATP0202",
                               "expected STEP, TRANSITION, ACTION, or END_SFC, found " +
                                   describe(current_));
            advance();
            recoverToSemicolon();
        }
    }
    expectClosing("END_SFC", "SFC", start);
    return body;
}

void Parser::parseSfcStep(SfcStep& step) {
    const SourcePos start = previousEnd_;
    step.pos = current_.pos;
    try {
        const Token name = expectName("a step name");
        step.name = name.text;
    } catch (const SyntaxError&) {
        // Go on, to read the rest of the step.
    }
    step.initial = acceptWord("INITIAL");
    accept(TokenKind::Semicolon);

    while (!atEndWord() && !atProgramWord() && !atWord("STEP") && !atWord("TRANSITION") &&
           !atWord("ACTION")) {
        try {
            if (accept(TokenKind::Arrow)) {
                const Token name =
                    expect(TokenKind::Identifier, "ATP0215", "expected a variable after '->'");
                Coil coil;
                coil.variable = finishReference(name);
                if (!parseCoilQualifier(coil)) {
                    fail(name.pos, "ATP0216",
                         "a step output can only be followed by (S) to set or (R) to reset; for "
                         "delays, use the step time, such as GE(" +
                             (step.name.empty() ? "Step" : step.name) + ".T, T#5s)");
                }
                step.items.emplace_back(std::move(coil));
                expectSemicolon("the output");
            } else if (acceptWord("DO")) {
                const Token name = expectName("the name of an action after DO");
                SfcRun run;
                run.action = Reference{name.text, name.pos};
                if (accept(TokenKind::LParen)) {
                    if (acceptWord("ENTRY")) run.when = SfcRun::When::Entry;
                    else if (acceptWord("EXIT")) run.when = SfcRun::When::Exit;
                    else fail(current_.pos, "ATP0250", "expected ENTRY or EXIT");
                    expect(TokenKind::RParen, "ATP0210", "expected ')'");
                }
                step.items.emplace_back(std::move(run));
                expectSemicolon("DO " + name.text);
            } else {
                const Token unexpected = current_;
                advance();
                fail(unexpected.pos, "ATP0250",
                     "a step contains '-> Variable;' and 'DO Action;', found " +
                         describe(unexpected));
            }
        } catch (const SyntaxError&) {
            recoverToSemicolon();
        }
    }
    expectClosing("END_STEP", "STEP" + (step.name.empty() ? "" : " " + step.name), start);
    step.end = previousEnd_;
}

SfcTransition Parser::parseSfcTransition() {
    SfcTransition transition;
    const Token name = expectName("a transition name");
    transition.name = name.text;
    transition.pos = name.pos;
    expectWord("FROM", "and a step");
    transition.from = parseSfcStepList();
    expectWord("TO", "and a step");
    transition.to = parseSfcStepList();
    expectWord("WHEN", "and a condition");
    transition.condition = parseContactExpression();
    expectSemicolon("transition '" + transition.name + "'");
    transition.end = previousEnd_;
    return transition;
}

// One step, or several in parentheses.
std::vector<Reference> Parser::parseSfcStepList() {
    std::vector<Reference> steps;
    const bool isList = accept(TokenKind::LParen);
    do {
        const Token name = expectName("a step name");
        steps.push_back(Reference{name.text, name.pos});
    } while (isList && accept(TokenKind::Comma));
    if (isList) expect(TokenKind::RParen, "ATP0210", "expected ',' or ')' in the list of steps");
    return steps;
}

SfcAction Parser::parseSfcAction() {
    SfcAction action;
    const SourcePos start = previousEnd_;
    const Token name = expectName("an action name");
    action.name = name.text;
    action.pos = name.pos;
    expect(TokenKind::Colon, "ATP0251", "expected ':' and a language after the action name");
    if (acceptWord("ST")) {
        language_ = Language::StructuredText;
        StBody logic;
        parseStStatements(logic.statements);
        action.logic = std::move(logic);
    } else if (acceptWord("LADDER")) {
        LadderBody logic;
        parseRungs(logic.rungs, "END_ACTION");
        action.logic = std::move(logic);
    } else if (acceptWord("FBD")) {
        language_ = Language::FunctionBlockDiagram;
        FbdBody logic;
        parseFbdNetworks(logic.networks, "END_ACTION");
        action.logic = std::move(logic);
    } else {
        fail(current_.pos, "ATP0251",
             "expected ST, LADDER, or FBD after ':', found " + describe(current_));
    }
    while (!atWord("END_ACTION") && !atWord("END_SFC") && !atProgramWord()) {
        diagnostics_.error(current_.pos, "ATP0202",
                           "expected END_ACTION, found " + describe(current_));
        while (!atWord("END_ACTION") && !atWord("END_SFC") && !atProgramWord()) advance();
    }
    expectClosing("END_ACTION", "ACTION " + action.name, start);
    return action;
}

}  // namespace atropos
