// Reads the Programs that belong to a hardware file: every .atp file in its folder.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "hardware.h"

namespace atropos {

struct ProjectPrograms {
    std::vector<ProgramInterface> programs;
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
