// Positions of FBD boxes that the user has moved (spec/function-block-diagram.md 5.1).
//
// A layout is optional and never affects what a program does. It is kept in its own
// file next to the source, so the source stays free of drawing details.
#pragma once

#include <map>
#include <string>

namespace atropos {

struct BoxPosition {
    int x = 0;  // Of the top left corner, from the top left of the network.
    int y = 0;
};

class Layout {
public:
    // Reads the text of a layout file. Lines that make no sense are ignored, because a
    // damaged layout must never keep a program from opening.
    static Layout parse(const std::string& text);
    std::string toText() const;

    bool isEmpty() const { return positions_.empty(); }
    const BoxPosition* find(const std::string& boxKey) const;  // Ignores case.
    void set(const std::string& boxKey, BoxPosition position);
    void clear() { positions_.clear(); }

private:
    struct Entry {
        std::string key;  // As written.
        BoxPosition position;
    };
    std::map<std::string, Entry> positions_;  // Keyed by upper-case name, so sorted.
};

}  // namespace atropos
