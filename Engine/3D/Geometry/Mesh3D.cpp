#include "Engine/3D/Geometry/Mesh3D.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Sharp::Geometry {

void Mesh3D::CalculateTangents() {
    for (auto& v : vertices) { v.tangent = {0.0f,0.0f,0.0f}; v.bitangent = {0.0f,0.0f,0.0f}; }
    for (size_t i=0; i+2<indices.size(); i+=3) {
        uint32_t i0=indices[i], i1=indices[i+1], i2=indices[i+2];
        if(i0>=vertices.size()||i1>=vertices.size()||i2>=vertices.size()) continue;
        auto& a=vertices[i0]; auto& b=vertices[i1]; auto& c=vertices[i2];
        Math::Vector3 e1=b.position-a.position, e2=c.position-a.position;
        Math::Vector2 d1=b.uv-a.uv, d2=c.uv-a.uv;
        float den=d1.x*d2.y-d2.x*d1.y; if(std::abs(den)<1e-6f) continue;
        float f=1.0f/den;
        Math::Vector3 t=(e1*d2.y-e2*d1.y)*f, bt=(e2*d1.x-e1*d2.x)*f;
        a.tangent=a.tangent+t; b.tangent=b.tangent+t; c.tangent=c.tangent+t;
        a.bitangent=a.bitangent+bt; b.bitangent=b.bitangent+bt; c.bitangent=c.bitangent+bt;
    }
    for(auto& v:vertices){
        Math::Vector3 n=v.normal.Normalized(), t=v.tangent-n*n.Dot(v.tangent);
        if(t.LengthSquared()<1e-6f){Math::Vector3 axis=std::abs(n.x)<0.9f?Math::Vector3{1,0,0}:Math::Vector3{0,1,0};t=axis-n*n.Dot(axis);}
        v.tangent=t.Normalized(); Math::Vector3 b=v.bitangent-n*n.Dot(v.bitangent)-v.tangent*v.tangent.Dot(v.bitangent);
        if(b.LengthSquared()<1e-6f)b=Math::Vector3::Cross(n,v.tangent); v.bitangent=b.Normalized();
    }
}
const Mesh3D::LODLevel* Mesh3D::SelectLOD(float distance) const { const LODLevel* out=nullptr; for(const auto& l:lodLevels) if(distance>=l.maxDistance) out=&l; return out; }

Mesh3D::Bounds Mesh3D::ComputeBounds() const {
    Bounds bounds;
    if (vertices.empty()) return bounds;
    Math::Vector3 minimum = vertices.front().position;
    Math::Vector3 maximum = minimum;
    for (const auto& vertex : vertices) {
        minimum.x = std::min(minimum.x, vertex.position.x);
        minimum.y = std::min(minimum.y, vertex.position.y);
        minimum.z = std::min(minimum.z, vertex.position.z);
        maximum.x = std::max(maximum.x, vertex.position.x);
        maximum.y = std::max(maximum.y, vertex.position.y);
        maximum.z = std::max(maximum.z, vertex.position.z);
    }
    bounds.min = minimum;
    bounds.max = maximum;
    bounds.center = (minimum + maximum) * 0.5f;
    bounds.extent = maximum - minimum;
    bounds.largestExtent = std::max({bounds.extent.x, bounds.extent.y, bounds.extent.z, 0.001f});
    bounds.valid = true;
    return bounds;
}

float Mesh3D::ScaleToHeight(const Bounds& bounds, float targetHeight) {
    if (!bounds.valid || targetHeight <= 0.0f) return 1.0f;
    // Height is the reference when the model is taller than it is wide/deep
    // (characters, trees); otherwise fall back to the largest extent so a
    // flat model (floor, plane) still gets a sensible size.
    const float reference = bounds.extent.y >= bounds.extent.x && bounds.extent.y >= bounds.extent.z
        ? bounds.extent.y : bounds.largestExtent;
    if (reference <= 1e-4f) return 1.0f;
    return targetHeight / reference;
}
void Mesh3D::GenerateAutoLODs(float d1,float d2){
    lodLevels.clear(); size_t tris=indices.size()/3; if(tris<4)return;
    std::vector<uint32_t>a,b; for(size_t t=0;t<tris;t+=2) a.insert(a.end(),{indices[t*3],indices[t*3+1],indices[t*3+2]}); AddLOD(d1,std::move(a));
    if(tris>=8){for(size_t t=0;t<tris;t+=4)b.insert(b.end(),{indices[t*3],indices[t*3+1],indices[t*3+2]});AddLOD(d2,std::move(b));}
}


