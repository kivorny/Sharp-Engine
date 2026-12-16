#pragma once
#include "Engine/3D/Geometry/Mesh3D.hpp"
#include "Engine/3D/Math/Matrix4x4.hpp"

namespace Sharp::Renderer {
struct ShadowCaster3D {
    const Geometry::Mesh3D* mesh = nullptr;
    Math::Matrix4x4 modelMatrix;
    size_t indexStart = 0;
    size_t indexCount = 0;
};
} // namespace Sharp::Renderer
