// What the test files share.
#pragma once

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

inline int failures = 0;
inline int passed = 0;

inline void expectEqual(const std::string& what, const std::string& actual,
                        const std::string& expected) {
    if (actual == expected) {
        ++passed;
        return;
    }
    ++failures;
    std::cerr << "FAIL " << what << "\n  expected: " << expected << "\n  actual:   " << actual
              << "\n";
}

inline std::string readText(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}

void testSimulation(const std::filesystem::path& root);
