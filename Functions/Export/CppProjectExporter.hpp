#pragma once

#include <string>

namespace Sharp::Functions {

class CppProjectExporter {
public:
    // Writes an intermediate C++ source and header to Export/.
    // ShScripts code uses the ShRuntime; .shcn scenes become native SceneNode factories.
    [[nodiscard]] static bool ExportProject(
        const std::string& projectPath,
        std::string* outError = nullptr
    );
};

} // namespace Sharp::Functions
