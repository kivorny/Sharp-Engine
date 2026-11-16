#pragma once

#include <cstdint>
#include <string>
#include <utility>

namespace Sharp::Scripting {

struct SourceLocation {
    std::string File;
    std::uint32_t Line = 0;
    std::uint32_t Column = 0;
    std::uint32_t Offset = 0;

    SourceLocation() = default;
    SourceLocation(std::string file, std::uint32_t line,
                   std::uint32_t column, std::uint32_t offset)
        : File(std::move(file)), Line(line), Column(column), Offset(offset) {}

    bool IsValid() const noexcept { return Line > 0; }

    std::string ToString() const {
        if (!IsValid()) return File.empty() ? "<unknown>" : File;
        return File + ":" + std::to_string(Line) + ":" + std::to_string(Column);
    }
};

} // namespace Sharp::Scripting
