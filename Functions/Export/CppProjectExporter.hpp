#pragma once

#include <string>

namespace Sharp::Functions {

enum class ExportPlatform {
    Android,
    Windows,
    Linux
};

class CppProjectExporter {
public:
    // Writes generated sources and build files to an external output directory.
    [[nodiscard]] static bool ExportProject(
        const std::string& projectPath,
        const std::string& outputDirectory,
        std::string* outError = nullptr
    );

    [[nodiscard]] static bool BuildProject(
        const std::string& projectPath,
        ExportPlatform platform,
        const std::string& outputDirectory,
        std::string* outApplicationPath = nullptr,
        std::string* outError = nullptr
    );
};

} // namespace Sharp::Functions
