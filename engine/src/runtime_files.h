// The files of runtime/, built into the compiler, so that it can put them beside the code
// that it writes. CMake makes the source from the folder.
#pragma once

#include <string>
#include <vector>

namespace atropos {

struct RuntimeFile {
    const char* path;
    std::vector<const char*> parts;  // Compilers limit how long one text can be.
    std::string text() const {
        std::string whole;
        for (const char* part : parts) whole += part;
        return whole;
    }
};

const std::vector<RuntimeFile>& runtimeFiles();

}  // namespace atropos
