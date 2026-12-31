#include "settings.h"

#include <filesystem>
#include <sstream>
#include <vector>

#include "text.h"

namespace atropos {

namespace {

constexpr IntegerOverflow kOverflowChoices[] = {IntegerOverflow::Wrap, IntegerOverflow::Hold,
                                                IntegerOverflow::Fault};

std::string trim(const std::string& text) {
    const char* const spaces = " \t\r\n";
    const std::size_t start = text.find_first_not_of(spaces);
    if (start == std::string::npos) return "";
    return text.substr(start, text.find_last_not_of(spaces) - start + 1);
}

std::string withoutComment(const std::string& line) { return trim(line.substr(0, line.find('#'))); }

// "[execution]" gives "execution". Anything else gives "".
std::string sectionName(const std::string& content) {
    if (content.size() < 2 || content.front() != '[' || content.back() != ']') return "";
    return trim(content.substr(1, content.size() - 2));
}

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream stream(text);
    for (std::string line; std::getline(stream, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

}  // namespace

std::string_view nameOf(IntegerOverflow value) {
    switch (value) {
        case IntegerOverflow::Hold: return "hold";
        case IntegerOverflow::Fault: return "fault";
        case IntegerOverflow::Wrap: break;
    }
    return "wrap";
}

ProjectSettings parseSettings(const std::string& text, Diagnostics& diagnostics) {
    ProjectSettings settings;
    std::string section;
    int number = 0;
    for (const std::string& line : splitLines(text)) {
        const SourcePos pos{++number, 1};
        const std::string content = withoutComment(line);
        if (content.empty()) continue;
        if (!sectionName(content).empty()) {
            section = sectionName(content);
            continue;
        }
        const std::size_t equals = content.find('=');
        if (equals == std::string::npos) {
            diagnostics.error(pos, "ATP0601", "expected [section] or name = value");
            continue;
        }
        const std::string key = trim(content.substr(0, equals));
        const std::string value = trim(content.substr(equals + 1));
        if (sameName(section, "execution") && sameName(key, "integer_overflow")) {
            bool isKnown = false;
            for (IntegerOverflow choice : kOverflowChoices) {
                if (!sameName(value, nameOf(choice))) continue;
                settings.integerOverflow = choice;
                isKnown = true;
            }
            if (!isKnown) {
                diagnostics.error(pos, "ATP0602",
                                  "integer_overflow must be wrap, hold, or fault");
            }
        } else {
            // An error, because a misspelled setting would otherwise do nothing silently.
            diagnostics.error(pos, "ATP0603",
                              "there is no setting named '" + key + "' in [" + section + "]");
        }
    }
    return settings;
}

std::string withSetting(const std::string& text, const std::string& section,
                        const std::string& key, const std::string& value) {
    std::vector<std::string> lines = splitLines(text);
    const std::string setting = key + " = " + value;
    std::string current;
    std::size_t insertAt = lines.size();
    bool hasSection = false;
    bool isDone = false;
    for (std::size_t i = 0; i < lines.size() && !isDone; ++i) {
        const std::string content = withoutComment(lines[i]);
        if (!sectionName(content).empty()) {
            current = sectionName(content);
            if (sameName(current, section)) {
                hasSection = true;
                insertAt = i + 1;
            }
        } else if (sameName(current, section) &&
                   sameName(trim(content.substr(0, content.find('='))), key)) {
            const std::size_t comment = lines[i].find('#');
            lines[i] = setting +
                       (comment == std::string::npos ? "" : "  " + lines[i].substr(comment));
            isDone = true;
        }
    }
    if (!isDone && hasSection) {
        lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(insertAt), setting);
    } else if (!isDone) {
        if (!lines.empty()) lines.push_back("");
        lines.push_back("[" + section + "]");
        lines.push_back(setting);
    }
    std::string result;
    for (const std::string& line : lines) result += line + "\n";
    return result;
}

std::string findProjectFile(const std::string& sourcePath) {
    namespace fs = std::filesystem;
    std::error_code error;  // A folder that cannot be read is treated as empty.
    fs::path folder = fs::absolute(fs::u8path(sourcePath), error).parent_path();
    while (!error && !folder.empty()) {
        const fs::path candidate = folder / std::string(kProjectFileName);
        if (fs::is_regular_file(candidate, error)) return candidate.u8string();
        error.clear();
        if (folder == folder.parent_path()) break;
        folder = folder.parent_path();
    }
    return "";
}

}  // namespace atropos
