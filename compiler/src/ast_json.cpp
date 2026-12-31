#include "ast_json.h"

#include <utility>

#include "text.h"

namespace atropos {

namespace {

// A small JSON writer that handles commas and indentation.
//
// Strings are written without escaping. Every string in the tree is a name or a
// literal that the lexer accepted, so none can contain a quote, a backslash, or
// a control character.
class JsonWriter {
public:
    void open(char bracket) {
        separate();
        out_ += bracket;
        ++depth_;
        first_ = true;
    }
    void close(char bracket) {
        --depth_;
        if (!first_) newLine();
        out_ += bracket;
        first_ = false;
    }
    void key(const std::string& name) {
        separate();
        out_ += '"' + name + "\": ";
        afterKey_ = true;
    }
    void raw(const std::string& text) {
        separate();
        out_ += text;
    }
    void field(const std::string& name, const std::string& text) {
        key(name);
        raw('"' + text + '"');
    }
    void position(SourcePos pos) {
        key("line");
        raw(std::to_string(pos.line));
        key("column");
        raw(std::to_string(pos.column));
    }
    std::string take() { return std::move(out_) + "\n"; }

private:
    void separate() {
        if (afterKey_) {
            afterKey_ = false;
            return;
        }
        if (!first_) out_ += ',';
        if (depth_ > 0) newLine();
        first_ = false;
    }
    void newLine() { out_ += '\n' + std::string(static_cast<std::size_t>(depth_) * 2, ' '); }

    std::string out_;
    int depth_ = 0;
    bool first_ = true;
    bool afterKey_ = false;
};

// std::visit calls the overload that matches the node's actual type.
class TreeWriter {
public:
    explicit TreeWriter(JsonWriter& json) : json_(json) {}

    void operator()(const Reference& node) {
        begin("variable", node.pos);
        json_.field("name", node.name);
        json_.close('}');
    }
    void operator()(const NumberLiteral& node) {
        begin("number", node.pos);
        json_.field("text", node.text);
        json_.close('}');
    }
    void operator()(const TimeLiteral& node) {
        begin("time", node.pos);
        json_.field("text", node.text);
        json_.key("nanoseconds");
        json_.raw(std::to_string(node.nanoseconds));
        json_.close('}');
    }
    void operator()(const BoolLiteral& node) {
        begin("bool", node.pos);
        json_.key("value");
        json_.raw(node.value ? "true" : "false");
        json_.close('}');
    }
    void operator()(const Declaration& node) {
        for (const Reference& name : node.names) {
            json_.open('{');
            json_.field("name", name.name);
            json_.position(name.pos);
            json_.field("type", toUpper(node.typeName));
            if (node.initialValue) {
                json_.key("initial_value");
                std::visit(*this, *node.initialValue);
            }
            json_.close('}');
        }
    }
    void operator()(const Contact& node) {
        begin("contact", node.variable.pos);
        json_.field("form", node.normallyClosed ? "normally_closed" : "normally_open");
        json_.field("variable", node.variable.name);
        json_.close('}');
    }
    void operator()(const Comparison& node) {
        begin("comparison", node.pos);
        json_.field("name", node.name);
        json_.key("left");
        std::visit(*this, node.left);
        json_.key("right");
        std::visit(*this, node.right);
        json_.close('}');
    }
    void operator()(const FunctionBlockCall& node) {
        begin("function_block", node.pos);
        json_.field("instance", node.instance);
        json_.field("type", node.type);
        json_.key("inputs");
        json_.open('[');
        for (const Parameter& parameter : node.parameters) {
            json_.open('{');
            json_.field("name", parameter.name);
            json_.key("value");
            std::visit(*this, parameter.value);
            json_.close('}');
        }
        json_.close(']');
        json_.close('}');
    }
    void operator()(const Chain& node) {
        json_.open('{');
        json_.field("kind", "chain");
        json_.key("first");
        std::visit(*this, node.first->node);
        json_.key("links");
        json_.open('[');
        for (const Link& link : node.links) {
            json_.open('{');
            json_.field("join", link.kind == Link::Kind::Series ? "series" : "parallel");
            json_.key("term");
            std::visit(*this, link.term->node);
            json_.close('}');
        }
        json_.close(']');
        json_.close('}');
    }
    void operator()(const Coil& node) {
        begin("coil", node.variable.pos);
        json_.field("form", node.kind == Coil::Kind::Set     ? "set"
                            : node.kind == Coil::Kind::Reset ? "reset"
                                                             : "normal");
        json_.field("variable", node.variable.name);
        json_.close('}');
    }
    void operator()(const MoveAction& node) {
        begin("move", node.pos);
        json_.key("source");
        std::visit(*this, node.source);
        json_.key("destination");
        (*this)(node.destination);
        json_.close('}');
    }
    void operator()(const Rung& rung) {
        begin("rung", rung.pos);
        json_.field("name", rung.name);
        json_.key("condition");
        std::visit(*this, rung.condition->node);
        json_.key("targets");
        json_.open('[');
        for (const Target& target : rung.targets) std::visit(*this, target);
        json_.close(']');
        json_.close('}');
    }


