#include "Engine/3D/Renderer/SoftwareRenderer3D.hpp"
#include <cmath>
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <vector>

namespace Sharp::Renderer {

namespace {

bool IsFinite(const Math::Vector4& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) &&
           std::isfinite(value.z) && std::isfinite(value.w);
}

bool ClipLineToFrustum(Math::Vector4& start, Math::Vector4& end) {
    const auto planeDistance = [](const Math::Vector4& point, size_t plane) {
        switch (plane) {
            case 0: return point.w + point.x;
            case 1: return point.w - point.x;
            case 2: return point.w + point.y;
            case 3: return point.w - point.y;
            case 4: return point.w + point.z;
            default: return point.w - point.z;
        }
    };

    for (size_t plane = 0; plane < 6; ++plane) {
        const float startDistance = planeDistance(start, plane);
        const float endDistance = planeDistance(end, plane);
        if (startDistance < 0.0f && endDistance < 0.0f) {
            return false;
        }
        if (startDistance < 0.0f || endDistance < 0.0f) {
            const float t = startDistance / (startDistance - endDistance);
            const Math::Vector4 intersection = start + (end - start) * t;
            if (startDistance < 0.0f) {
                start = intersection;
            } else {
                end = intersection;
            }
        }
    }

    return start.w > 1e-6f && end.w > 1e-6f;
}

} // namespace

SoftwareRenderer3D::SoftwareRenderer3D(std::shared_ptr<Framebuffer> framebuffer, std::shared_ptr<DepthBuffer> depthBuffer)
    : m_Framebuffer(std::move(framebuffer)), m_DepthBuffer(std::move(depthBuffer)) {
    if (m_LightDirection.LengthSquared() > 1e-6f) {
        m_LightDirection.Normalize();
    }
}

SoftwareRenderer3D::SoftwareRenderer3D(Framebuffer* framebuffer, DepthBuffer* depthBuffer)
    : m_Framebuffer(framebuffer, [](Framebuffer*){}), m_DepthBuffer(depthBuffer, [](DepthBuffer*){}) {
    if (m_LightDirection.LengthSquared() > 1e-6f) {
        m_LightDirection.Normalize();
    }
}

void SoftwareRenderer3D::Clear(const Color& color, float depth) {
    ClearColor(color);
    ClearDepth(depth);
}

void SoftwareRenderer3D::ClearColor(const Color& color) {
    if (m_Framebuffer && m_Framebuffer->IsValid()) {
        m_Framebuffer->Clear(color);
    }
}

void SoftwareRenderer3D::ClearDepth(float depth) {
    if (m_DepthBuffer && m_DepthBuffer->IsValid()) {
        m_DepthBuffer->Clear(depth);
    }
}

void SoftwareRenderer3D::DrawMesh(const Geometry::Mesh3D& mesh, const Math::Transform3D& transform, const Camera3D& camera, const Color& tint) {
    DrawMesh(mesh, transform.GetWorldMatrix(), camera, tint);
}

void SoftwareRenderer3D::DrawMesh(const Geometry::Mesh3D& mesh, const Math::Matrix4x4& modelMatrix, const Camera3D& camera, const Color& tint) {
    if (!m_Framebuffer || !m_DepthBuffer || !m_Framebuffer->IsValid() || !m_DepthBuffer->IsValid()) {
        return;
    }

    const auto& vertices = mesh.vertices;
    const auto& indices = mesh.indices;
    size_t indexCount = indices.size();

    for (size_t i = 0; i + 2 < indexCount; i += 3) {
        uint32_t i0 = indices[i];
        uint32_t i1 = indices[i + 1];
        uint32_t i2 = indices[i + 2];

        if (i0 < vertices.size() && i1 < vertices.size() && i2 < vertices.size()) {
            DrawTriangle(vertices[i0], vertices[i1], vertices[i2], modelMatrix, camera, tint);
        }
    }
}

