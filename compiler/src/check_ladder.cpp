// Ladder Diagram checks (spec/ladder.md section 4).
#include <set>

#include "semantics.h"

namespace atropos {

namespace {

class LadderChecker {
public:
    explicit LadderChecker(Semantics& semantics)
        : semantics_(semantics), diagnostics_(semantics.diagnostics) {}

    void check(const Rung& rung) {
        checkExpression(*rung.condition, true);
        for (const Target& target : rung.targets) {
            if (const auto* coil = std::get_if<Coil>(&target)) checkCoil(*coil);
            if (const auto* move = std::get_if<MoveAction>(&target)) checkMove(*move);
            if (const auto* call = std::get_if<FunctionBlockCall>(&target)) checkCall(*call);
        }
    }

    // onLeftRail: is this position's power input the left rail itself?
    // Follows the position rules in spec/ladder.md 4.6.
    void checkExpression(const Expression& expression, bool onLeftRail) {
        if (const auto* chain = std::get_if<Chain>(&expression.node)) {
            checkExpression(*chain->first, onLeftRail);
            for (const Link& link : chain->links) {
                // A series term is fed by what comes before it. A parallel branch
                // starts where the structure it spans starts.
                const bool isBranch = link.kind == Link::Kind::Parallel;
                checkExpression(*link.term, isBranch && onLeftRail);
            }
        } else if (const auto* contact = std::get_if<Contact>(&expression.node)) {
            semantics_.requireBool(contact->variable, "a contact");
        } else if (const auto* comparison = std::get_if<Comparison>(&expression.node)) {
            checkComparison(*comparison);
        } else if (const auto* call = std::get_if<FunctionBlockCall>(&expression.node)) {
            if (!allowBlocks_) {
                diagnostics_.error(call->pos, "ATP0510",
                                   "a chart condition cannot call a function block; use the step "
                                   "time, such as GE(StepName.T, T#5s)");
                return;
            }
            checkCall(*call);
            if (onLeftRail) {
                diagnostics_.warning(call->pos, "ATP0305",
                                     "'" + call->instance +
                                         "' is connected directly to the left rail, so its "
                                         "input is always TRUE");
            }
        }
    }

    void forbidBlocks() { allowBlocks_ = false; }

private:
    void checkCoil(const Coil& coil) {
        if (!semantics_.requireWritable(coil.variable)) return;
        semantics_.requireBool(coil.variable, "a coil");
        semantics_.noteWrite(coil.variable, coil.kind == Coil::Kind::Normal
                                                ? Semantics::Write::EveryScan
                                                : Semantics::Write::Latch);
    }

    void checkMove(const MoveAction& move) {
        const TypedValue source = semantics_.read(move.source);
        if (!semantics_.requireWritable(move.destination)) return;
        semantics_.checkStore(source, semantics_.symbols.resolve(move.destination).elementary,
                              "'" + move.destination.name + "'");
    }

    void checkComparison(const Comparison& comparison) {
        if (!std::holds_alternative<Reference>(comparison.left) &&
            !std::holds_alternative<Reference>(comparison.right)) {
            diagnostics_.error(comparison.pos, "ATP0404",
                               comparison.name + " compares two constants; at least one side must "
                                                 "be a variable");
            return;
        }
        std::vector<Problem> problems;
        callFunction(comparison.name, comparison.pos,
                     {semantics_.read(comparison.left), semantics_.read(comparison.right)}, true,
                     problems);
        semantics_.report(problems);
    }

    void checkCall(const FunctionBlockCall& call) {
        const StandardFunctionBlock* block = semantics_.findBlock(call.type, call.typePos);
        if (block == nullptr) return;
        semantics_.checkInstance(call.instance, call.pos, *block);
        std::set<std::string> assigned;
        for (const Parameter& parameter : call.parameters) {
            if (parameter.name == block->powerInput.name) {
                diagnostics_.error(parameter.pos, "ATP0303",
                                   "input " + parameter.name + " of " + call.type +
                                       " is driven by the rung and cannot be assigned");
                continue;
            }
            const Pin* pin = semantics_.findInput(*block, parameter.name, parameter.pos, false);
            if (pin == nullptr) continue;
            if (!assigned.insert(parameter.name).second) {
                diagnostics_.error(parameter.pos, "ATP0301",
                                   "input " + parameter.name + " is assigned more than once");
                continue;
            }
            semantics_.checkStore(semantics_.read(parameter.value), pin->type,
                                  "input " + parameter.name);
        }
    }

    Semantics& semantics_;
    Diagnostics& diagnostics_;
    bool allowBlocks_ = true;
};

}  // namespace

void checkLadder(const LadderBody& body, Semantics& semantics) {
    LadderChecker checker(semantics);
    UniqueNames rungNames("rung name", semantics.diagnostics);
    for (const Rung& rung : body.rungs) {
        rungNames.add(rung.name, rung.pos);
        if (rung.condition) checker.check(rung);
    }
}

void checkCondition(const Expression& expression, Semantics& semantics) {
    LadderChecker checker(semantics);
    checker.forbidBlocks();
    checker.checkExpression(expression, false);
}

}  // namespace atropos