namespace {
constexpr float Pi = 3.14159265358979323846f;
constexpr float TwoPi = 6.28318530717958647692f;

int ClampSegments(int segments) {
    return std::max(3, segments);
}
} // namespace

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

    Mesh3D mesh(std::move(verts), std::move(inds)); mesh.CalculateTangents(); return mesh;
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

    Mesh3D mesh(std::move(verts), std::move(inds)); mesh.CalculateTangents(); return mesh;
}

Mesh3D Mesh3D::CreateSphere(float radius, int segments, int rings) {
    segments = ClampSegments(segments);
    rings = std::max(2, rings);

    std::vector<Vertex3D> verts;
    verts.reserve(static_cast<size_t>(segments + 1) * static_cast<size_t>(rings + 1));

    for (int y = 0; y <= rings; ++y) {
        const float v = static_cast<float>(y) / static_cast<float>(rings);
        const float phi = v * Pi;
        const float sinPhi = std::sin(phi);
        const float cosPhi = std::cos(phi);
        for (int x = 0; x <= segments; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(segments);
            const float theta = u * TwoPi;
            const Math::Vector3 normal(sinPhi * std::cos(theta), cosPhi, sinPhi * std::sin(theta));
            verts.emplace_back(normal * radius, normal, Math::Vector2(u, 1.0f - v));
        }
    }

    std::vector<uint32_t> inds;
    inds.reserve(static_cast<size_t>(segments) * static_cast<size_t>(rings) * 6u);
    for (int y = 0; y < rings; ++y) {
        for (int x = 0; x < segments; ++x) {
            const uint32_t i0 = static_cast<uint32_t>(y * (segments + 1) + x);
            const uint32_t i1 = i0 + 1u;
            const uint32_t i2 = i0 + static_cast<uint32_t>(segments + 1);
            const uint32_t i3 = i2 + 1u;
            inds.push_back(i0); inds.push_back(i1); inds.push_back(i2);
            inds.push_back(i1); inds.push_back(i3); inds.push_back(i2);
        }
    }
    Mesh3D mesh(std::move(verts), std::move(inds)); mesh.CalculateTangents(); return mesh;
}

Mesh3D Mesh3D::CreateCylinder(float radius, float height, int segments) {
    segments = ClampSegments(segments);
    const float halfHeight = height * 0.5f;

    std::vector<Vertex3D> verts;
    verts.reserve(static_cast<size_t>(segments) * 2u + 2u);
    for (int i = 0; i < segments; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(segments);
        const float theta = u * TwoPi;
        const Math::Vector3 normal(std::cos(theta), 0.0f, std::sin(theta));
        verts.emplace_back(Math::Vector3(normal.x * radius, -halfHeight, normal.z * radius),
                           normal, Math::Vector2(u, 0.0f));
        verts.emplace_back(Math::Vector3(normal.x * radius, halfHeight, normal.z * radius),
                           normal, Math::Vector2(u, 1.0f));
    }

    const uint32_t topCenter = static_cast<uint32_t>(verts.size());
    verts.emplace_back(Math::Vector3(0.0f, halfHeight, 0.0f), Math::Vector3::Up,
                       Math::Vector2(0.5f, 0.5f));
    const uint32_t bottomCenter = static_cast<uint32_t>(verts.size());
    verts.emplace_back(Math::Vector3(0.0f, -halfHeight, 0.0f), Math::Vector3::Down,
                       Math::Vector2(0.5f, 0.5f));

    std::vector<uint32_t> inds;
    inds.reserve(static_cast<size_t>(segments) * 12u);
    for (int i = 0; i < segments; ++i) {
        const uint32_t bottom0 = static_cast<uint32_t>(i * 2);
        const uint32_t top0 = bottom0 + 1u;
        const uint32_t next = static_cast<uint32_t>(((i + 1) % segments) * 2);
        const uint32_t bottom1 = next;
        const uint32_t top1 = next + 1u;

        inds.push_back(bottom0); inds.push_back(top0); inds.push_back(bottom1);
        inds.push_back(bottom1); inds.push_back(top0); inds.push_back(top1);

        inds.push_back(topCenter); inds.push_back(top1); inds.push_back(top0);
        inds.push_back(bottomCenter); inds.push_back(bottom0); inds.push_back(bottom1);
    }

    Mesh3D mesh(std::move(verts), std::move(inds)); mesh.CalculateTangents(); return mesh;
}

