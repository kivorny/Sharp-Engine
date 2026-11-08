#pragma once

#include "Engine/3D/Geometry/Vertex3D.hpp"
#include <vector>
#include <cstdint>
#include <memory>

namespace Sharp::Geometry {

class Mesh3D {
public:
    std::vector<Vertex3D> vertices;
    std::vector<uint32_t> indices;

    Mesh3D() = default;
    Mesh3D(std::vector<Vertex3D> verts, std::vector<uint32_t> inds)
        : vertices(std::move(verts)), indices(std::move(inds)) {}

    [[nodiscard]] size_t GetVertexCount() const noexcept { return vertices.size(); }
    [[nodiscard]] size_t GetIndexCount() const noexcept { return indices.size(); }
    [[nodiscard]] size_t GetTriangleCount() const noexcept { return indices.size() / 3; }

    void Clear() {
        vertices.clear();
        indices.clear();
    }

    static Mesh3D CreateCube(float size = 1.0f);
    static Mesh3D CreatePlane(float width = 10.0f, float depth = 10.0f);
};

} // namespace Sharp::Geometry

namespace Sharp {
    using Geometry::Mesh3D;
}
