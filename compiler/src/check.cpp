#include "check.h"

#include "semantics.h"

namespace atropos {

namespace {

// std::visit calls the overload for the language of the body.
struct BodyChecker {
    Semantics& semantics;

    void operator()(const LadderBody& body) const { checkLadder(body, semantics); }
    void operator()(const StBody& body) const { checkStructuredText(body, semantics); }
    void operator()(const FbdBody& body) const { checkFunctionBlockDiagram(body, semantics); }
    void operator()(const SfcBody& body) const { checkSequentialFunctionChart(body, semantics); }
};

}  // namespace

void check(const SourceFile& file, Diagnostics& diagnostics) {
    UniqueNames programNames("program name", diagnostics);
    for (const Program& program : file.programs) {
        programNames.add(program.name, program.pos);
        Semantics semantics(program, diagnostics);
        UniqueNames bodyNames("body name", diagnostics);
        for (const Body& body : program.bodies) {
            std::visit([&](const auto& node) { bodyNames.add(node.name, node.pos); }, body);
            std::visit(BodyChecker{semantics}, body);
        }
    }
}

std::set<std::string> writtenVariables(const Program& program) {
    Diagnostics unused;  // Reported when the Program itself is checked.
    Semantics semantics(program, unused);
    for (const Body& body : program.bodies) std::visit(BodyChecker{semantics}, body);
    return semantics.written;
}

}  // namespace atropos