    // ----- Bodies

    void operator()(const LadderBody& body) {
        beginBody("LADDER", body.name, body.pos);
        rungs(body.rungs);
        json_.close('}');
    }
    void operator()(const StBody& body) {
        beginBody("ST", body.name, body.pos);
        statements("statements", body.statements);
        json_.close('}');
    }
    void operator()(const FbdBody& body) {
        beginBody("FBD", body.name, body.pos);
        networks(body.networks);
        json_.close('}');
    }
    void operator()(const SfcBody& body) {
        beginBody("SFC", body.name, body.pos);
        if (body.reset) condition("reset_when", *body.reset);
        if (body.clear) condition("clear_when", *body.clear);
        if (body.hold) condition("hold_when", *body.hold);
        list("steps", body.steps);
        list("transitions", body.transitions);
        list("actions", body.actions);
        json_.close('}');
    }

    // ----- Structured Text

    void operator()(const StExpression& expression) { std::visit(*this, expression.node); }
    void operator()(const Value& value) { std::visit(*this, value); }
    void operator()(const StNegation& node) {
        json_.open('{');
        json_.field("kind", node.kind == StNegation::Kind::Not ? "not" : "minus");
        child("operand", node.operand);
        json_.close('}');
    }
    void operator()(const StOperation& node) {
        json_.open('{');
        json_.field("kind", "operation");
        child("first", node.first);
        json_.key("steps");
        json_.open('[');
        for (const StOperationStep& step : node.steps) {
            begin("step", step.pos);
            json_.field("operator", step.op);
            child("operand", step.operand);
            json_.close('}');
        }
        json_.close(']');
        json_.close('}');
    }
    void operator()(const StFunctionCall& node) {
        json_.open('{');
        json_.field("kind", "function");
        json_.field("name", node.name);
        json_.key("inputs");
        json_.open('[');
        for (const StExpressionPtr& argument : node.arguments) (*this)(*argument);
        json_.close(']');
        json_.close('}');
    }
    void operator()(const StAssignment& node) {
        json_.field("kind", "assignment");
        json_.key("target");
        (*this)(node.target);
        child("value", node.value);
    }
    void operator()(const StBlockCall& node) {
        json_.field("kind", "function_block");
        json_.field("instance", node.instance);
        json_.key("inputs");
        json_.open('[');
        for (const StParameter& parameter : node.parameters) {
            json_.open('{');
            json_.field("name", parameter.name);
            child("value", parameter.value);
            json_.close('}');
        }
        json_.close(']');
    }
    void operator()(const StIf& node) {
        json_.field("kind", "if");
        json_.key("branches");
        json_.open('[');
        for (const StIf::Branch& branch : node.branches) {
            json_.open('{');
            child("condition", branch.condition);
            statements("statements", branch.statements);
            json_.close('}');
        }
        json_.close(']');
        statements("else", node.otherwise);
    }
    void operator()(const StCase& node) {
        json_.field("kind", "case");
        child("selector", node.selector);
        json_.key("branches");
        json_.open('[');
        for (const StCase::Branch& branch : node.branches) {
            json_.open('{');
            json_.key("labels");
            json_.open('[');
            for (const StCase::Label& label : branch.labels) {
                json_.open('{');
                json_.field("low", label.low.text);
                json_.field("high", label.high.text);
                json_.close('}');
            }
            json_.close(']');
            statements("statements", branch.statements);
            json_.close('}');
        }
        json_.close(']');
        statements("else", node.otherwise);
    }
    void operator()(const StFor& node) {
        json_.field("kind", "for");
        json_.key("variable");
        (*this)(node.variable);
        child("from", node.from);
        child("to", node.to);
        child("by", node.by);
        statements("statements", node.statements);
    }
    void operator()(const StWhile& node) {
        json_.field("kind", "while");
        child("condition", node.condition);
        statements("statements", node.statements);
    }
    void operator()(const StRepeat& node) {
        json_.field("kind", "repeat");
        statements("statements", node.statements);
        child("until", node.until);
    }
    void operator()(const StExit&) { json_.field("kind", "exit"); }
    void operator()(const StContinue&) { json_.field("kind", "continue"); }

    // ----- Function Block Diagram

