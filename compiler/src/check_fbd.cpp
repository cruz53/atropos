// Function Block Diagram checks (spec/function-block-diagram.md).
#include <set>

#include "semantics.h"

namespace atropos {

namespace {

class FbdChecker {
public:
    explicit FbdChecker(Semantics& semantics)
        : semantics_(semantics), diagnostics_(semantics.diagnostics) {}

    void check(const FbdNetwork& network) {
        semantics_.symbols.beginNetwork(network);
        for (const FbdStatement& statement : network.statements) {
            pos_ = statement.pos;
            std::visit(*this, statement.node);
        }
        semantics_.symbols.endNetwork();
    }

    void operator()(const FbdWire& wire) {
        const TypedValue result = call(wire.function);
        semantics_.symbols.addWire(wire.name, pos_,
                                   result.isKnown ? elementaryType(result.type) : Type{});
    }

    void operator()(const FbdBlock& box) {
        const StandardFunctionBlock* block = semantics_.findBlock(box.type, box.typePos);
        if (block == nullptr) return;
        semantics_.checkInstance(box.instance, pos_, *block);
        std::set<std::string> assigned;
        for (const FbdPin& pin : box.pins) {
            const TypedValue value = read(pin.input);
            const Pin* input = semantics_.findInput(*block, pin.name, pin.pos, true);
            if (input == nullptr) continue;
            if (!assigned.insert(pin.name).second) {
                diagnostics_.error(pin.pos, "ATP0301",
                                   "input " + pin.name + " is assigned more than once");
                continue;
            }
            semantics_.checkStore(value, input->type, "input " + pin.name);
        }
        const std::string main(block->powerInput.name);
        if (assigned.count(main) == 0) {
            diagnostics_.warning(pos_, "ATP0416",
                                 "input " + main + " of '" + box.instance + "' is not connected");
        }
    }

    void operator()(const FbdOutput& output) {
        const auto* function = std::get_if<FbdFunction>(&output.source);
        const TypedValue value =
            function != nullptr ? call(*function) : read(std::get<FbdInput>(output.source));
        for (const Reference& target : output.targets) {
            if (!semantics_.requireWritable(target)) continue;
            semantics_.noteWrite(target, Semantics::Write::EveryScan);
            semantics_.checkStore(value, semantics_.symbols.resolve(target).elementary,
                                  "'" + target.name + "'");
        }
    }

private:
    TypedValue read(const FbdInput& input) {
        TypedValue value = semantics_.read(input.value);
        if (input.inverted && value.isKnown && value.type != ElementaryType::Bool) {
            diagnostics_.error(value.pos, "ATP0403",
                               "'!' needs a BOOL, but " + value.description + " is " +
                                   withArticle(std::string(nameOf(value.type))));
            return {};
        }
        return value;
    }

    TypedValue call(const FbdFunction& function) {
        std::vector<TypedValue> inputs;
        for (const FbdInput& input : function.inputs) inputs.push_back(read(input));
        std::vector<Problem> problems;
        const TypedValue result =
            callFunction(function.name, function.pos, inputs, true, problems);
        semantics_.report(problems);
        return result;
    }

    Semantics& semantics_;
    Diagnostics& diagnostics_;
    SourcePos pos_;  // Of the current statement.
};

}  // namespace

void checkFunctionBlockDiagram(const FbdBody& body, Semantics& semantics) {
    FbdChecker checker(semantics);
    UniqueNames networkNames("network name", semantics.diagnostics);
    for (const FbdNetwork& network : body.networks) {
        networkNames.add(network.name, network.pos);
        checker.check(network);
    }
}

}  // namespace atropos
