#pragma once

#include "Engine/3D/Geometry/Vertex3D.hpp"
#include "Engine/2D/Renderer/Color.hpp"
#include <vector>
#include <cstdint>
#include <memory>

namespace Sharp::Geometry {

class Mesh3D {
public:
    std::vector<Vertex3D> vertices;
    std::vector<uint32_t> indices;
    struct LODLevel { float maxDistance{50.0f}; std::vector<uint32_t> indices; };
    std::vector<LODLevel> lodLevels;

    // Uma "parte" do modelo: um trecho contíguo do buffer de índices
    // que veio de um mesmo objeto/grupo do arquivo (linhas `o`/`g`
    // do .obj, ou do material quando o arquivo não tem grupos).
    // O editor usa isso para criar um filho "Objeto 3D" por parte:
    // cada filho desenha só o seu trecho (meshPartIndex), e o nó
    // raiz move o modelo inteiro. `indexStart`/`indexCount` são
    // contados em índices (não em triângulos).
    struct Part {
        std::string name;
        size_t indexStart = 0;
        size_t indexCount = 0;
    };
    std::vector<Part> parts;
    void CalculateTangents();
    void AddLOD(float maxDistance, std::vector<uint32_t> lodIndices) { lodLevels.push_back({maxDistance, std::move(lodIndices)}); }
    bool HasLODs() const { return !lodLevels.empty(); }
    size_t GetLODCount() const { return lodLevels.size(); }
    const LODLevel* SelectLOD(float distance) const;
    void GenerateAutoLODs(float lod1Distance=25.0f, float lod2Distance=50.0f);

    Mesh3D() = default;
    Mesh3D(std::vector<Vertex3D> verts, std::vector<uint32_t> inds)
        : vertices(std::move(verts)), indices(std::move(inds)) {}

    [[nodiscard]] size_t GetVertexCount() const noexcept { return vertices.size(); }
    [[nodiscard]] size_t GetIndexCount() const noexcept { return indices.size(); }
    [[nodiscard]] size_t GetTriangleCount() const noexcept { return indices.size() / 3; }

    // Axis-aligned bounds of the mesh in its own (raw OBJ) coordinates.
    // Used by the 3D-model preview to frame the model and by the import
    // flow to fit it to the scene. `valid` is false for an empty mesh.
    struct Bounds {
        Math::Vector3 min{0.0f, 0.0f, 0.0f};
        Math::Vector3 max{0.0f, 0.0f, 0.0f};
        Math::Vector3 center{0.0f, 0.0f, 0.0f};
        Math::Vector3 extent{0.0f, 0.0f, 0.0f};
        float largestExtent = 0.0f;
        bool valid = false;
    };
    [[nodiscard]] Bounds ComputeBounds() const;

    // Uniform scale that makes the mesh `targetHeight` tall, using its
    // height when it is the dominant dimension, otherwise its largest
    // extent (flat models). Returns 1.0 for an empty/degenerate mesh.
    [[nodiscard]] static float ScaleToHeight(const Bounds& bounds, float targetHeight);

    void Clear() {
        vertices.clear();
        indices.clear();
        parts.clear();
    }

    static Mesh3D CreateCube(float size = 1.0f);
    static Mesh3D CreatePlane(float width = 10.0f, float depth = 10.0f);
    static Mesh3D CreateSphere(float radius = 0.5f, int segments = 24, int rings = 16);
    static Mesh3D CreateCylinder(float radius = 0.5f, float height = 1.0f, int segments = 24);
    static Mesh3D CreateCone(float radius = 0.5f, float height = 1.0f, int segments = 24);
    static Mesh3D CreateCapsule(float radius = 0.35f, float height = 1.0f, int segments = 20, int rings = 10);
    static Mesh3D CreateTorus(float majorRadius = 0.6f, float minorRadius = 0.2f,
                              int majorSegments = 32, int minorSegments = 16);
    static Mesh3D CreateDisc(float radius = 0.5f, int segments = 32);
    static Mesh3D CreateCheckerboard(float width = 10.0f, float depth = 10.0f,
                                     int cellsX = 10, int cellsZ = 10,
                                     const Renderer::Color& colorA = Renderer::Color(0.22f, 0.30f, 0.18f, 1.0f),
                                     const Renderer::Color& colorB = Renderer::Color(0.16f, 0.23f, 0.13f, 1.0f));
};

} // namespace Sharp::Geometry

namespace Sharp {
    using Geometry::Mesh3D;
}
