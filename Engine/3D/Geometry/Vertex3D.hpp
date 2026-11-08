#pragma once

#include "Engine/3D/Math/Vector3.hpp"
#include "Engine/2D/Math/Vector2.hpp"
#include <cstdint>

namespace Sharp::Geometry {

struct Vertex3D {
    Math::Vector3 position{0.0f, 0.0f, 0.0f};
    Math::Vector3 normal{0.0f, 0.0f, 1.0f};
    Math::Vector2 uv{0.0f, 0.0f};
    uint32_t color = 0xFFFFFFFF; // RGBA 0xFFFFFFFF (White)

    constexpr Vertex3D() = default;
    constexpr Vertex3D(const Math::Vector3& pos,
                       const Math::Vector3& norm = {0.0f, 0.0f, 1.0f},
                       const Math::Vector2& texUV = {0.0f, 0.0f},
                       uint32_t col = 0xFFFFFFFF)
        : position(pos), normal(norm), uv(texUV), color(col) {}
};

} // namespace Sharp::Geometry

namespace Sharp {
    using Geometry::Vertex3D;
}
