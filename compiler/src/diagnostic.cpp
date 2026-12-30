#include "diagnostic.h"

#include <algorithm>

namespace atropos {

void Diagnostics::error(SourcePos pos, const std::string& id, const std::string& message) {
    items_.push_back({pos, Severity::Error, id, message});
    ++errorCount_;
}

void Diagnostics::warning(SourcePos pos, const std::string& id, const std::string& message) {
    items_.push_back({pos, Severity::Warning, id, message});
    ++warningCount_;
}

std::vector<Diagnostic> Diagnostics::sorted() const {
    std::vector<Diagnostic> result = items_;
    // stable_sort keeps the reporting order for diagnostics at the same position,
    // so output is identical on every run and every platform.
    std::stable_sort(result.begin(), result.end(), [](const Diagnostic& a, const Diagnostic& b) {
        if (a.pos.line != b.pos.line) return a.pos.line < b.pos.line;
        return a.pos.column < b.pos.column;
    });
    return result;
}

std::string format(const std::string& fileName, const Diagnostic& d) {
    const char* severity = d.severity == Severity::Error ? "error" : "warning";
    return fileName + ":" + std::to_string(d.pos.line) + ":" + std::to_string(d.pos.column) + ": " +
           severity + " " + d.id + ": " + d.message;
}

}  // namespace atropos
