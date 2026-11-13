#pragma once

#include <string>
#include <cstdint>
#include <sstream>
#include <iostream>

namespace Sharp::Functions {

struct ProjectInfo {
    std::string name;
    std::string path;
    std::string templateType = "2D + 3D"; // Default: Unified 2D + 3D engine project (like Godot)
    bool supports2D = true;              // All Sharp Engine projects support 2D
    bool supports3D = true;              // All Sharp Engine projects support 3D
    std::string engineVersion = "0.1.0-alpha";
    uint64_t lastModified = 0;
    std::string description;
    std::string mainScene; // Relative path of the main scene (ex: "Scenes/Cena2D.shcn")

    // Serialize to simple key=value format for project.sharp
    std::string Serialize() const {
        std::ostringstream ss;
        ss << "name=" << name << "\n";
        ss << "path=" << path << "\n";
        ss << "templateType=" << templateType << "\n";
        ss << "supports2D=" << (supports2D ? "true" : "false") << "\n";
        ss << "supports3D=" << (supports3D ? "true" : "false") << "\n";
        ss << "engineVersion=" << engineVersion << "\n";
        ss << "lastModified=" << lastModified << "\n";
        ss << "description=" << description << "\n";
        ss << "mainScene=" << mainScene << "\n";
        return ss.str();
    }

    // Deserialize from key=value stream or lines
    static ProjectInfo Deserialize(std::istream& is) {
        ProjectInfo info;
        std::string line;
        while (std::getline(is, line)) {
            // Trim carriage returns
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (line.empty() || line[0] == '#' || line[0] == ';') {
                continue;
            }
            size_t delim = line.find('=');
            if (delim == std::string::npos) {
                continue;
            }
            std::string key = line.substr(0, delim);
            std::string val = line.substr(delim + 1);

            if (key == "name") info.name = val;
            else if (key == "path") info.path = val;
            else if (key == "templateType") info.templateType = val;
            else if (key == "supports2D") info.supports2D = (val == "true" || val == "1");
            else if (key == "supports3D") info.supports3D = (val == "true" || val == "1");
            else if (key == "engineVersion") info.engineVersion = val;
            else if (key == "lastModified") {
                try {
                    info.lastModified = std::stoull(val);
                } catch (...) {
                    info.lastModified = 0;
                }
            }
            else if (key == "description") info.description = val;
            else if (key == "mainScene") info.mainScene = val;
        }

        // Like Godot and modern game engines, projects support both 2D and 3D
        // If legacy project template was "2D" or "3D", retain it as starter focus while enabling both
        if (info.templateType.empty()) {
            info.templateType = "2D + 3D";
        }
        return info;
    }

    static ProjectInfo FromString(const std::string& str) {
        std::istringstream ss(str);
        return Deserialize(ss);
    }
};

} // namespace Sharp::Functions
