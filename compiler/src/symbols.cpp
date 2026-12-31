#include "symbols.h"

#include <algorithm>
#include <iterator>
#include <vector>

#include "text.h"

namespace atropos {

namespace {

// How many single-letter changes turn one word into the other. A swap of two
// neighboring letters counts as one, since it is such a common typing mistake.
std::size_t editDistance(const std::string& a, const std::string& b) {
    std::vector<std::vector<std::size_t>> cost(a.size() + 1,
                                               std::vector<std::size_t>(b.size() + 1));
    for (std::size_t i = 0; i <= a.size(); ++i) cost[i][0] = i;
    for (std::size_t j = 0; j <= b.size(); ++j) cost[0][j] = j;
    for (std::size_t i = 1; i <= a.size(); ++i) {
        for (std::size_t j = 1; j <= b.size(); ++j) {
            const std::size_t change = a[i - 1] == b[j - 1] ? 0 : 1;
            cost[i][j] = std::min({cost[i - 1][j] + 1, cost[i][j - 1] + 1,
                                   cost[i - 1][j - 1] + change});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) {
                cost[i][j] = std::min(cost[i][j], cost[i - 2][j - 2] + 1);
            }
        }
    }
    return cost[a.size()][b.size()];
}

}  // namespace

Type elementaryType(ElementaryType elementary) {
    Type type;
    type.kind = Type::Kind::Elementary;
    type.elementary = elementary;
    return type;
}

std::string nameOf(const Type& type) {
    if (type.isStep()) return "step";
    if (type.isBlock()) return std::string(type.block->type);
    if (type.isElementary()) return std::string(nameOf(type.elementary));
    return "unknown";
}

std::string withArticle(const std::string& typeName) {
    const bool soundsLikeVowel = typeName == "INT" || typeName == "SR" || typeName == "RS" ||
                                 typeName == "R_TRIG" || typeName == "F_TRIG";
    return (soundsLikeVowel ? "an " : "a ") + typeName;
}

SymbolTable::SymbolTable(const Program& program, Diagnostics& diagnostics)
    : diagnostics_(diagnostics) {
    for (const Declaration& declaration : program.declarations) declare(declaration);
    for (const Body& body : program.bodies) {
        const auto* chart = std::get_if<SfcBody>(&body);
        if (chart == nullptr) continue;
        for (const SfcStep& step : chart->steps) {
            Type type;
            type.kind = Type::Kind::Step;
            const auto [existing, isNew] =
                symbols_.emplace(toUpper(step.name), Symbol{step.name, step.pos, type, false});
            if (!isNew) {
                diagnostics_.error(step.pos, "ATP0301",
                                   "step name '" + step.name + "' is already used on line " +
                                       std::to_string(existing->second.pos.line));
            }
        }
    }
}

void SymbolTable::declare(const Declaration& declaration) {
    const Type type = declaredType(declaration);

    if (declaration.initialValue && type.isBlock()) {
        diagnostics_.error(declaration.typePos, "ATP0409",
                           withArticle(nameOf(type)) + " cannot have an initial value");
    } else if (declaration.initialValue && type.isElementary()) {
        const LiteralProblem problem = checkLiteral(*declaration.initialValue, type.elementary);
        if (!problem.id.empty()) {
            diagnostics_.error(positionOf(*declaration.initialValue), problem.id, problem.message);
        }
    }

    for (const Reference& name : declaration.names) {
        const auto [existing, isNew] =
            symbols_.emplace(toUpper(name.name), Symbol{name.name, name.pos, type, false});
        if (!isNew) {
            diagnostics_.error(name.pos, "ATP0301",
                               "variable '" + name.name + "' is already declared on line " +
                                   std::to_string(existing->second.pos.line));
        }
    }
}

Type SymbolTable::declaredType(const Declaration& declaration) {
    Type type;
    if (findElementaryType(declaration.typeName, type.elementary)) {
        type.kind = Type::Kind::Elementary;
    } else if ((type.block = findStandardFunctionBlock(declaration.typeName)) != nullptr) {
        type.kind = Type::Kind::Block;
    } else {
        diagnostics_.error(declaration.typePos, "ATP0402",
                           "'" + declaration.typeName +
                               "' is not a known type; user-defined types are not supported yet");
    }
    return type;
}

std::string SymbolTable::suggestionFor(const std::string& name) const {
    if (name.size() < 3 || name.size() > 100) return "";
    std::size_t best = name.size() < 6 ? 2 : 3;  // Closer than this.
    std::string suggestion;
    for (const auto& [key, symbol] : symbols_) {
        const std::size_t longer = std::max(key.size(), name.size());
        const std::size_t shorter = std::min(key.size(), name.size());
        if (longer - shorter >= best) continue;
        const std::size_t distance = editDistance(name, key);
        if (distance < best) {
            best = distance;
            suggestion = symbol.name;
        }
    }
    return suggestion.empty() ? "" : "; did you mean '" + suggestion + "'?";
}

Type SymbolTable::resolve(const Reference& reference) {
    const std::size_t dot = reference.name.find('.');
    const std::string base = reference.name.substr(0, dot);
    const std::string key = toUpper(base);

    const auto found = symbols_.find(key);
    if (found == symbols_.end()) {
        // Once per name: one missing declaration should not bury everything else.
        const auto coming = comingWires_.find(key);
        if (coming != comingWires_.end()) {
            diagnostics_.error(reference.pos, "ATP0306",
                               "wire '" + base + "' is not created until line " +
                                   std::to_string(coming->second) +
                                   "; a wire can only be used below that line");
            return {};
        }
        if (reported_.insert(key).second) {
            diagnostics_.error(reference.pos, "ATP0401",
                               "'" + base + "' is not declared" + suggestionFor(key));
        }
        return {};
    }

    const Type type = found->second.type;
    if (dot == std::string::npos || type.isUnknown()) return type;

    const std::string member = reference.name.substr(dot + 1);
    if (type.isStep() && sameName(member, "X")) return elementaryType(ElementaryType::Bool);
    if (type.isStep() && sameName(member, "T")) return elementaryType(ElementaryType::Time);
    const Pin* pin = type.isBlock() ? type.block->findPin(member) : nullptr;
    if (pin == nullptr) {
        diagnostics_.error(reference.pos, "ATP0406",
                           "'" + base + "' is " + withArticle(nameOf(type)) + " and has no member '" +
                               member + "'");
        return {};
    }
    return elementaryType(pin->type);
}

void SymbolTable::beginNetwork(const FbdNetwork& network) {
    comingWires_.clear();
    for (const FbdStatement& statement : network.statements) {
        if (const auto* wire = std::get_if<FbdWire>(&statement.node)) {
            comingWires_.emplace(toUpper(wire->name), statement.pos.line);
        }
    }
}

void SymbolTable::addWire(const std::string& name, SourcePos pos, const Type& type) {
    const auto [existing, isNew] = symbols_.emplace(toUpper(name), Symbol{name, pos, type, true});
    if (!isNew) {
        diagnostics_.error(pos, "ATP0301",
                           "wire name '" + name + "' is already used on line " +
                               std::to_string(existing->second.pos.line));
    }
}

void SymbolTable::endNetwork() {
    comingWires_.clear();
    for (auto symbol = symbols_.begin(); symbol != symbols_.end();) {
        symbol = symbol->second.isWire ? symbols_.erase(symbol) : std::next(symbol);
    }
}

bool SymbolTable::isWire(const std::string& name) const {
    const auto found = symbols_.find(toUpper(name));
    return found != symbols_.end() && found->second.isWire;
}

}  // namespace atropos
