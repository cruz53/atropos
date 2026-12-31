// Reads the Programs that belong to a hardware file: every .atp file in its folder.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "ast.h"
#include "hardware.h"

namespace atropos {

struct ProjectPrograms {
    std::vector<ProgramInterface> programs;
    struct Source {
        std::string path;  // Empty if it has not been saved.
        SourceFile file;
    };
    std::vector<Source> sources;  // The files that they are in, parsed.
    struct Problem {
        std::string fileName;
        std::string message;  // "2 errors", or "could not be read".
    };
    std::vector<Problem> problems;  // Files that need attention first.
};

// 'openFiles' has the text of files that are open in an editor, by full path. It is used
// instead of what is on the disk.
ProjectPrograms readProjectPrograms(const std::string& folder,
                                    const std::map<std::string, std::string>& openFiles = {});

std::string folderOf(const std::string& path);
bool isHardwareFile(const std::string& path);  // By its extension.

}  // namespace atropos
