#include "project.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <utility>

#include "frontend.h"
#include "text.h"

namespace atropos {

namespace fs = std::filesystem;

std::string folderOf(const std::string& path) {
    std::error_code error;
    const fs::path full = fs::absolute(fs::u8path(path), error);
    return (error ? fs::u8path(path) : full).parent_path().u8string();
}

bool isHardwareFile(const std::string& path) {
    return sameName(fs::u8path(path).extension().u8string(),
                    "." + std::string(kHardwareExtension));
}

ProjectPrograms readProjectPrograms(const std::string& folder,
                                    const std::map<std::string, std::string>& openFiles) {
    ProjectPrograms result;
    std::error_code error;
    std::vector<fs::path> paths;
    for (fs::directory_iterator entry(fs::u8path(folder), error), end; !error && entry != end;
         entry.increment(error)) {
        if (sameName(entry->path().extension().u8string(), ".atp")) paths.push_back(entry->path());
    }
    // The order of a folder differs between systems.
    std::sort(paths.begin(), paths.end());

    for (const fs::path& path : paths) {
        const std::string name = path.filename().u8string();
        std::string text;
        const auto isOpen = [&path](const auto& file) {
            std::error_code ignored;
            return fs::equivalent(fs::u8path(file.first), path, ignored) && !ignored;
        };
        const auto open = std::find_if(openFiles.begin(), openFiles.end(), isOpen);
        if (open != openFiles.end()) {
            text = open->second;
        } else {
            std::ifstream input(path, std::ios::binary);
            if (!input) {
                result.problems.push_back({name, "it could not be read"});
                continue;
            }
            text.assign(std::istreambuf_iterator<char>(input), {});
        }
        Diagnostics diagnostics;
        SourceFile file = analyze(text, diagnostics);
        if (diagnostics.hasErrors()) {
            const int count = diagnostics.errorCount();
            result.problems.push_back(
                {name, "it has " + std::to_string(count) + (count == 1 ? " error" : " errors")});
        }
        for (ProgramInterface& program : programInterfaces(file, name)) {
            result.programs.push_back(std::move(program));
        }
        result.sources.push_back({path.u8string(), std::move(file)});
    }
    return result;
}

}  // namespace atropos
