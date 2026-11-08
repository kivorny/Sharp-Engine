#pragma once

#include "Functions/Main/ProjectData.hpp"
#include <vector>
#include <string>

namespace Sharp::Functions {

class MainFunctions {
public:
    // Loads saved project list from file (default: "Saves/projects.cfg")
    static std::vector<ProjectInfo> LoadProjectList(const std::string& saveFilePath = "Saves/projects.cfg");

    // Saves the project list to file
    static bool SaveProjectList(const std::vector<ProjectInfo>& projects, const std::string& saveFilePath = "Saves/projects.cfg");

    // Creates a new project in targetDir with subfolders Assets/, Scenes/, Scripts/ and a project.sharp file.
    // Also adds the newly created project to Saves/projects.cfg.
    static bool CreateNewProject(
        const std::string& name,
        const std::string& targetDir,
        const std::string& templateType,
        std::string* outError = nullptr
    );

    // Imports an existing project given its project.sharp file or its directory path.
    // Adds it to outProjects if valid and saves to Saves/projects.cfg.
    static bool ImportProject(
        const std::string& projectSharpPath,
        std::vector<ProjectInfo>& outProjects,
        std::string* outError = nullptr
    );

    // Removes a project from the given list and optionally deletes its folder from disk.
    // Updates Saves/projects.cfg.
    static bool RemoveProjectFromList(
        const std::string& projectPath,
        std::vector<ProjectInfo>& projects,
        bool deleteFromDisk = false
    );

    // Validates project name: must be non-empty and cannot contain invalid filesystem characters (\, /, :, *, ?, ", <, >, |).
    static bool ValidateProjectName(const std::string& name, std::string* outError = nullptr);

    // Utility to get current timestamp in seconds
    static uint64_t GetCurrentTimestamp();
};

} // namespace Sharp::Functions