Mesh3D Mesh3D::CreateCone(float radius, float height, int segments) {
    segments = ClampSegments(segments);
    const float halfHeight = height * 0.5f;

    std::vector<Vertex3D> verts;
    verts.reserve(static_cast<size_t>(segments) + 2u);
    for (int i = 0; i < segments; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(segments);
        const float theta = u * TwoPi;
        const Math::Vector3 normal(std::cos(theta) * height, radius, std::sin(theta) * height);
        verts.emplace_back(Math::Vector3(std::cos(theta) * radius, -halfHeight, std::sin(theta) * radius),
                           normal.Normalized(), Math::Vector2(u, 0.0f));
    }
    const uint32_t apex = static_cast<uint32_t>(verts.size());
    verts.emplace_back(Math::Vector3(0.0f, halfHeight, 0.0f), Math::Vector3::Up,
                       Math::Vector2(0.5f, 1.0f));
    const uint32_t baseCenter = static_cast<uint32_t>(verts.size());
    verts.emplace_back(Math::Vector3(0.0f, -halfHeight, 0.0f), Math::Vector3::Down,
                       Math::Vector2(0.5f, 0.5f));

    std::vector<uint32_t> inds;
    inds.reserve(static_cast<size_t>(segments) * 6u);
    for (int i = 0; i < segments; ++i) {
        const uint32_t current = static_cast<uint32_t>(i);
        const uint32_t next = static_cast<uint32_t>((i + 1) % segments);
        inds.push_back(current); inds.push_back(apex); inds.push_back(next);
        inds.push_back(baseCenter); inds.push_back(current); inds.push_back(next);
    }

    Mesh3D mesh(std::move(verts), std::move(inds)); mesh.CalculateTangents(); return mesh;
}

Mesh3D Mesh3D::CreateCapsule(float radius, float height, int segments, int rings) {
    segments = ClampSegments(segments);
    rings = std::max(4, rings);
    const float halfHeight = std::max(0.0f, height * 0.5f);

    std::vector<Vertex3D> verts;
    verts.reserve(static_cast<size_t>(segments + 1) * static_cast<size_t>(rings + 1));
    for (int y = 0; y <= rings; ++y) {
        const float v = static_cast<float>(y) / static_cast<float>(rings);
        const float phi = v * Pi;
        const float sinPhi = std::sin(phi);
        const float cosPhi = std::cos(phi);
        const float offset = cosPhi >= 0.0f ? halfHeight : -halfHeight;
        for (int x = 0; x <= segments; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(segments);
            const float theta = u * TwoPi;
            const Math::Vector3 normal(sinPhi * std::cos(theta), cosPhi, sinPhi * std::sin(theta));
            verts.emplace_back(Math::Vector3(normal.x * radius, normal.y * radius + offset, normal.z * radius),
                               normal, Math::Vector2(u, 1.0f - v));
        }
    }

    std::vector<uint32_t> inds;
    inds.reserve(static_cast<size_t>(segments) * static_cast<size_t>(rings) * 6u);
    for (int y = 0; y < rings; ++y) {
        for (int x = 0; x < segments; ++x) {
            const uint32_t i0 = static_cast<uint32_t>(y * (segments + 1) + x);
            const uint32_t i1 = i0 + 1u;
            const uint32_t i2 = i0 + static_cast<uint32_t>(segments + 1);
            const uint32_t i3 = i2 + 1u;
            inds.push_back(i0); inds.push_back(i1); inds.push_back(i2);
            inds.push_back(i1); inds.push_back(i3); inds.push_back(i2);
        }
    }
    Mesh3D mesh(std::move(verts), std::move(inds)); mesh.CalculateTangents(); return mesh;
}

Mesh3D Mesh3D::CreateTorus(float majorRadius, float minorRadius,
                           int majorSegments, int minorSegments) {
    majorSegments = ClampSegments(majorSegments);
    minorSegments = ClampSegments(minorSegments);

    std::vector<Vertex3D> verts;
    verts.reserve(static_cast<size_t>(majorSegments + 1) * static_cast<size_t>(minorSegments + 1));
    for (int i = 0; i <= majorSegments; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(majorSegments);
        const float theta = u * TwoPi;
        const float cosT = std::cos(theta);
        const float sinT = std::sin(theta);
        for (int j = 0; j <= minorSegments; ++j) {
            const float v = static_cast<float>(j) / static_cast<float>(minorSegments);
            const float phi = v * TwoPi;
            const float cosP = std::cos(phi);
            const float sinP = std::sin(phi);
            const Math::Vector3 normal(cosP * cosT, sinP, cosP * sinT);
            const Math::Vector3 position((majorRadius + minorRadius * cosP) * cosT,
                                         minorRadius * sinP,
                                         (majorRadius + minorRadius * cosP) * sinT);
            verts.emplace_back(position, normal, Math::Vector2(u, v));
        }
    }

    std::vector<uint32_t> inds;
    inds.reserve(static_cast<size_t>(majorSegments) * static_cast<size_t>(minorSegments) * 6u);
    for (int i = 0; i < majorSegments; ++i) {
        for (int j = 0; j < minorSegments; ++j) {
            const uint32_t i0 = static_cast<uint32_t>(i * (minorSegments + 1) + j);
            const uint32_t i1 = i0 + static_cast<uint32_t>(minorSegments + 1);
            const uint32_t i2 = i0 + 1u;
            const uint32_t i3 = i1 + 1u;
            inds.push_back(i0); inds.push_back(i2); inds.push_back(i1);
            inds.push_back(i2); inds.push_back(i3); inds.push_back(i1);
        }
    }
    Mesh3D mesh(std::move(verts), std::move(inds)); mesh.CalculateTangents(); return mesh;
}

