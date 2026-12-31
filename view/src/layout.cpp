#include "layout.h"

#include <algorithm>
#include <sstream>

#include "text.h"

namespace atropos {

namespace {

// Far larger than any real drawing. Keeps a damaged file from producing one.
constexpr int kMaxPosition = 20000;

}  // namespace

Layout Layout::parse(const std::string& text) {
    Layout layout;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream words(line);
        std::string key;
        BoxPosition position;
        // Only a '#' at the start is a comment. "Out#2" is a box.
        if (words >> key >> position.x >> position.y && key.front() != '#') {
            layout.set(key, position);
        }
    }
    return layout;
}

std::string Layout::toText() const {
    std::string text =
        "# Where FBD boxes were moved to by hand: program.body.network.box, x, y.\n"
        "# This only affects the drawing. Delete a line, or the file, to go back to\n"
        "# automatic placement.\n";
    for (const auto& [upper, entry] : positions_) {
        text += entry.key + " " + std::to_string(entry.position.x) + " " +
                std::to_string(entry.position.y) + "\n";
    }
    return text;
}

const BoxPosition* Layout::find(const std::string& boxKey) const {
    if (positions_.empty()) return nullptr;
    const auto found = positions_.find(toUpper(boxKey));
    return found == positions_.end() ? nullptr : &found->second.position;
}

void Layout::set(const std::string& boxKey, BoxPosition position) {
    position.x = std::clamp(position.x, 0, kMaxPosition);
    position.y = std::clamp(position.y, 0, kMaxPosition);
    positions_[toUpper(boxKey)] = Entry{boxKey, position};
}

}  // namespace atropos
