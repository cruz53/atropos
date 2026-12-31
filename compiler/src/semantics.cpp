#include "semantics.h"

#include <utility>

#include "text.h"

namespace atropos {

UniqueNames::UniqueNames(std::string what, Diagnostics& diagnostics)
    : what_(std::move(what)), diagnostics_(diagnostics) {}

void UniqueNames::add(const std::string& name, SourcePos pos) {
    if (name.empty()) return;  // The parser already reported the missing name.
    const auto [first, isNew] = seen_.emplace(toUpper(name), pos);
    if (!isNew) {
        diagnostics_.error(pos, "ATP0301",
                           what_ + " '" + name + "' is already used on line " +
                               std::to_string(first->second.line));
    }
}

namespace {

// "; did you mean 'Timer1.Q'?" for a block or step used as if it were a value.
std::string memberHint(const std::string& name, const Type& type) {
    if (type.isStep()) return "; did you mean '" + name + ".X'?";
    if (!type.isBlock()) return "";
    return "; did you mean '" + name + "." + std::string(type.block->powerOutput().name) + "'?";
}

}  // namespace

TypedValue Semantics::read(const Value& value) {
    TypedValue result;
    result.pos = positionOf(value);
    if (const auto* number = std::get_if<NumberLiteral>(&value)) {
        result.isKnown = true;
        result.type = typeOfNumber(number->text);
        result.constant = *number;
        result.description = number->text;
        return result;
    }
    if (const auto* time = std::get_if<TimeLiteral>(&value)) {
        result.isKnown = true;
        result.type = ElementaryType::Time;
        result.description = time->text;
        return result;
    }
    if (const auto* flag = std::get_if<BoolLiteral>(&value)) {
        result.isKnown = true;
        result.type = ElementaryType::Bool;
        result.description = flag->value ? "TRUE" : "FALSE";
        return result;
    }
    const auto& variable = std::get<Reference>(value);
    const Type type = symbols.resolve(variable);
    if (type.isUnknown()) return result;
    if (!type.isElementary()) {
        diagnostics.error(variable.pos, "ATP0403",
                          "'" + variable.name + "' is " + withArticle(nameOf(type)) +
                              ", not a value" + memberHint(variable.name, type));
        return result;
    }
    result.isKnown = true;
    result.type = type.elementary;
    result.description = "'" + variable.name + "'";
    return result;
}

void Semantics::requireBool(const Reference& variable, const std::string& use) {
    const Type type = symbols.resolve(variable);
    if (type.isUnknown() || type.isBool()) return;
    diagnostics.error(variable.pos, "ATP0403",
                      use + " needs a BOOL, but '" + variable.name + "' is " +
                          withArticle(nameOf(type)) + memberHint(variable.name, type));
}

bool Semantics::requireWritable(const Reference& variable) {
    const Type type = symbols.resolve(variable);
    if (type.isUnknown()) return false;
    const std::string base = variable.name.substr(0, variable.name.find('.'));
    if (symbols.isWire(base)) {
        diagnostics.error(variable.pos, "ATP0408",
                          "'" + base + "' is a wire, which has one source and cannot be written");
        return false;
    }
    if (type.isElementary() && base == variable.name) {
        written.insert(toUpper(base));
        return true;
    }
    const Type baseType = symbols.resolve(Reference{base, variable.pos});
    diagnostics.error(variable.pos, "ATP0408",
                      baseType.isStep()
                          ? "'" + variable.name + "' belongs to a chart step and cannot be written"
                          : "'" + variable.name + "' belongs to a function block and can only be "
                                                  "changed by calling the block");
    return false;
}

void Semantics::noteWrite(const Reference& variable, Write write) {
    if (isConditional || write == Write::Other) return;
    // Set and reset coils are meant to be paired. A write on every scan is not meant to
    // have company, so any other one is probably a mistake.
    const bool isEveryScan = write == Write::EveryScan;
    const auto [first, isNew] =
        writes_.emplace(toUpper(variable.name), WriteUse{variable.pos, isEveryScan});
    if (isNew) return;
    if (isEveryScan || first->second.anyEveryScan) {
        diagnostics.warning(variable.pos, "ATP0411",
                            "'" + variable.name + "' is also driven on line " +
                                std::to_string(first->second.pos.line) +
                                "; the last one to execute wins");
    }
    first->second.anyEveryScan = first->second.anyEveryScan || isEveryScan;
}

void Semantics::checkStore(const TypedValue& value, ElementaryType to,
                           const std::string& destination) {
    if (!value.isKnown) return;
    if (value.constant) {
        const LiteralProblem problem = checkLiteral(Value(*value.constant), to);
        if (!problem.id.empty()) diagnostics.error(value.pos, problem.id, problem.message);
        return;
    }
    if (!convertsTo(value.type, to)) {
        std::string hint;
        if (isNumber(value.type) && isNumber(to)) {
            hint = "; " + std::string(nameOf(value.type)) + "_TO_" + std::string(nameOf(to)) +
                   " converts it";
        }
        diagnostics.error(value.pos, "ATP0404",
                          value.description + " is " +
                              withArticle(std::string(nameOf(value.type))) +
                              " and cannot be stored in " + destination + ", which is " +
                              withArticle(std::string(nameOf(to))) + hint);
        return;
    }
    if (value.mayOverflow && value.type != to) {
        const std::string from(nameOf(value.type));
        diagnostics.warning(value.pos, "ATP0413",
                            "this is worked out as " + withArticle(from) +
                                " and may overflow before it is stored in " + destination +
                                "; convert an operand first, as in " + from + "_TO_" +
                                std::string(nameOf(to)) + "(...)");
    }
}

const StandardFunctionBlock* Semantics::findBlock(const std::string& type, SourcePos pos) {
    const StandardFunctionBlock* block = findStandardFunctionBlock(type);
    if (block == nullptr) {
        diagnostics.error(pos, "ATP0302",
                          "'" + type +
                              "' is not a standard function block; user-defined blocks are not "
                              "supported yet");
    }
    return block;
}

void Semantics::checkInstance(const std::string& instance, SourcePos pos,
                              const StandardFunctionBlock& block) {
    const Type type = symbols.resolve(Reference{instance, pos});
    if (type.isUnknown()) return;
    if (type.block != &block) {
        diagnostics.error(pos, "ATP0407",
                          "'" + instance + "' is " +
                              (type.isStep() ? "a chart step" : "declared as " + nameOf(type)) +
                              ", but is called here as " + std::string(block.type));
        return;
    }
    const auto [first, isNew] = calls_.emplace(toUpper(instance), pos);
    if (!isNew) {
        diagnostics.warning(pos, "ATP0410",
                            "'" + instance + "' is also called on line " +
                                std::to_string(first->second.line) +
                                "; both calls share one set of data");
    }
}

const Pin* Semantics::findInput(const StandardFunctionBlock& block, const std::string& name,
                                SourcePos pos, bool includePowerInput) {
    if (includePowerInput && name == block.powerInput.name) return &block.powerInput;
    if (const Pin* pin = block.findParameter(name)) return pin;
    std::string list = includePowerInput ? std::string(block.powerInput.name) : "";
    for (const Pin& pin : block.parameters) {
        list += (list.empty() ? "" : ", ") + std::string(pin.name);
    }
    diagnostics.error(pos, "ATP0304",
                      std::string(block.type) + " has no input named '" + name + "'; it takes " +
                          (list.empty() ? "none" : list));
    return nullptr;
}

void Semantics::report(const std::vector<Problem>& problems) {
    for (const Problem& problem : problems) {
        diagnostics.error(problem.pos, problem.id, problem.message);
    }
}

}  // namespace atropos