void SoftwareRenderer3D::DrawGrid(const Camera3D& camera, float spacing, const Color& color) {
    if (!m_Framebuffer || !m_DepthBuffer || !m_Framebuffer->IsValid() || !m_DepthBuffer->IsValid() ||
        !std::isfinite(spacing) || spacing <= 0.0f) {
        return;
    }

    const Math::Matrix4x4 viewProjection = camera.GetViewProjectionMatrix();
    const Math::Matrix4x4 inverseViewProjection = viewProjection.Inversed();
    std::array<Math::Vector3, 8> frustumCorners;
    for (size_t i = 0; i < frustumCorners.size(); ++i) {
        const float x = (i & 4u) ? 1.0f : -1.0f;
        const float y = (i & 2u) ? 1.0f : -1.0f;
        const float z = (i & 1u) ? 1.0f : -1.0f;
        const Math::Vector4 corner = inverseViewProjection * Math::Vector4(x, y, z, 1.0f);
        if (!IsFinite(corner) || std::abs(corner.w) <= 1e-6f) {
            return;
        }
        frustumCorners[i] = Math::Vector3(corner.x / corner.w, corner.y / corner.w, corner.z / corner.w);
        if (!std::isfinite(frustumCorners[i].x) || !std::isfinite(frustumCorners[i].y) ||
            !std::isfinite(frustumCorners[i].z)) {
            return;
        }
    }

    float minX = std::numeric_limits<float>::max();
    float maxX = std::numeric_limits<float>::lowest();
    float minZ = std::numeric_limits<float>::max();
    float maxZ = std::numeric_limits<float>::lowest();
    bool intersectsGround = false;
    const auto includeIntersection = [&](const Math::Vector3& point) {
        minX = std::min(minX, point.x);
        maxX = std::max(maxX, point.x);
        minZ = std::min(minZ, point.z);
        maxZ = std::max(maxZ, point.z);
        intersectsGround = true;
    };

    for (size_t i = 0; i < frustumCorners.size(); ++i) {
        for (size_t axis = 0; axis < 3; ++axis) {
            const size_t other = i ^ (1u << axis);
            if (other <= i) {
                continue;
            }

            const Math::Vector3& a = frustumCorners[i];
            const Math::Vector3& b = frustumCorners[other];
            if (std::abs(a.y) <= 1e-6f) {
                includeIntersection(a);
            }
            if (std::abs(b.y) <= 1e-6f) {
                includeIntersection(b);
            }
            if ((a.y < 0.0f && b.y > 0.0f) || (a.y > 0.0f && b.y < 0.0f)) {
                const float t = a.y / (a.y - b.y);
                includeIntersection(a + (b - a) * t);
            }
        }
    }
    if (!intersectsGround) {
        return;
    }

    std::vector<uint8_t> gridPixelDrawn(m_Framebuffer->GetPixelCount(), 0);
    const auto drawClippedLine = [&](const Math::Vector3& worldStart, const Math::Vector3& worldEnd) {
        Math::Vector4 clipStart = viewProjection * Math::Vector4(worldStart, 1.0f);
        Math::Vector4 clipEnd = viewProjection * Math::Vector4(worldEnd, 1.0f);
        if (!IsFinite(clipStart) || !IsFinite(clipEnd) || !ClipLineToFrustum(clipStart, clipEnd)) {
            return;
        }

        const float invW0 = 1.0f / clipStart.w;
        const float invW1 = 1.0f / clipEnd.w;
        const float width = static_cast<float>(m_Framebuffer->GetWidth() - 1);
        const float height = static_cast<float>(m_Framebuffer->GetHeight() - 1);
        const float x0 = (clipStart.x * invW0 + 1.0f) * 0.5f * width;
        const float y0 = (1.0f - clipStart.y * invW0) * 0.5f * height;
        const float z0 = (clipStart.z * invW0 + 1.0f) * 0.5f;
        const float x1 = (clipEnd.x * invW1 + 1.0f) * 0.5f * width;
        const float y1 = (1.0f - clipEnd.y * invW1) * 0.5f * height;
        const float z1 = (clipEnd.z * invW1 + 1.0f) * 0.5f;
        const int32_t steps = static_cast<int32_t>(std::ceil(std::max(std::abs(x1 - x0), std::abs(y1 - y0))));
        const int32_t safeSteps = std::max(steps, 1);
        const uint32_t lineColor = color.ToRGBA8();

        for (int32_t step = 0; step <= safeSteps; ++step) {
            const float t = static_cast<float>(step) / static_cast<float>(safeSteps);
            const int32_t x = static_cast<int32_t>(std::lround(x0 + (x1 - x0) * t));
            const int32_t y = static_cast<int32_t>(std::lround(y0 + (y1 - y0) * t));
            const float depth = z0 + (z1 - z0) * t;
            if (m_DepthBuffer->TestAndSet(x, y, depth)) {
                const size_t pixelIndex = static_cast<size_t>(y * m_Framebuffer->GetWidth() + x);
                if (!gridPixelDrawn[pixelIndex]) {
                    m_Framebuffer->SetPixelBlend(x, y, lineColor);
                    gridPixelDrawn[pixelIndex] = 1;
                }
            }
        }
    };

    const double firstGridX = std::ceil(static_cast<double>(minX) / spacing);
    const double lastGridX = std::floor(static_cast<double>(maxX) / spacing);
    const double firstGridZ = std::ceil(static_cast<double>(minZ) / spacing);
    const double lastGridZ = std::floor(static_cast<double>(maxZ) / spacing);
    const double maxIndex = static_cast<double>(std::numeric_limits<int64_t>::max());
    const double minIndex = static_cast<double>(std::numeric_limits<int64_t>::min());
    if (firstGridX < minIndex || firstGridX >= maxIndex || lastGridX < minIndex || lastGridX >= maxIndex ||
        firstGridZ < minIndex || firstGridZ >= maxIndex || lastGridZ < minIndex || lastGridZ >= maxIndex) {
        return;
    }

    const int64_t firstX = static_cast<int64_t>(firstGridX);
    const int64_t lastX = static_cast<int64_t>(lastGridX);
    for (int64_t index = firstX; index <= lastX; ++index) {
        const float x = static_cast<float>(static_cast<double>(index) * spacing);
        drawClippedLine(Math::Vector3(x, 0.0f, minZ), Math::Vector3(x, 0.0f, maxZ));
        if (index == lastX) break;
    }
    const int64_t firstZ = static_cast<int64_t>(firstGridZ);
    const int64_t lastZ = static_cast<int64_t>(lastGridZ);
    for (int64_t index = firstZ; index <= lastZ; ++index) {
        const float z = static_cast<float>(static_cast<double>(index) * spacing);
        drawClippedLine(Math::Vector3(minX, 0.0f, z), Math::Vector3(maxX, 0.0f, z));
        if (index == lastZ) break;
    }
}