    void operator()(const FbdInput& input) {
        json_.open('{');
        json_.key("inverted");
        json_.raw(input.inverted ? "true" : "false");
        json_.key("value");
        std::visit(*this, input.value);
        json_.close('}');
    }
    void operator()(const FbdFunction& node) {
        begin("function", node.pos);
        json_.field("name", node.name);
        json_.key("inputs");
        json_.open('[');
        for (const FbdInput& input : node.inputs) (*this)(input);
        json_.close(']');
        json_.close('}');
    }
    void operator()(const FbdWire& node) {
        json_.field("kind", "wire");
        json_.field("name", node.name);
        json_.key("source");
        (*this)(node.function);
    }
    void operator()(const FbdBlock& node) {
        json_.field("kind", "function_block");
        json_.field("instance", node.instance);
        json_.field("type", node.type);
        json_.key("inputs");
        json_.open('[');
        for (const FbdPin& pin : node.pins) {
            json_.open('{');
            json_.field("name", pin.name);
            json_.key("input");
            (*this)(pin.input);
            json_.close('}');
        }
        json_.close(']');
    }
    void operator()(const FbdOutput& node) {
        json_.field("kind", "output");
        json_.key("source");
        std::visit(*this, node.source);
        json_.key("targets");
        json_.open('[');
        for (const Reference& target : node.targets) (*this)(target);
        json_.close(']');
    }
    void operator()(const FbdNetwork& network) {
        begin("network", network.pos);
        json_.field("name", network.name);
        json_.key("statements");
        json_.open('[');
        for (const FbdStatement& statement : network.statements) {
            json_.open('{');
            json_.position(statement.pos);
            std::visit(*this, statement.node);
            json_.close('}');
        }
        json_.close(']');
        json_.close('}');
    }

    // ----- Sequential Function Chart

    void operator()(const SfcRun& run) {
        begin("run", run.action.pos);
        json_.field("action", run.action.name);
        json_.field("when", run.when == SfcRun::When::Entry  ? "entry"
                            : run.when == SfcRun::When::Exit ? "exit"
                                                             : "while_active");
        json_.close('}');
    }
    void operator()(const SfcStep& step) {
        begin("step", step.pos);
        json_.field("name", step.name);
        json_.key("initial");
        json_.raw(step.initial ? "true" : "false");
        json_.key("items");
        json_.open('[');
        for (const auto& item : step.items) std::visit(*this, item);
        json_.close(']');
        json_.close('}');
    }
    void operator()(const SfcTransition& transition) {
        begin("transition", transition.pos);
        json_.field("name", transition.name);
        list("from", transition.from);
        list("to", transition.to);
        condition("when", *transition.condition);
        json_.close('}');
    }
    void operator()(const SfcAction& action) {
        begin("action", action.pos);
        json_.field("name", action.name);
        if (const auto* st = std::get_if<StBody>(&action.logic)) {
            json_.field("language", "ST");
            statements("statements", st->statements);
        } else if (const auto* ladder = std::get_if<LadderBody>(&action.logic)) {
            json_.field("language", "LADDER");
            rungs(ladder->rungs);
        } else {
            json_.field("language", "FBD");
            networks(std::get<FbdBody>(action.logic).networks);
        }
        json_.close('}');
    }

private:
    void beginBody(const std::string& language, const std::string& name, SourcePos pos) {
        json_.open('{');
        json_.field("language", language);
        json_.field("name", name);
        json_.position(pos);
    }
    template <typename Item>
    void list(const std::string& name, const std::vector<Item>& items) {
        json_.key(name);
        json_.open('[');
        for (const Item& item : items) (*this)(item);
        json_.close(']');
    }
    void condition(const std::string& name, const Expression& expression) {
        json_.key(name);
        std::visit(*this, expression.node);
    }
    // Leaves the key out if there is nothing there, such as a FOR without BY.
    void child(const std::string& name, const StExpressionPtr& expression) {
        if (!expression) return;
        json_.key(name);
        (*this)(*expression);
    }
    void statements(const std::string& name, const StStatements& items) {
        json_.key(name);
        json_.open('[');
        for (const auto& statement : items) {
            json_.open('{');
            json_.position(statement->pos);
            std::visit(*this, statement->node);
            json_.close('}');
        }
        json_.close(']');
    }
    void rungs(const std::vector<Rung>& items) {
        json_.key("rungs");
        json_.open('[');
        for (const Rung& rung : items) {
            if (rung.condition) (*this)(rung);
        }
        json_.close(']');
    }
    void networks(const std::vector<FbdNetwork>& items) { list("networks", items); }

    void begin(const std::string& kind, SourcePos pos) {
        json_.open('{');
        json_.field("kind", kind);
        json_.position(pos);
    }

    JsonWriter& json_;
};

}  // namespace

std::string toJson(const SourceFile& file) {
    JsonWriter json;
    TreeWriter tree(json);
    json.open('{');
    json.key("programs");
    json.open('[');
    for (const Program& program : file.programs) {
        json.open('{');
        json.field("name", program.name);
        json.position(program.pos);
        json.key("variables");
        json.open('[');
        for (const Declaration& declaration : program.declarations) tree(declaration);
        json.close(']');
        json.key("bodies");
        json.open('[');
        for (const Body& body : program.bodies) std::visit(tree, body);
        json.close(']');
        json.close('}');
    }
    json.close(']');
    json.close('}');
    return json.take();
}

}  // namespace atropos
