#include "Engine/3D/Geometry/Mesh3D.hpp"

namespace Sharp::Geometry {

Mesh3D Mesh3D::CreateCube(float size) {
    float h = size * 0.5f;

    // 24 vertices (4 per face for 6 faces, with dedicated normals per face)
    std::vector<Vertex3D> verts = {
        // Front face (+Z) - normal: (0, 0, 1)
        Vertex3D({-h, -h,  h}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}), // 0
        Vertex3D({ h, -h,  h}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}), // 1
        Vertex3D({ h,  h,  h}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f}), // 2
        Vertex3D({-h,  h,  h}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}), // 3

        // Back face (-Z) - normal: (0, 0, -1)
        Vertex3D({ h, -h, -h}, {0.0f, 0.0f, -1.0f}, {0.0f, 0.0f}), // 4
        Vertex3D({-h, -h, -h}, {0.0f, 0.0f, -1.0f}, {1.0f, 0.0f}), // 5
        Vertex3D({-h,  h, -h}, {0.0f, 0.0f, -1.0f}, {1.0f, 1.0f}), // 6
        Vertex3D({ h,  h, -h}, {0.0f, 0.0f, -1.0f}, {0.0f, 1.0f}), // 7

        // Top face (+Y) - normal: (0, 1, 0)
        Vertex3D({-h,  h,  h}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}), // 8
        Vertex3D({ h,  h,  h}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f}), // 9
        Vertex3D({ h,  h, -h}, {0.0f, 1.0f, 0.0f}, {1.0f, 1.0f}), // 10
        Vertex3D({-h,  h, -h}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f}), // 11

        // Bottom face (-Y) - normal: (0, -1, 0)
        Vertex3D({-h, -h, -h}, {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f}), // 12
        Vertex3D({ h, -h, -h}, {0.0f, -1.0f, 0.0f}, {1.0f, 0.0f}), // 13
        Vertex3D({ h, -h,  h}, {0.0f, -1.0f, 0.0f}, {1.0f, 1.0f}), // 14
        Vertex3D({-h, -h,  h}, {0.0f, -1.0f, 0.0f}, {0.0f, 1.0f}), // 15

        // Right face (+X) - normal: (1, 0, 0)
        Vertex3D({ h, -h,  h}, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f}), // 16
        Vertex3D({ h, -h, -h}, {1.0f, 0.0f, 0.0f}, {1.0f, 0.0f}), // 17
        Vertex3D({ h,  h, -h}, {1.0f, 0.0f, 0.0f}, {1.0f, 1.0f}), // 18
        Vertex3D({ h,  h,  h}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f}), // 19

        // Left face (-X) - normal: (-1, 0, 0)
        Vertex3D({-h, -h, -h}, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f}), // 20
        Vertex3D({-h, -h,  h}, {-1.0f, 0.0f, 0.0f}, {1.0f, 0.0f}), // 21
        Vertex3D({-h,  h,  h}, {-1.0f, 0.0f, 0.0f}, {1.0f, 1.0f}), // 22
        Vertex3D({-h,  h, -h}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f})  // 23
    };

    // 36 indices (6 faces * 2 triangles * 3 vertices) CCW winding
    std::vector<uint32_t> inds = {
        0, 1, 2,  0, 2, 3,       // Front
        4, 5, 6,  4, 6, 7,       // Back
        8, 9, 10,  8, 10, 11,    // Top
        12, 13, 14,  12, 14, 15, // Bottom
        16, 17, 18,  16, 18, 19, // Right
        20, 21, 22,  20, 22, 23  // Left
    };

    return Mesh3D(std::move(verts), std::move(inds));
}

Mesh3D Mesh3D::CreatePlane(float width, float depth) {
    float hw = width * 0.5f;
    float hd = depth * 0.5f;

    // 4 vertices lying on the XZ plane with normal pointing Up (+Y)
    std::vector<Vertex3D> verts = {
        Vertex3D({-hw, 0.0f, -hd}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}), // 0
        Vertex3D({ hw, 0.0f, -hd}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f}), // 1
        Vertex3D({ hw, 0.0f,  hd}, {0.0f, 1.0f, 0.0f}, {1.0f, 1.0f}), // 2
        Vertex3D({-hw, 0.0f,  hd}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f})  // 3
    };

    // 6 indices (2 triangles) CCW winding viewed from above
    std::vector<uint32_t> inds = {
        0, 2, 1,
        0, 3, 2
    };

    return Mesh3D(std::move(verts), std::move(inds));
}

} // namespace Sharp::Geometry
