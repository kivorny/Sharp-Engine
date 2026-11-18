#pragma once

#include <string>
#include <vector>

namespace Sharp::Scripting {

struct CppTranspileResult {
    bool Success = false;
    std::string Source;
    std::vector<std::string> Diagnostics;
};

class CppTranspiler {
public:
    [[nodiscard]] CppTranspileResult Transpile(
        const std::string& source,
        const std::string& sourceName,
        const std::string& functionName
    ) const;
};

} // namespace Sharp::Scripting
