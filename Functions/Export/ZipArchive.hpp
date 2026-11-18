#pragma once

#include <string>

namespace Sharp::Functions {

[[nodiscard]] bool CreateZipFromDirectory(
    const std::string& directory,
    const std::string& archivePath,
    std::string* outError = nullptr
);

} // namespace Sharp::Functions
