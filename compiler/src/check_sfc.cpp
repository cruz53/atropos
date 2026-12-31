// Sequential Function Chart checks (spec/sequential-function-chart.md section 7).
#include <algorithm>
#include <deque>
#include <iterator>
#include <map>
#include <set>

#include "semantics.h"
#include "text.h"

namespace atropos {

namespace {

class SfcChecker {
public:
    SfcChecker(const SfcBody& chart, Semantics& semantics)
        : chart_(chart), semantics_(semantics), diagnostics_(semantics.diagnostics) {}

    void check() {
        for (std::size_t i = 0; i < chart_.steps.size(); ++i) {
            stepIndex_.emplace(toUpper(chart_.steps[i].name), i);
        }
        for (const auto* condition : {&chart_.reset, &chart_.clear, &chart_.hold}) {
            if (*condition) checkCondition(**condition, semantics_);
        }
        checkActions();
        checkOutputs();
        const bool isConnected = checkTransitions();
        const int initial = checkInitialStep();
        if (isConnected && initial >= 0) checkPaths(static_cast<std::size_t>(initial));
    }

private:
    void checkActions() {
        UniqueNames names("action name", diagnostics_);
        std::map<std::string, bool> isUsed;
        for (const SfcAction& action : chart_.actions) {
            names.add(action.name, action.pos);
            isUsed.emplace(toUpper(action.name), false);
        }
        for (const SfcStep& step : chart_.steps) {
            for (const auto& item : step.items) {
                const auto* run = std::get_if<SfcRun>(&item);
                if (run == nullptr) continue;
                const auto action = isUsed.find(toUpper(run->action.name));
                if (action == isUsed.end()) {
                    diagnostics_.error(run->action.pos, "ATP0501",
                                       "there is no ACTION named '" + run->action.name + "'");
                } else {
                    action->second = true;
                }
            }
        }
        for (const SfcAction& action : chart_.actions) {
            if (!isUsed.at(toUpper(action.name))) {
                diagnostics_.warning(action.pos, "ATP0502",
                                     "no step runs action '" + action.name + "'");
            }
            // An action runs only while a step asks for it.
            const bool before = semantics_.isConditional;
            semantics_.isConditional = true;
            if (const auto* st = std::get_if<StBody>(&action.logic)) {
                checkStructuredText(*st, semantics_);
            } else if (const auto* ladder = std::get_if<LadderBody>(&action.logic)) {
                checkLadder(*ladder, semantics_);
            } else {
                checkFunctionBlockDiagram(std::get<FbdBody>(action.logic), semantics_);
            }
            semantics_.isConditional = before;
        }
    }

    void checkOutputs() {
        struct Use {
            const Coil* coil;
            bool isPlain;
        };
        std::map<std::string, Use> uses;  // The first use of each variable in this chart.
        for (const SfcStep& step : chart_.steps) {
            for (const auto& item : step.items) {
                const auto* coil = std::get_if<Coil>(&item);
                if (coil == nullptr || !semantics_.requireWritable(coil->variable)) continue;
                semantics_.requireBool(coil->variable, "a step output");
                const bool isPlain = coil->kind == Coil::Kind::Normal;
                const auto [first, isNew] =
                    uses.emplace(toUpper(coil->variable.name), Use{coil, isPlain});
                if (isNew) {
                    // Several steps may drive one variable, so it counts once per chart.
                    semantics_.noteWrite(coil->variable, isPlain ? Semantics::Write::EveryScan
                                                                 : Semantics::Write::Latch);
                } else if (first->second.isPlain != isPlain) {
                    diagnostics_.error(
                        coil->variable.pos, "ATP0503",
                        "'" + coil->variable.name + "' is driven both by '->' and by (S) or (R); "
                                                    "see line " +
                            std::to_string(first->second.coil->variable.pos.line));
                }
            }
        }
    }

    // Returns true if every transition joins steps that exist.
    bool checkTransitions() {
        UniqueNames names("transition name", diagnostics_);
        bool isConnected = true;
        for (const SfcTransition& transition : chart_.transitions) {
            names.add(transition.name, transition.pos);
            checkCondition(*transition.condition, semantics_);
            for (const std::vector<Reference>* steps : {&transition.from, &transition.to}) {
                std::set<std::string> seen;
                for (const Reference& step : *steps) {
                    if (stepIndex_.count(toUpper(step.name)) == 0) {
                        diagnostics_.error(step.pos, "ATP0504",
                                           "there is no STEP named '" + step.name + "'");
                        isConnected = false;
                    } else if (!seen.insert(toUpper(step.name)).second) {
                        diagnostics_.error(step.pos, "ATP0504",
                                           "step '" + step.name + "' is listed twice");
                        isConnected = false;
                    }
                }
            }
        }
        return isConnected;
    }

