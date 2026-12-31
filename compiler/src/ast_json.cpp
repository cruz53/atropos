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

private:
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
        for (const LadderBody& body : program.bodies) {
            json.open('{');
            json.field("language", "LADDER");
            json.field("name", body.name);
            json.position(body.pos);
            json.key("rungs");
            json.open('[');
            for (const Rung& rung : body.rungs) {
                if (rung.condition) tree(rung);
            }
            json.close(']');
            json.close('}');
        }
        json.close(']');
        json.close('}');
    }
    json.close(']');
    json.close('}');
    return json.take();
}

}  // namespace atropos
