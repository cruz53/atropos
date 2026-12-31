#include "check.h"

#include <map>
#include <set>
#include <string>

#include "catalog.h"
#include "symbols.h"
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

// Checks the rungs of one Program, in execution order.
class RungChecker {
public:
    RungChecker(SymbolTable& symbols, Diagnostics& diagnostics)
        : symbols_(symbols), diagnostics_(diagnostics) {}

    void check(const Rung& rung) {
        checkExpression(*rung.condition, true);
        for (const Target& target : rung.targets) {
            if (const auto* coil = std::get_if<Coil>(&target)) checkCoil(*coil);
            if (const auto* move = std::get_if<MoveAction>(&target)) checkMove(*move);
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
        } else if (const auto* contact = std::get_if<Contact>(&expression.node)) {
            requireBool(contact->variable, "a contact");
        } else if (const auto* comparison = std::get_if<Comparison>(&expression.node)) {
            checkComparison(*comparison);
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

    void requireBool(const Reference& variable, const std::string& use) {
        const Type type = symbols_.resolve(variable);
        if (type.isUnknown() || (type.isElementary() && type.elementary == ElementaryType::Bool)) {
            return;
        }
        std::string hint;
        if (type.isBlock()) {
            hint = "; did you mean '" + variable.name + "." +
                   std::string(type.block->powerOutput().name) + "'?";
        }
        diagnostics_.error(variable.pos, "ATP0403",
                           use + " needs a BOOL, but '" + variable.name + "' is " +
                               withArticle(nameOf(type)) + hint);
    }

    // Returns false, after reporting it, if the reference is a block or its pin.
    bool requireWritable(const Reference& variable) {
        const Type base = symbols_.resolve(variable);
        if (base.isUnknown()) return false;
        if (!base.isBlock() && variable.name.find('.') == std::string::npos) return true;
        diagnostics_.error(variable.pos, "ATP0408",
                           "'" + variable.name + "' belongs to a function block and can only be "
                                                 "changed by calling the block");
        return false;
    }

    void checkCoil(const Coil& coil) {
        if (!requireWritable(coil.variable)) return;
        requireBool(coil.variable, "a coil");

        // Set and reset coils are meant to be paired. A normal coil writes on every
        // scan, so any other coil on the same variable is probably a mistake.
        const bool isNormal = coil.kind == Coil::Kind::Normal;
        const auto [first, isNew] =
            coils_.emplace(toUpper(coil.variable.name), CoilUse{coil.variable.pos, isNormal});
        if (isNew) return;
        if (isNormal || first->second.anyNormal) {
            diagnostics_.warning(coil.variable.pos, "ATP0411",
                                 "'" + coil.variable.name + "' is also driven by the coil on line " +
                                     std::to_string(first->second.pos.line) +
                                     "; the last one to execute wins");
        }
        first->second.anyNormal = first->second.anyNormal || isNormal;
    }

    void checkMove(const MoveAction& move) {
        if (!requireWritable(move.destination)) {
            if (const auto* source = std::get_if<Reference>(&move.source)) symbols_.resolve(*source);
            return;
        }
        const Type destination = symbols_.resolve(move.destination);
        checkAssignment(move.source, destination.elementary, "'" + move.destination.name + "'");
    }

    // Can the value be stored in something of the given type?
    void checkAssignment(const Value& value, ElementaryType to, const std::string& destination) {
        const auto* variable = std::get_if<Reference>(&value);
        if (variable == nullptr) {
            const LiteralProblem problem = checkLiteral(value, to);
            if (!problem.id.empty()) {
                diagnostics_.error(positionOf(value), problem.id, problem.message);
            }
            return;
        }
        const Type from = symbols_.resolve(*variable);
        if (from.isUnknown() || (from.isElementary() && convertsTo(from.elementary, to))) return;
        diagnostics_.error(variable->pos, "ATP0404",
                           "'" + variable->name + "' is " + withArticle(nameOf(from)) +
                               " and cannot be stored in " + destination + ", which is " +
                               withArticle(std::string(nameOf(to))));
    }

    void checkComparison(const Comparison& comparison) {
        const auto* left = std::get_if<Reference>(&comparison.left);
        const auto* right = std::get_if<Reference>(&comparison.right);
        if (left == nullptr && right == nullptr) {
            diagnostics_.error(comparison.pos, "ATP0404",
                               comparison.name + " compares two constants; at least one side must "
                                                 "be a variable");
            return;
        }
        Type leftType, rightType;
        if (left != nullptr) leftType = comparableType(comparison, *left);
        if (right != nullptr) rightType = comparableType(comparison, *right);

        if (left != nullptr && right != nullptr) {
            if (leftType.isUnknown() || rightType.isUnknown()) return;
            if (haveCommonType(leftType.elementary, rightType.elementary)) return;
            diagnostics_.error(comparison.pos, "ATP0404",
                               comparison.name + " cannot compare '" + left->name + "', " +
                                   withArticle(nameOf(leftType)) + ", with '" + right->name +
                                   "', " + withArticle(nameOf(rightType)));
            return;
        }
        // One side is a literal: it takes the type of the variable.
        const Type type = left != nullptr ? leftType : rightType;
        const Value& literal = left != nullptr ? comparison.right : comparison.left;
        if (type.isUnknown()) return;
        const LiteralProblem problem = checkLiteral(literal, type.elementary);
        if (!problem.id.empty()) {
            diagnostics_.error(positionOf(literal), problem.id, problem.message);
        }
    }

    // The type of one side of a comparison, or Unknown if it cannot be compared.
    Type comparableType(const Comparison& comparison, const Reference& variable) {
        const Type type = symbols_.resolve(variable);
        const bool isOrdering = comparison.name != "EQ" && comparison.name != "NE";
        const bool isBool = type.isElementary() && type.elementary == ElementaryType::Bool;
        if (type.isBlock() || (isOrdering && isBool)) {
            diagnostics_.error(variable.pos, "ATP0404",
                               "'" + variable.name + "' is " + withArticle(nameOf(type)) +
                                   " and cannot be used with " + comparison.name);
            return {};
        }
        return type;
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
        checkInstance(call, *block);
        std::set<std::string> assigned;
        for (const Parameter& parameter : call.parameters) {
            const Pin* pin = block->findParameter(parameter.name);
            if (parameter.name == block->powerInput.name) {
                diagnostics_.error(parameter.pos, "ATP0303",
                                   "input " + parameter.name + " of " + call.type +
                                       " is driven by the rung and cannot be assigned");
            } else if (pin == nullptr) {
                diagnostics_.error(parameter.pos, "ATP0304",
                                   call.type + " has no input named '" + parameter.name + "'" +
                                       inputList(*block));
            } else if (!assigned.insert(parameter.name).second) {
                diagnostics_.error(parameter.pos, "ATP0301",
                                   "input " + parameter.name + " is assigned more than once");
            } else {
                checkAssignment(parameter.value, pin->type, "input " + parameter.name);
            }
        }
    }

    void checkInstance(const FunctionBlockCall& call, const StandardFunctionBlock& block) {
        const Type type = symbols_.resolve(Reference{call.instance, call.pos});
        if (type.isUnknown()) return;
        if (type.block != &block) {
            diagnostics_.error(call.pos, "ATP0407",
                               "'" + call.instance + "' is declared as " + nameOf(type) +
                                   ", but this rung calls it as " + call.type);
            return;
        }
        const auto [first, isNew] = calls_.emplace(toUpper(call.instance), call.pos);
        if (!isNew) {
            diagnostics_.warning(call.pos, "ATP0410",
                                 "'" + call.instance + "' is also called on line " +
                                     std::to_string(first->second.line) +
                                     "; both calls share one set of data");
        }
    }

    static std::string inputList(const StandardFunctionBlock& block) {
        if (block.parameters.empty()) return "; it takes none";
        std::string list;
        for (const Pin& pin : block.parameters) {
            list += (list.empty() ? "; it takes " : ", ") + std::string(pin.name);
        }
        return list;
    }

    struct CoilUse {
        SourcePos pos;   // The first coil on this variable.
        bool anyNormal;  // Whether any coil so far was a normal one.
    };

    SymbolTable& symbols_;
    Diagnostics& diagnostics_;
    std::map<std::string, CoilUse> coils_;    // Keyed by upper-case name.
    std::map<std::string, SourcePos> calls_;  // Keyed by upper-case instance name.
};

}  // namespace

void check(const SourceFile& file, Diagnostics& diagnostics) {
    UniqueNames programNames("program name", diagnostics);
    for (const Program& program : file.programs) {
        programNames.add(program.name, program.pos);
        SymbolTable symbols(program, diagnostics);
        RungChecker rungChecker(symbols, diagnostics);
        UniqueNames bodyNames("body name", diagnostics);
        for (const LadderBody& body : program.bodies) {
            bodyNames.add(body.name, body.pos);
            UniqueNames rungNames("rung name", diagnostics);
            for (const Rung& rung : body.rungs) {
                rungNames.add(rung.name, rung.pos);
                if (rung.condition) rungChecker.check(rung);
            }
        }
    }
}

}  // namespace atropos
