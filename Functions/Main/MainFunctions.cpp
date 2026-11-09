#include "Functions/Main/MainFunctions.hpp"
#include "Engine/Platform/AndroidAssetManager.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <chrono>
#include <algorithm>

namespace fs = std::filesystem;

namespace Sharp::Functions {

uint64_t MainFunctions::GetCurrentTimestamp() {
    auto now = std::chrono::system_clock::now();
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count()
    );
}

std::string MainFunctions::GetDefaultProjectsDirectory() {
#if defined(__ANDROID__)
    // Standard external primary storage Documents on Android devices
    const char* emulatedDocs = "/storage/emulated/0/Documents/Sharp Projects";
    const char* sdcardDocs = "/sdcard/Documents/Sharp Projects";

    std::error_code ec;
    if (fs::exists("/storage/emulated/0/Documents", ec)) {
        return emulatedDocs;
    }
    if (fs::exists("/sdcard/Documents", ec)) {
        return sdcardDocs;
    }
    return emulatedDocs;
#else
    const char* homeDir = std::getenv("HOME");
#if defined(_WIN32)
    if (!homeDir) {
        homeDir = std::getenv("USERPROFILE");
    }
#endif
    if (homeDir && *homeDir != '\0') {
        fs::path p(homeDir);
        return (p / "Documents" / "Sharp Projects").string();
    }

    // Fallback using current path
    std::error_code ec;
    fs::path cur = fs::current_path(ec);
    if (!ec) {
        return (cur / "Documents" / "Sharp Projects").string();
    }
    return "Documents/Sharp Projects";
#endif
}

bool MainFunctions::ValidateProjectName(const std::string& name, std::string* outError) {
    if (name.empty()) {
        if (outError) *outError = "Project name cannot be empty.";
        return false;
    }

    // Check trimmed spaces
    bool allSpaces = std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return std::isspace(c);
    });
    if (allSpaces) {
        if (outError) *outError = "Project name cannot consist of whitespace only.";
        return false;
    }

    // Invalid filesystem characters: / \ : * ? " < > |
    const std::string invalidChars = "\\/:*?\"<>|";
    for (char c : name) {
        if (invalidChars.find(c) != std::string::npos) {
            if (outError) *outError = std::string("Project name contains invalid character: '") + c + "'";
            return false;
        }
    }

    if (name == "." || name == "..") {
        if (outError) *outError = "Project name cannot be '.' or '..'.";
        return false;
    }

    return true;
}

std::vector<ProjectInfo> MainFunctions::LoadProjectList(const std::string& saveFilePath) {
    std::vector<ProjectInfo> list;
    std::ifstream file(saveFilePath);
    std::stringstream bufferStream;
    std::istream* streamPtr = nullptr;

    if (file.is_open()) {
        streamPtr = &file;
    } else {
        // Fallback to loading from Android APK assets
        std::vector<uint8_t> assetData;
        if (Sharp::Platform::AndroidAssetManager::ReadAsset(saveFilePath, assetData)) {
            bufferStream.write(reinterpret_cast<const char*>(assetData.data()), assetData.size());
            streamPtr = &bufferStream;
        } else {
            return list;
        }
    }

    std::string line;
    ProjectInfo current;
    bool inProject = false;

    while (std::getline(*streamPtr, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#' || line[0] == ';') {
            continue;
        }

        if (line == "[project]") {
            if (inProject) {
                list.push_back(current);
                current = ProjectInfo{};
            }
            inProject = true;
            continue;
        }

        size_t delim = line.find('=');
        if (delim == std::string::npos) {
            continue;
        }

        std::string key = line.substr(0, delim);
        std::string val = line.substr(delim + 1);

        if (key == "name") current.name = val;
        else if (key == "path") current.path = val;
        else if (key == "templateType") current.templateType = val;
        else if (key == "engineVersion") current.engineVersion = val;
        else if (key == "lastModified") {
            try {
                current.lastModified = std::stoull(val);
            } catch (...) {
                current.lastModified = 0;
            }
        }
        else if (key == "description") current.description = val;
    }

    if (inProject && !current.name.empty()) {
        list.push_back(current);
    }

    return list;
}

