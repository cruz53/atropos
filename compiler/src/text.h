// Case handling. Names and keywords are case-insensitive, as in IEC 61131-3:
// StartPB and STARTPB are the same name (spec/language.md section 3.4).
#pragma once

#include <string>
#include <string_view>

namespace atropos {

// ASCII only, which is all that names may contain.
inline std::string toUpper(std::string_view text) {
    std::string result(text);
    for (char& c : result) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    return result;
}

inline bool sameName(std::string_view a, std::string_view b) { return toUpper(a) == toUpper(b); }

}  // namespace atropos
