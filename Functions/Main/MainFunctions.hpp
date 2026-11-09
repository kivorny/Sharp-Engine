#pragma once

#include "Functions/Main/ProjectData.hpp"
#include <vector>
#include <string>

namespace Sharp::Functions {

class MainFunctions {
public:
    // Loads saved project list from file (default: "Saves/projects.cfg")
    // If autoScanProjectsDir is true, automatically scans GetDefaultProjectsDirectory()
    // and merges any detected projects into the list.
    static std::vector<ProjectInfo> LoadProjectList(const std::string& saveFilePath = "Saves/projects.cfg", bool autoScanProjectsDir = true);

    // Saves the project list to file
    static bool SaveProjectList(const std::vector<ProjectInfo>& projects, const std::string& saveFilePath = "Saves/projects.cfg");

    // Scans a folder (defaults to GetDefaultProjectsDirectory()) for project folders containing project.sharp,
    // imports any discovered projects into the existing list, and updates Saves/projects.cfg.
    // Returns the number of newly discovered projects.
    static size_t ScanProjectsDirectory(
        std::vector<ProjectInfo>& projects,
        const std::string& directoryPath = "",
        const std::string& saveFilePath = "Saves/projects.cfg"
    );

    // Creates a new unified project in targetDir with subfolders Assets/, Scenes/, Scripts/ and a project.sharp file.
    // Sharp Engine is a unified engine like Godot: every project natively supports both 2D and 3D simultaneously.
    // No template choice is required.
    // Also adds the newly created project to Saves/projects.cfg.
    static bool CreateNewProject(
        const std::string& name,
        const std::string& targetDir,
        std::string* outError = nullptr
    );

    // Overload for backwards compatibility allowing optional templateType string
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

    // Returns the standard default projects directory: Documents/Sharp Projects
    // On Android: /storage/emulated/0/Documents/Sharp Projects (or fallback to /sdcard/Documents/Sharp Projects)
    // On Desktop: $HOME/Documents/Sharp Projects (or fallback to current working directory/Documents/Sharp Projects)
    static std::string GetDefaultProjectsDirectory();
};

} // namespace Sharp::Functions