    // Returns the index of the initial step, or -1.
    int checkInitialStep() {
        int initial = -1;
        for (std::size_t i = 0; i < chart_.steps.size(); ++i) {
            if (!chart_.steps[i].initial) continue;
            if (initial >= 0) {
                diagnostics_.error(chart_.steps[i].pos, "ATP0505",
                                   "only one step can be INITIAL, and '" +
                                       chart_.steps[static_cast<std::size_t>(initial)].name +
                                       "' already is");
                return -1;
            }
            initial = static_cast<int>(i);
        }
        if (initial < 0 && !chart_.steps.empty()) {
            diagnostics_.error(chart_.pos, "ATP0505",
                               "mark one step as the first: STEP " + chart_.steps.front().name +
                                   " INITIAL");
        }
        if (chart_.steps.empty()) {
            diagnostics_.error(chart_.pos, "ATP0505", "the chart has no steps");
        }
        return initial;
    }

    // Follows the chart from its initial step through every combination of active steps
    // it can reach, and reports combinations that a sound chart never has.
    void checkPaths(std::size_t initial) {
        constexpr std::size_t kMaxCombinations = 5000;
        using Active = std::vector<std::size_t>;  // Sorted step numbers.

        struct Move {
            Active from;
            Active to;
            bool canFire = false;
        };
        std::vector<Move> moves;
        for (const SfcTransition& transition : chart_.transitions) {
            Move move;
            for (const Reference& step : transition.from) move.from.push_back(indexOf(step));
            for (const Reference& step : transition.to) move.to.push_back(indexOf(step));
            std::sort(move.from.begin(), move.from.end());
            std::sort(move.to.begin(), move.to.end());
            moves.push_back(std::move(move));
        }

        std::set<std::size_t> reached = {initial};
        std::set<std::size_t> reported;  // Transitions, so each is reported once.
        std::set<Active> seen = {{initial}};
        std::deque<Active> waiting = {{initial}};
        while (!waiting.empty()) {
            const Active active = waiting.front();
            waiting.pop_front();
            for (std::size_t i = 0; i < moves.size(); ++i) {
                Move& move = moves[i];
                if (!std::includes(active.begin(), active.end(), move.from.begin(),
                                   move.from.end())) {
                    continue;
                }
                move.canFire = true;
                Active rest;
                std::set_difference(active.begin(), active.end(), move.from.begin(),
                                    move.from.end(), std::back_inserter(rest));
                Active overlap;
                std::set_intersection(rest.begin(), rest.end(), move.to.begin(), move.to.end(),
                                      std::back_inserter(overlap));
                Active next;
                std::set_union(rest.begin(), rest.end(), move.to.begin(), move.to.end(),
                               std::back_inserter(next));
                const bool startsOver =
                    std::binary_search(next.begin(), next.end(), initial) && next.size() > 1;
                if (!overlap.empty() || startsOver) {
                    if (reported.insert(i).second) reportLeak(i, rest);
                    continue;
                }
                reached.insert(next.begin(), next.end());
                // A chart with very many parallel paths is checked only in part.
                if (seen.size() < kMaxCombinations && seen.insert(next).second) {
                    waiting.push_back(next);
                }
            }
        }
        if (seen.size() >= kMaxCombinations || !reported.empty()) return;

        for (std::size_t i = 0; i < chart_.steps.size(); ++i) {
            const SfcStep& step = chart_.steps[i];
            if (reached.count(i) == 0) {
                diagnostics_.error(step.pos, "ATP0506",
                                   "step '" + step.name + "' can never become active");
                continue;
            }
            const bool isLeft = std::any_of(moves.begin(), moves.end(), [i](const Move& move) {
                return std::binary_search(move.from.begin(), move.from.end(), i);
            });
            if (!isLeft) {
                diagnostics_.warning(step.pos, "ATP0507",
                                     "nothing leaves step '" + step.name +
                                         "', so the chart stops there");
            }
        }
        for (std::size_t i = 0; i < moves.size(); ++i) {
            const bool allReached =
                std::all_of(moves[i].from.begin(), moves[i].from.end(),
                            [&](std::size_t step) { return reached.count(step) != 0; });
            if (moves[i].canFire || !allReached) continue;
            diagnostics_.error(chart_.transitions[i].pos, "ATP0508",
                               "transition '" + chart_.transitions[i].name +
                                   "' waits for steps that are never active together");
        }
    }

    void reportLeak(std::size_t transition, const std::vector<std::size_t>& stillActive) {
        std::string names;
        for (std::size_t step : stillActive) {
            names += (names.empty() ? "'" : ", '") + chart_.steps[step].name + "'";
        }
        diagnostics_.error(chart_.transitions[transition].pos, "ATP0508",
                           "transition '" + chart_.transitions[transition].name +
                               "' leaves a parallel path while " + names +
                               " can still be active; join the paths first, with FROM (..., ...)");
    }

    std::size_t indexOf(const Reference& step) const { return stepIndex_.at(toUpper(step.name)); }

    const SfcBody& chart_;
    Semantics& semantics_;
    Diagnostics& diagnostics_;
    std::map<std::string, std::size_t> stepIndex_;  // Keyed by upper-case name.
};

}  // namespace

void checkSequentialFunctionChart(const SfcBody& body, Semantics& semantics) {
    SfcChecker(body, semantics).check();
}

}  // namespace atropos