bool MainFunctions::SaveProjectList(const std::vector<ProjectInfo>& projects, const std::string& saveFilePath) {
    try {
        fs::path p(saveFilePath);
        if (p.has_parent_path()) {
            fs::create_directories(p.parent_path());
        }

        std::ofstream file(saveFilePath, std::ios::trunc);
        if (!file.is_open()) {
            return false;
        }

        file << "# Sharp Engine Projects Registry\n\n";
        for (const auto& proj : projects) {
            file << "[project]\n";
            file << "name=" << proj.name << "\n";
            file << "path=" << proj.path << "\n";
            file << "templateType=" << proj.templateType << "\n";
            file << "engineVersion=" << proj.engineVersion << "\n";
            file << "lastModified=" << proj.lastModified << "\n";
            file << "description=" << proj.description << "\n\n";
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool MainFunctions::CreateNewProject(
    const std::string& name,
    const std::string& targetDir,
    const std::string& templateType,
    std::string* outError
) {
    if (!ValidateProjectName(name, outError)) {
        return false;
    }

    if (templateType != "2D" && templateType != "3D") {
        if (outError) *outError = "Invalid template type (must be '2D' or '3D').";
        return false;
    }

    try {
        fs::path baseDir(targetDir);
        fs::path projPath = baseDir;

        // If targetDir ends with the project name, use targetDir; otherwise append name
        if (projPath.filename().string() != name) {
            projPath = projPath / name;
        }

        // Create main project folder
        fs::create_directories(projPath);

        // Create standard subdirectories: Assets/, Scenes/, Scripts/
        fs::create_directories(projPath / "Assets");
        fs::create_directories(projPath / "Scenes");
        fs::create_directories(projPath / "Scripts");

        // Create ProjectInfo
        ProjectInfo info;
        info.name = name;
        info.path = fs::absolute(projPath).lexically_normal().string();
        info.templateType = templateType;
        info.engineVersion = "0.1.0-alpha";
        info.lastModified = GetCurrentTimestamp();
        info.description = "Sharp Engine " + templateType + " Project";

        // Write project.sharp file
        fs::path projectSharpPath = projPath / "project.sharp";
        std::ofstream pf(projectSharpPath, std::ios::trunc);
        if (!pf.is_open()) {
            if (outError) *outError = "Failed to write project.sharp.";
            return false;
        }
        pf << info.Serialize();
        pf.close();

        // Update Saves/projects.cfg
        std::vector<ProjectInfo> existing = LoadProjectList();
        // Remove if existing path matches
        existing.erase(
            std::remove_if(existing.begin(), existing.end(), [&](const ProjectInfo& item) {
                return item.path == info.path;
            }),
            existing.end()
        );
        // Insert at beginning (most recent)
        existing.insert(existing.begin(), info);
        SaveProjectList(existing);

        return true;
    } catch (const std::exception& e) {
        if (outError) *outError = e.what();
        return false;
    }
}

bool MainFunctions::ImportProject(
    const std::string& projectSharpPath,
    std::vector<ProjectInfo>& outProjects,
    std::string* outError
) {
    try {
        fs::path path(projectSharpPath);
        if (fs::is_directory(path)) {
            path = path / "project.sharp";
        }

        if (!fs::exists(path)) {
            if (outError) *outError = "project.sharp file not found at: " + path.string();
            return false;
        }

        std::ifstream file(path);
        if (!file.is_open()) {
            if (outError) *outError = "Could not open project.sharp at: " + path.string();
            return false;
        }

        ProjectInfo info = ProjectInfo::Deserialize(file);
        if (info.name.empty()) {
            info.name = path.parent_path().filename().string();
        }
        info.path = fs::absolute(path.parent_path()).lexically_normal().string();
        if (info.templateType.empty()) {
            info.templateType = "2D";
        }
        info.lastModified = GetCurrentTimestamp();

        // Check if already in list
        auto it = std::find_if(outProjects.begin(), outProjects.end(), [&](const ProjectInfo& p) {
            return p.path == info.path;
        });

        if (it != outProjects.end()) {
            *it = info; // update
        } else {
            outProjects.insert(outProjects.begin(), info);
        }

        SaveProjectList(outProjects);
        return true;
    } catch (const std::exception& e) {
        if (outError) *outError = e.what();
        return false;
    }
}

bool MainFunctions::RemoveProjectFromList(
    const std::string& projectPath,
    std::vector<ProjectInfo>& projects,
    bool deleteFromDisk
) {
    try {
        fs::path inputPath(projectPath);
        fs::path absPath = fs::absolute(inputPath).lexically_normal();
        fs::path relPath = inputPath.lexically_normal();

        auto it = std::remove_if(projects.begin(), projects.end(), [&](const ProjectInfo& p) {
            fs::path pAbs = fs::absolute(fs::path(p.path)).lexically_normal();
            return pAbs == absPath || p.path == projectPath || p.path == relPath.string();
        });

        bool found = (it != projects.end());
        projects.erase(it, projects.end());

        if (found) {
            SaveProjectList(projects);
        }

        if (deleteFromDisk) {
            if (fs::exists(absPath)) {
                fs::remove_all(absPath);
            } else if (fs::exists(relPath)) {
                fs::remove_all(relPath);
            }
        }

        return true;
    } catch (...) {
        return false;
    }
}

} // namespace Sharp::Functions
