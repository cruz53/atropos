#include "check.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>

#include "catalog.h"
#include "text.h"

namespace atropos {

namespace {

// Reports the second and later use of a name within one scope.
class UniqueNames {
public:
    UniqueNames(std::string what, Diagnostics& diagnostics)
        : what_(std::move(what)), diagnostics_(diagnostics) {}

    void add(const std::string& name, SourcePos pos) {
        if (name.empty()) return;  // The parser already reported the missing name.
        const auto [first, isNew] = seen_.emplace(toUpper(name), pos);
        if (!isNew) {
            diagnostics_.error(pos, "ATP0301",
                               what_ + " '" + name + "' is already used on line " +
                                   std::to_string(first->second.line));
        }
    }

private:
    std::string what_;
    Diagnostics& diagnostics_;
    std::map<std::string, SourcePos> seen_;
};

class RungChecker {
public:
    explicit RungChecker(Diagnostics& diagnostics) : diagnostics_(diagnostics) {}

    void check(const Rung& rung) {
        checkExpression(*rung.condition, true);
        for (const Target& target : rung.targets) {
            if (const auto* call = std::get_if<FunctionBlockCall>(&target)) checkCall(*call);
        }
    }

private:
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
        } else if (const auto* call = std::get_if<FunctionBlockCall>(&expression.node)) {
            checkCall(*call);
            if (onLeftRail) {
                diagnostics_.warning(call->pos, "ATP0305",
                                     "'" + call->instance +
                                         "' is connected directly to the left rail, so its "
                                         "input is always TRUE");
            }
        }
    }

    void checkCall(const FunctionBlockCall& call) {
        const StandardFunctionBlock* block = findStandardFunctionBlock(call.type);
        if (block == nullptr) {
            diagnostics_.error(call.typePos, "ATP0302",
                               "'" + call.type +
                                   "' is not a standard function block; user-defined blocks are "
                                   "not supported in ladder yet");
            return;
        }
        std::set<std::string> assigned;
        for (const Parameter& parameter : call.parameters) {
            const auto& known = block->parameters;
            if (parameter.name == block->powerInput) {
                diagnostics_.error(parameter.pos, "ATP0303",
                                   "input " + parameter.name + " of " + call.type +
                                       " is driven by the rung and cannot be assigned");
            } else if (std::find(known.begin(), known.end(), parameter.name) == known.end()) {
                diagnostics_.error(parameter.pos, "ATP0304",
                                   call.type + " has no input named '" + parameter.name + "'" +
                                       inputList(*block));
            } else if (!assigned.insert(parameter.name).second) {
                diagnostics_.error(parameter.pos, "ATP0301",
                                   "input " + parameter.name + " is assigned more than once");
            }
        }
    }

    static std::string inputList(const StandardFunctionBlock& block) {
        if (block.parameters.empty()) return "; it takes none";
        std::string list;
        for (std::string_view name : block.parameters) {
            list += (list.empty() ? "; it takes " : ", ") + std::string(name);
        }
        return list;
    }

    Diagnostics& diagnostics_;
};

}  // namespace

void check(const SourceFile& file, Diagnostics& diagnostics) {
    RungChecker rungChecker(diagnostics);
    UniqueNames programNames("program name", diagnostics);
    for (const Program& program : file.programs) {
        programNames.add(program.name, program.pos);
        UniqueNames bodyNames("body name", diagnostics);
        for (const LadderBody& body : program.bodies) {
            bodyNames.add(body.name, body.pos);
            UniqueNames rungNames("rung name", diagnostics);
            for (const Rung& rung : body.rungs) {
                rungNames.add(rung.name, rung.pos);
                rungChecker.check(rung);
            }
        }
    }
}

}  // namespace atropos
