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

std::vector<ProjectInfo> MainFunctions::LoadProjectList(const std::string& saveFilePath, bool autoScanProjectsDir) {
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
        }
    }

    if (streamPtr) {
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
            else if (key == "supports2D") current.supports2D = (val == "true" || val == "1");
            else if (key == "supports3D") current.supports3D = (val == "true" || val == "1");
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
    }

    // Automatically scan the default Sharp Projects folder on disk
    if (autoScanProjectsDir) {
        ScanProjectsDirectory(list, GetDefaultProjectsDirectory(), saveFilePath);
    }

    return list;
}

size_t MainFunctions::ScanProjectsDirectory(
    std::vector<ProjectInfo>& projects,
    const std::string& directoryPath,
    const std::string& saveFilePath
) {
    std::string targetDir = directoryPath.empty() ? GetDefaultProjectsDirectory() : directoryPath;
    std::error_code ec;

    if (!fs::exists(targetDir, ec) || !fs::is_directory(targetDir, ec)) {
        return 0;
    }

    size_t newCount = 0;
    bool listModified = false;

    for (const auto& entry : fs::directory_iterator(targetDir, ec)) {
        if (!entry.is_directory(ec)) {
            continue;
        }

        fs::path folderPath = entry.path();
        fs::path projectSharp = folderPath / "project.sharp";
        fs::path normPath = fs::absolute(folderPath).lexically_normal();

        // Check if this path is already tracked in our list
        auto it = std::find_if(projects.begin(), projects.end(), [&](const ProjectInfo& p) {
            fs::path pNorm = fs::absolute(fs::path(p.path)).lexically_normal();
            return pNorm == normPath || p.path == folderPath.string();
        });

        if (fs::exists(projectSharp, ec)) {
            // Read existing project.sharp
            std::ifstream pf(projectSharp);
            if (pf.is_open()) {
                ProjectInfo info = ProjectInfo::Deserialize(pf);
                if (info.name.empty()) {
                    info.name = folderPath.filename().string();
                }
                info.path = normPath.string();
                if (info.templateType.empty()) {
                    info.templateType = "2D + 3D";
                }
                if (info.lastModified == 0) {
                    auto ftime = fs::last_write_time(projectSharp, ec);
                    if (!ec) {
                        auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                            ftime - fs::file_time_type::clock::now() + std::chrono::system_clock::now()
                        );
                        info.lastModified = static_cast<uint64_t>(
                            std::chrono::duration_cast<std::chrono::seconds>(sctp.time_since_epoch()).count()
                        );
                    } else {
                        info.lastModified = GetCurrentTimestamp();
                    }
                }

                if (it != projects.end()) {
                    *it = info; // update in place
                } else {
                    projects.push_back(info);
                    newCount++;
                }
                listModified = true;
            }
        } else {
            // Found a folder in Documents/Sharp Projects without project.sharp.
            // Check if it has game assets, scenes, or standard project layout,
            // or generate standard project.sharp so it becomes a valid Sharp Engine project.
            std::string folderName = folderPath.filename().string();
            if (folderName != "." && folderName != ".." && !folderName.empty()) {
                ProjectInfo autoInfo;
                autoInfo.name = folderName;
                autoInfo.path = normPath.string();
                autoInfo.templateType = "2D + 3D";
                autoInfo.supports2D = true;
                autoInfo.supports3D = true;
                autoInfo.engineVersion = "0.1.0-alpha";
                autoInfo.lastModified = GetCurrentTimestamp();
                autoInfo.description = "Sharp Engine Unified Project";

                // Create subfolders if missing
                fs::create_directories(folderPath / "Assets", ec);
                fs::create_directories(folderPath / "Assets" / "3D", ec);
                fs::create_directories(folderPath / "Assets" / "Images", ec);
                fs::create_directories(folderPath / "Assets" / "Videos", ec);
                fs::create_directories(folderPath / "Assets" / "Audio", ec);
                fs::create_directories(folderPath / "Assets" / "Fonts", ec);
                fs::create_directories(folderPath / "Scenes", ec);
                fs::create_directories(folderPath / "Scripts", ec);

                // Write project.sharp
                std::ofstream pf(projectSharp, std::ios::trunc);
                if (pf.is_open()) {
                    pf << autoInfo.Serialize();
                    pf.close();
                }

                if (it != projects.end()) {
                    *it = autoInfo;
                } else {
                    projects.push_back(autoInfo);
                    newCount++;
                }
                listModified = true;
            }
        }
    }

    if (listModified && !saveFilePath.empty()) {
        SaveProjectList(projects, saveFilePath);
    }

    return newCount;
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
            file << "supports2D=" << (proj.supports2D ? "true" : "false") << "\n";
            file << "supports3D=" << (proj.supports3D ? "true" : "false") << "\n";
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
    std::string* outError
) {
    return CreateNewProject(name, targetDir, "2D + 3D", outError);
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

    try {
        fs::path baseDir(targetDir);
        fs::path projPath = baseDir;

        // If targetDir ends with the project name, use targetDir; otherwise append name
        if (projPath.filename().string() != name) {
            projPath = projPath / name;
        }

        // Create main project folder
        fs::create_directories(projPath);

        // Create standard subdirectories: Assets/ (with 3D, Images, Videos, Audio, Fonts), Scenes/, Scripts/
        fs::create_directories(projPath / "Assets");
        fs::create_directories(projPath / "Assets" / "3D");
        fs::create_directories(projPath / "Assets" / "Images");
        fs::create_directories(projPath / "Assets" / "Videos");
        fs::create_directories(projPath / "Assets" / "Audio");
        fs::create_directories(projPath / "Assets" / "Fonts");
        fs::create_directories(projPath / "Scenes");
        fs::create_directories(projPath / "Scripts");

        // .nomedia: imagens do projeto nao aparecem na galeria do usuario.
        {
            std::ofstream nomedia(projPath / ".nomedia", std::ios::binary | std::ios::trunc);
        }

        // Create ProjectInfo - unified 2D & 3D (like Godot: both 2D and 3D are always natively available)
        ProjectInfo info;
        info.name = name;
        info.path = fs::absolute(projPath).lexically_normal().string();
        info.templateType = templateType.empty() ? "2D + 3D" : templateType;
        info.supports2D = true;
        info.supports3D = true;
        info.engineVersion = "0.1.0-alpha";
        info.lastModified = GetCurrentTimestamp();
        info.description = "Sharp Engine Project";

        // Write project.sharp file
        fs::path projectSharpPath = projPath / "project.sharp";
        std::ofstream pf(projectSharpPath, std::ios::trunc);
        if (!pf.is_open()) {
            if (outError) *outError = "Failed to write project.sharp.";
            return false;
        }
        pf << info.Serialize();
        pf.close();

        // Create default icon.png from engine logo (Logo/logo.png)
        fs::path iconPath = projPath / "icon.png";
        std::vector<uint8_t> logoBytes;

        // Try reading via Android AssetManager first (if on Android or assets available)
        if (!Sharp::Platform::AndroidAssetManager::ReadAsset("Logo/logo.png", logoBytes)) {
            Sharp::Platform::AndroidAssetManager::ReadAsset("logo/logo.png", logoBytes);
        }

        // Try reading via filesystem (Desktop / relative path)
        if (logoBytes.empty()) {
            const char* candidatePaths[] = { "Logo/logo.png", "logo/logo.png" };
            for (const char* cp : candidatePaths) {
                std::ifstream logoFile(cp, std::ios::binary | std::ios::ate);
                if (logoFile.is_open()) {
                    std::streamsize size = logoFile.tellg();
                    if (size > 0) {
                        logoFile.seekg(0, std::ios::beg);
                        logoBytes.resize(static_cast<size_t>(size));
                        if (logoFile.read(reinterpret_cast<char*>(logoBytes.data()), size)) {
                            break;
                        }
                        logoBytes.clear();
                    }
                }
            }
        }

        // Fallback: minimal valid 1x1 RGBA PNG if logo file is not found
        if (logoBytes.empty()) {
            static const uint8_t minimalPng[] = {
                0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, // PNG signature
                0x00, 0x00, 0x00, 0x0D,                         // IHDR length
                0x49, 0x48, 0x44, 0x52,                         // IHDR
                0x00, 0x00, 0x00, 0x01,                         // width = 1
                0x00, 0x00, 0x00, 0x01,                         // height = 1
                0x08, 0x06, 0x00, 0x00, 0x00,                   // 8-bit RGBA
                0x1F, 0x15, 0xC4, 0x89,                         // IHDR CRC
                0x00, 0x00, 0x00, 0x0D,                         // IDAT length
                0x49, 0x44, 0x41, 0x54,                         // IDAT
                0x78, 0x9C, 0x63, 0x60, 0x60, 0x60, 0x60, 0x00,
                0x00, 0x00, 0x05, 0x00, 0x01,                   // zlib stream
                0xa7, 0x34, 0xdb, 0xbc,                         // IDAT CRC
                0x00, 0x00, 0x00, 0x00,                         // IEND length
                0x49, 0x45, 0x4E, 0x44,                         // IEND
                0xAE, 0x42, 0x60, 0x82                          // IEND CRC
            };
            logoBytes.assign(minimalPng, minimalPng + sizeof(minimalPng));
        }

        std::ofstream iconFile(iconPath, std::ios::binary | std::ios::trunc);
        if (iconFile.is_open() && !logoBytes.empty()) {
            iconFile.write(reinterpret_cast<const char*>(logoBytes.data()), logoBytes.size());
            iconFile.close();
        }

        // Update Saves/projects.cfg
        std::vector<ProjectInfo> existing = LoadProjectList("Saves/projects.cfg", false);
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
            info.templateType = "2D + 3D";
        }
        info.supports2D = true;
        info.supports3D = true;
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