Mesh3D Mesh3D::CreateDisc(float radius, int segments) {
    segments = ClampSegments(segments);
    std::vector<Vertex3D> verts;
    verts.reserve(static_cast<size_t>(segments) + 1u);
    verts.emplace_back(Math::Vector3(0.0f, 0.0f, 0.0f), Math::Vector3::Up,
                       Math::Vector2(0.5f, 0.5f));
    for (int i = 0; i < segments; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(segments);
        const float theta = u * TwoPi;
        verts.emplace_back(Math::Vector3(std::cos(theta) * radius, 0.0f, std::sin(theta) * radius),
                           Math::Vector3::Up, Math::Vector2(u, 0.0f));
    }

    std::vector<uint32_t> inds;
    inds.reserve(static_cast<size_t>(segments) * 3u);
    for (int i = 0; i < segments; ++i) {
        const uint32_t current = static_cast<uint32_t>(i + 1);
        const uint32_t next = static_cast<uint32_t>((i + 1) % segments + 1);
        inds.push_back(0u); inds.push_back(next); inds.push_back(current);
    }
    Mesh3D mesh(std::move(verts), std::move(inds)); mesh.CalculateTangents(); return mesh;
}

Mesh3D Mesh3D::CreateCheckerboard(float width, float depth,
                                  int cellsX, int cellsZ,
                                  const Renderer::Color& colorA,
                                  const Renderer::Color& colorB) {
    cellsX = std::max(1, cellsX);
    cellsZ = std::max(1, cellsZ);
    const float cellW = width / static_cast<float>(cellsX);
    const float cellD = depth / static_cast<float>(cellsZ);

    std::vector<Vertex3D> verts;
    std::vector<uint32_t> inds;
    verts.reserve(static_cast<size_t>(cellsX) * static_cast<size_t>(cellsZ) * 4u);
    inds.reserve(static_cast<size_t>(cellsX) * static_cast<size_t>(cellsZ) * 6u);

    for (int z = 0; z < cellsZ; ++z) {
        for (int x = 0; x < cellsX; ++x) {
            const float x0 = -width * 0.5f + static_cast<float>(x) * cellW;
            const float x1 = x0 + cellW;
            const float z0 = -depth * 0.5f + static_cast<float>(z) * cellD;
            const float z1 = z0 + cellD;
            const Renderer::Color& color = ((x + z) & 1) ? colorA : colorB;
            const uint32_t base = static_cast<uint32_t>(verts.size());
            verts.emplace_back(Math::Vector3(x0, 0.0f, z0), Math::Vector3::Up, Math::Vector2(0.0f, 0.0f), color.ToRGBA8());
            verts.emplace_back(Math::Vector3(x1, 0.0f, z0), Math::Vector3::Up, Math::Vector2(1.0f, 0.0f), color.ToRGBA8());
            verts.emplace_back(Math::Vector3(x1, 0.0f, z1), Math::Vector3::Up, Math::Vector2(1.0f, 1.0f), color.ToRGBA8());
            verts.emplace_back(Math::Vector3(x0, 0.0f, z1), Math::Vector3::Up, Math::Vector2(0.0f, 1.0f), color.ToRGBA8());
            inds.push_back(base + 0u); inds.push_back(base + 2u); inds.push_back(base + 1u);
            inds.push_back(base + 0u); inds.push_back(base + 3u); inds.push_back(base + 2u);
        }
    }
    Mesh3D mesh(std::move(verts), std::move(inds)); mesh.CalculateTangents(); return mesh;
}

} // namespace Sharp::Geometry
