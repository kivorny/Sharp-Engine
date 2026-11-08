#include "Engine/2D/Renderer/Renderer2D.hpp"
#include <cmath>

namespace Sharp::Renderer {

struct Renderer2DStorage {
    std::vector<Vertex2D> vertices;
    std::vector<uint32_t> indices;
    std::vector<RenderBatch2D> batches;

    Camera2D activeCamera;
    Math::Matrix3x3 viewProjMatrix;
    bool sceneActive = false;

    RenderStats2D stats;
    Renderer2D::FlushCallback backendCallback;
};

static Renderer2DStorage s_Data;

void Renderer2D::Init() {
    s_Data.vertices.reserve(MaxVertices);
    s_Data.indices.reserve(MaxIndices);
    s_Data.batches.reserve(1024);
    s_Data.stats.Reset();
}

void Renderer2D::Shutdown() {
    s_Data.vertices.clear();
    s_Data.indices.clear();
    s_Data.batches.clear();
    s_Data.backendCallback = nullptr;
}

void Renderer2D::BeginScene(const Camera2D& camera) {
    s_Data.activeCamera = camera;
    s_Data.viewProjMatrix = camera.GetViewProjectionMatrix();
    s_Data.sceneActive = true;
    s_Data.vertices.clear();
    s_Data.indices.clear();
    s_Data.batches.clear();
}

void Renderer2D::EndScene() {
    Flush();
    s_Data.sceneActive = false;
}

void Renderer2D::CheckFlush() {
    if (s_Data.vertices.size() + 4 >= MaxVertices || s_Data.indices.size() + 6 >= MaxIndices) {
        Flush();
    }
}

void Renderer2D::Flush() {
    if (s_Data.vertices.empty()) return;

    if (s_Data.backendCallback) {
        s_Data.backendCallback(s_Data.vertices, s_Data.indices);
    }

    s_Data.stats.drawCalls++;
}

void Renderer2D::AddQuadBatch(const std::shared_ptr<Texture2D>& texture, uint32_t vertexCount, uint32_t indexCount) {
    if (!s_Data.batches.empty()) {
        auto& lastBatch = s_Data.batches.back();
        if (lastBatch.texture == texture) {
            lastBatch.vertexCount += vertexCount;
            lastBatch.indexCount += indexCount;
            return;
        }
    }

    RenderBatch2D batch;
    batch.vertexOffset = static_cast<uint32_t>(s_Data.vertices.size() - vertexCount);
    batch.vertexCount = vertexCount;
    batch.indexOffset = static_cast<uint32_t>(s_Data.indices.size() - indexCount);
    batch.indexCount = indexCount;
    batch.texture = texture;
    s_Data.batches.push_back(batch);
}

void Renderer2D::DrawQuad(const Math::Vector2& position, const Math::Vector2& size, const Color& color) {
    DrawQuad(position, size, -1, {0.0f, 0.0f}, {1.0f, 1.0f}, color);
}

void Renderer2D::DrawQuad(const Math::Vector2& position, const Math::Vector2& size, int32_t textureSlot, const Math::Vector2& uvMin, const Math::Vector2& uvMax, const Color& tintColor) {
    CheckFlush();

    Math::Vector2 half = size * 0.5f;
    uint32_t startIndex = static_cast<uint32_t>(s_Data.vertices.size());

    // 4 Quad vertices
    std::array<Math::Vector2, 4> positions = {
        position + Math::Vector2(-half.x, -half.y),
        position + Math::Vector2( half.x, -half.y),
        position + Math::Vector2( half.x,  half.y),
        position + Math::Vector2(-half.x,  half.y)
    };

    std::array<Math::Vector2, 4> uvs = {
        Math::Vector2(uvMin.x, uvMin.y),
        Math::Vector2(uvMax.x, uvMin.y),
        Math::Vector2(uvMax.x, uvMax.y),
        Math::Vector2(uvMin.x, uvMax.y)
    };

    for (size_t i = 0; i < 4; ++i) {
        Vertex2D v;
        v.position = positions[i];
        v.color = tintColor;
        v.texCoord = uvs[i];
        v.textureSlot = textureSlot;
        s_Data.vertices.push_back(v);
    }

    // 2 Triangles: (0, 1, 2) and (2, 3, 0)
    s_Data.indices.push_back(startIndex + 0);
    s_Data.indices.push_back(startIndex + 1);
    s_Data.indices.push_back(startIndex + 2);
    s_Data.indices.push_back(startIndex + 2);
    s_Data.indices.push_back(startIndex + 3);
    s_Data.indices.push_back(startIndex + 0);

    s_Data.stats.quadCount++;
    AddQuadBatch(nullptr, 4, 6);
}

void Renderer2D::DrawQuad(const Math::Vector2& position, const Math::Vector2& size, const std::shared_ptr<Texture2D>& texture, const Math::Vector2& uvMin, const Math::Vector2& uvMax, const Color& tintColor) {
    CheckFlush();

    Math::Vector2 half = size * 0.5f;
    uint32_t startIndex = static_cast<uint32_t>(s_Data.vertices.size());

    std::array<Math::Vector2, 4> positions = {
        position + Math::Vector2(-half.x, -half.y),
        position + Math::Vector2( half.x, -half.y),
        position + Math::Vector2( half.x,  half.y),
        position + Math::Vector2(-half.x,  half.y)
    };

    std::array<Math::Vector2, 4> uvs = {
        Math::Vector2(uvMin.x, uvMin.y),
        Math::Vector2(uvMax.x, uvMin.y),
        Math::Vector2(uvMax.x, uvMax.y),
        Math::Vector2(uvMin.x, uvMax.y)
    };

    for (size_t i = 0; i < 4; ++i) {
        Vertex2D v;
        v.position = positions[i];
        v.color = tintColor;
        v.texCoord = uvs[i];
        v.textureSlot = 0; // CPU texture
        s_Data.vertices.push_back(v);
    }

    s_Data.indices.push_back(startIndex + 0);
    s_Data.indices.push_back(startIndex + 1);
    s_Data.indices.push_back(startIndex + 2);
    s_Data.indices.push_back(startIndex + 2);
    s_Data.indices.push_back(startIndex + 3);
    s_Data.indices.push_back(startIndex + 0);

    s_Data.stats.quadCount++;
    AddQuadBatch(texture, 4, 6);
}

void Renderer2D::DrawRotatedQuad(const Math::Vector2& position, const Math::Vector2& size, float rotationRadians, const Color& color) {
    DrawRotatedQuad(position, size, rotationRadians, -1, {0.0f, 0.0f}, {1.0f, 1.0f}, color);
}

void Renderer2D::DrawRotatedQuad(const Math::Vector2& position, const Math::Vector2& size, float rotationRadians, int32_t textureSlot, const Math::Vector2& uvMin, const Math::Vector2& uvMax, const Color& tintColor) {
    CheckFlush();

    Math::Vector2 half = size * 0.5f;
    uint32_t startIndex = static_cast<uint32_t>(s_Data.vertices.size());

    std::array<Math::Vector2, 4> localPos = {
        Math::Vector2(-half.x, -half.y).Rotated(rotationRadians),
        Math::Vector2( half.x, -half.y).Rotated(rotationRadians),
        Math::Vector2( half.x,  half.y).Rotated(rotationRadians),
        Math::Vector2(-half.x,  half.y).Rotated(rotationRadians)
    };

    std::array<Math::Vector2, 4> uvs = {
        Math::Vector2(uvMin.x, uvMin.y),
        Math::Vector2(uvMax.x, uvMin.y),
        Math::Vector2(uvMax.x, uvMax.y),
        Math::Vector2(uvMin.x, uvMax.y)
    };

    for (size_t i = 0; i < 4; ++i) {
        Vertex2D v;
        v.position = position + localPos[i];
        v.color = tintColor;
        v.texCoord = uvs[i];
        v.textureSlot = textureSlot;
        s_Data.vertices.push_back(v);
    }

    s_Data.indices.push_back(startIndex + 0);
    s_Data.indices.push_back(startIndex + 1);
    s_Data.indices.push_back(startIndex + 2);
    s_Data.indices.push_back(startIndex + 2);
    s_Data.indices.push_back(startIndex + 3);
    s_Data.indices.push_back(startIndex + 0);

    s_Data.stats.quadCount++;
    AddQuadBatch(nullptr, 4, 6);
}

void Renderer2D::DrawRotatedQuad(const Math::Vector2& position, const Math::Vector2& size, float rotationRadians, const std::shared_ptr<Texture2D>& texture, const Math::Vector2& uvMin, const Math::Vector2& uvMax, const Color& tintColor) {
    CheckFlush();

    Math::Vector2 half = size * 0.5f;
    uint32_t startIndex = static_cast<uint32_t>(s_Data.vertices.size());

    std::array<Math::Vector2, 4> localPos = {
        Math::Vector2(-half.x, -half.y).Rotated(rotationRadians),
        Math::Vector2( half.x, -half.y).Rotated(rotationRadians),
        Math::Vector2( half.x,  half.y).Rotated(rotationRadians),
        Math::Vector2(-half.x,  half.y).Rotated(rotationRadians)
    };

    std::array<Math::Vector2, 4> uvs = {
        Math::Vector2(uvMin.x, uvMin.y),
        Math::Vector2(uvMax.x, uvMin.y),
        Math::Vector2(uvMax.x, uvMax.y),
        Math::Vector2(uvMin.x, uvMax.y)
    };

    for (size_t i = 0; i < 4; ++i) {
        Vertex2D v;
        v.position = position + localPos[i];
        v.color = tintColor;
        v.texCoord = uvs[i];
        v.textureSlot = 0;
        s_Data.vertices.push_back(v);
    }

    s_Data.indices.push_back(startIndex + 0);
    s_Data.indices.push_back(startIndex + 1);
    s_Data.indices.push_back(startIndex + 2);
    s_Data.indices.push_back(startIndex + 2);
    s_Data.indices.push_back(startIndex + 3);
    s_Data.indices.push_back(startIndex + 0);

    s_Data.stats.quadCount++;
    AddQuadBatch(texture, 4, 6);
}

void Renderer2D::DrawLine(const Math::Vector2& p0, const Math::Vector2& p1, const Color& color) {
    CheckFlush();

    uint32_t startIndex = static_cast<uint32_t>(s_Data.vertices.size());

    Vertex2D v0;
    v0.position = p0;
    v0.color = color;
    v0.texCoord = {0.0f, 0.0f};
    v0.textureSlot = -1;

    Vertex2D v1;
    v1.position = p1;
    v1.color = color;
    v1.texCoord = {1.0f, 1.0f};
    v1.textureSlot = -1;

    s_Data.vertices.push_back(v0);
    s_Data.vertices.push_back(v1);

    s_Data.indices.push_back(startIndex + 0);
    s_Data.indices.push_back(startIndex + 1);

    s_Data.stats.lineCount++;
    AddQuadBatch(nullptr, 2, 2);
}

void Renderer2D::DrawCircle(const Math::Vector2& center, float radius, const Color& color, int segments) {
    if (segments < 3) segments = 3;
    float step = (2.0f * 3.14159265358979323846f) / static_cast<float>(segments);

    for (int i = 0; i < segments; ++i) {
        float angle0 = static_cast<float>(i) * step;
        float angle1 = static_cast<float>(i + 1) * step;

        Math::Vector2 p0 = center + Math::Vector2(std::cos(angle0), std::sin(angle0)) * radius;
        Math::Vector2 p1 = center + Math::Vector2(std::cos(angle1), std::sin(angle1)) * radius;

        DrawLine(p0, p1, color);
    }

    s_Data.stats.circleCount++;
}

void Renderer2D::DrawWireRect(const Math::Vector2& position, const Math::Vector2& size, const Color& color) {
    Math::Vector2 half = size * 0.5f;
    Math::Vector2 p0 = position + Math::Vector2(-half.x, -half.y);
    Math::Vector2 p1 = position + Math::Vector2( half.x, -half.y);
    Math::Vector2 p2 = position + Math::Vector2( half.x,  half.y);
    Math::Vector2 p3 = position + Math::Vector2(-half.x,  half.y);

    DrawLine(p0, p1, color);
    DrawLine(p1, p2, color);
    DrawLine(p2, p3, color);
    DrawLine(p3, p0, color);
}

void Renderer2D::SetBackendFlushCallback(FlushCallback callback) {
    s_Data.backendCallback = callback;
}

const RenderStats2D& Renderer2D::GetStats() {
    return s_Data.stats;
}

void Renderer2D::ResetStats() {
    s_Data.stats.Reset();
}

const std::vector<Vertex2D>& Renderer2D::GetVertexBuffer() {
    return s_Data.vertices;
}

const std::vector<uint32_t>& Renderer2D::GetIndexBuffer() {
    return s_Data.indices;
}

const std::vector<RenderBatch2D>& Renderer2D::GetBatches() {
    return s_Data.batches;
}

} // namespace Sharp::Renderer