void SoftwareRenderer3D::DrawTriangle(const Geometry::Vertex3D& v0,
                                      const Geometry::Vertex3D& v1,
                                      const Geometry::Vertex3D& v2,
                                      const Math::Matrix4x4& modelMatrix,
                                      const Camera3D& camera,
                                      const Color& tint) {
    if (!m_Framebuffer || !m_DepthBuffer || !m_Framebuffer->IsValid() || !m_DepthBuffer->IsValid()) {
        return;
    }

    int32_t width = m_Framebuffer->GetWidth();
    int32_t height = m_Framebuffer->GetHeight();

    // 1. MVP Matrix
    Math::Matrix4x4 viewProj = camera.GetViewProjectionMatrix();
    Math::Matrix4x4 mvp = viewProj * modelMatrix;

    const std::array<Math::Vector4, 3> inputClipVertices{
        mvp * Math::Vector4(v0.position, 1.0f),
        mvp * Math::Vector4(v1.position, 1.0f),
        mvp * Math::Vector4(v2.position, 1.0f)
    };

    std::vector<Math::Vector4> clippedVertices;
    clippedVertices.reserve(4);
    const float nearPlane = camera.nearPlane;
    Math::Vector4 previous = inputClipVertices.back();
    bool previousInside = previous.w >= nearPlane;
    for (const Math::Vector4& current : inputClipVertices) {
        const bool currentInside = current.w >= nearPlane;
        if (previousInside != currentInside) {
            const float t = (nearPlane - previous.w) / (current.w - previous.w);
            clippedVertices.push_back(previous + (current - previous) * t);
        }
        if (currentInside) {
            clippedVertices.push_back(current);
        }
        previous = current;
        previousInside = currentInside;
    }

    if (clippedVertices.size() < 3) {
        return;
    }

    Math::Vector3 averageNormal = (v0.normal + v1.normal + v2.normal).Normalized();
    if (averageNormal.LengthSquared() <= 1e-4f) {
        averageNormal = Math::Vector3::Cross(v1.position - v0.position, v2.position - v0.position).Normalized();
    }
    const Math::Matrix4x4 normalMatrix = modelMatrix.Inversed().Transposed();
    const Math::Vector3 normalWorld = normalMatrix.MultiplyDirection(averageNormal).Normalized();
    const float diffuse = std::max(0.0f, Math::Vector3::Dot(normalWorld, -m_LightDirection));
    const float lightIntensity = std::clamp(
        m_AmbientIntensity + m_DiffuseStrength * diffuse,
        0.0f,
        1.0f
    );

    const Color vertexColor = Color::FromRGBA8(v0.color);
    const uint32_t finalPixel = Color(
        vertexColor.r * tint.r * lightIntensity,
        vertexColor.g * tint.g * lightIntensity,
        vertexColor.b * tint.b * lightIntensity,
        vertexColor.a * tint.a
    ).ToRGBA8();

    const auto rasterizeTriangle = [&](const Math::Vector4& clip0,
                                       const Math::Vector4& clip1,
                                       const Math::Vector4& clip2) {
        if (!IsFinite(clip0) || !IsFinite(clip1) || !IsFinite(clip2) ||
            clip0.w <= 1e-6f || clip1.w <= 1e-6f || clip2.w <= 1e-6f) {
            return;
        }

        const float invW0 = 1.0f / clip0.w;
        const float invW1 = 1.0f / clip1.w;
        const float invW2 = 1.0f / clip2.w;
        const Math::Vector3 ndc0(clip0.x * invW0, clip0.y * invW0, clip0.z * invW0);
        const Math::Vector3 ndc1(clip1.x * invW1, clip1.y * invW1, clip1.z * invW1);
        const Math::Vector3 ndc2(clip2.x * invW2, clip2.y * invW2, clip2.z * invW2);

        const float ndcArea = (ndc1.x - ndc0.x) * (ndc2.y - ndc0.y) -
                              (ndc1.y - ndc0.y) * (ndc2.x - ndc0.x);
        if ((m_CullMode == CullMode::Back && ndcArea <= 0.0f) ||
            (m_CullMode == CullMode::Front && ndcArea >= 0.0f)) {
            return;
        }

        const float fW = static_cast<float>(width);
        const float fH = static_cast<float>(height);
        const float sx0 = (ndc0.x + 1.0f) * 0.5f * fW;
        const float sy0 = (1.0f - ndc0.y) * 0.5f * fH;
        const float sz0 = (ndc0.z + 1.0f) * 0.5f;
        const float sx1 = (ndc1.x + 1.0f) * 0.5f * fW;
        const float sy1 = (1.0f - ndc1.y) * 0.5f * fH;
        const float sz1 = (ndc1.z + 1.0f) * 0.5f;
        const float sx2 = (ndc2.x + 1.0f) * 0.5f * fW;
        const float sy2 = (1.0f - ndc2.y) * 0.5f * fH;
        const float sz2 = (ndc2.z + 1.0f) * 0.5f;

        const float screenArea = (sx1 - sx0) * (sy2 - sy0) - (sy1 - sy0) * (sx2 - sx0);
        if (std::abs(screenArea) < 1e-6f) {
            return;
        }
        const float invScreenArea = 1.0f / screenArea;

        const int minX = std::max(0, static_cast<int>(std::floor(std::min({sx0, sx1, sx2}))));
        const int maxX = std::min(width - 1, static_cast<int>(std::ceil(std::max({sx0, sx1, sx2}))));
        const int minY = std::max(0, static_cast<int>(std::floor(std::min({sy0, sy1, sy2}))));
        const int maxY = std::min(height - 1, static_cast<int>(std::ceil(std::max({sy0, sy1, sy2}))));

        for (int y = minY; y <= maxY; ++y) {
            const float py = static_cast<float>(y) + 0.5f;
            for (int x = minX; x <= maxX; ++x) {
                const float px = static_cast<float>(x) + 0.5f;
                const float e12 = (sx2 - sx1) * (py - sy1) - (sy2 - sy1) * (px - sx1);
                const float e20 = (sx0 - sx2) * (py - sy2) - (sy0 - sy2) * (px - sx2);
                const float e01 = (sx1 - sx0) * (py - sy0) - (sy1 - sy0) * (px - sx0);
                const float w0 = e12 * invScreenArea;
                const float w1 = e20 * invScreenArea;
                const float w2 = e01 * invScreenArea;

                if (w0 >= -1e-5f && w1 >= -1e-5f && w2 >= -1e-5f) {
                    const float depth = w0 * sz0 + w1 * sz1 + w2 * sz2;
                    if (m_DepthBuffer->TestAndSet(x, y, depth)) {
                        m_Framebuffer->SetPixelUnchecked(x, y, finalPixel);
                    }
                }
            }
        }
    };

    for (size_t i = 1; i + 1 < clippedVertices.size(); ++i) {
        rasterizeTriangle(clippedVertices[0], clippedVertices[i], clippedVertices[i + 1]);
    }
}

} // namespace Sharp::Renderer
