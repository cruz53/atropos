// Diagnostics: every message the compiler reports about source text.
#pragma once

#include <string>
#include <vector>

namespace atropos {

// A position in the source file. Lines and columns start at 1.
// Columns count characters, not bytes.
struct SourcePos {
    int line = 1;
    int column = 1;
};

enum class Severity { Warning, Error };

struct Diagnostic {
    SourcePos pos;
    Severity severity;
    std::string id;  // Stable identifier such as "ATP0201".
    std::string message;
};

// Collects diagnostics while a file is processed.
class Diagnostics {
public:
    void error(SourcePos pos, const std::string& id, const std::string& message);
    void warning(SourcePos pos, const std::string& id, const std::string& message);

    bool hasErrors() const { return errorCount_ > 0; }
    int errorCount() const { return errorCount_; }
    int warningCount() const { return warningCount_; }

    // All diagnostics, in source order.
    std::vector<Diagnostic> sorted() const;

private:
    std::vector<Diagnostic> items_;
    int errorCount_ = 0;
    int warningCount_ = 0;
};

// "file:line:column: error ATP0201: message"
std::string format(const std::string& fileName, const Diagnostic& diagnostic);

}  // namespace atropos
