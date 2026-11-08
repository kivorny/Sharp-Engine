#pragma once

#include "Engine/2D/Math/Vector2.hpp"
#include "Engine/2D/Renderer/Color.hpp"
#include "Engine/2D/Renderer/Camera2D.hpp"
#include "Engine/2D/Renderer/Texture2D.hpp"
#include <vector>
#include <array>
#include <cstdint>
#include <functional>
#include <memory>

namespace Sharp::Renderer {

struct Vertex2D {
    Math::Vector2 position{0.0f, 0.0f};
    Color color{1.0f, 1.0f, 1.0f, 1.0f};
    Math::Vector2 texCoord{0.0f, 0.0f};
    int32_t textureSlot = -1; // -1 for flat color
};

// Represents a contiguous draw command slice in the batch for the custom renderer backend
struct RenderBatch2D {
    uint32_t vertexOffset = 0;
    uint32_t vertexCount = 0;
    uint32_t indexOffset = 0;
    uint32_t indexCount = 0;
    std::shared_ptr<Texture2D> texture = nullptr; // Raw CPU texture pixel buffer reference
};

struct RenderStats2D {
    uint32_t drawCalls = 0;
    uint32_t quadCount = 0;
    uint32_t lineCount = 0;
    uint32_t circleCount = 0;

    [[nodiscard]] uint32_t GetTotalVertexCount() const { return quadCount * 4 + lineCount * 2; }
    [[nodiscard]] uint32_t GetTotalIndexCount() const { return quadCount * 6 + lineCount * 2; }

    void Reset() {
        drawCalls = 0;
        quadCount = 0;
        lineCount = 0;
        circleCount = 0;
    }
};

class Renderer2D {
public:
    static constexpr size_t MaxQuads = 10000;
    static constexpr size_t MaxVertices = MaxQuads * 4;
    static constexpr size_t MaxIndices = MaxQuads * 6;

    static void Init();
    static void Shutdown();

    static void BeginScene(const Camera2D& camera);
    static void EndScene();
    static void Flush();

    // Drawing primitives
    static void DrawQuad(const Math::Vector2& position, const Math::Vector2& size, const Color& color);
    static void DrawQuad(const Math::Vector2& position, const Math::Vector2& size, int32_t textureSlot, const Math::Vector2& uvMin = {0.0f, 0.0f}, const Math::Vector2& uvMax = {1.0f, 1.0f}, const Color& tintColor = Color::White);
    static void DrawQuad(const Math::Vector2& position, const Math::Vector2& size, const std::shared_ptr<Texture2D>& texture, const Math::Vector2& uvMin = {0.0f, 0.0f}, const Math::Vector2& uvMax = {1.0f, 1.0f}, const Color& tintColor = Color::White);

    static void DrawRotatedQuad(const Math::Vector2& position, const Math::Vector2& size, float rotationRadians, const Color& color);
    static void DrawRotatedQuad(const Math::Vector2& position, const Math::Vector2& size, float rotationRadians, int32_t textureSlot, const Math::Vector2& uvMin = {0.0f, 0.0f}, const Math::Vector2& uvMax = {1.0f, 1.0f}, const Color& tintColor = Color::White);
    static void DrawRotatedQuad(const Math::Vector2& position, const Math::Vector2& size, float rotationRadians, const std::shared_ptr<Texture2D>& texture, const Math::Vector2& uvMin = {0.0f, 0.0f}, const Math::Vector2& uvMax = {1.0f, 1.0f}, const Color& tintColor = Color::White);

    static void DrawLine(const Math::Vector2& p0, const Math::Vector2& p1, const Color& color);
    static void DrawCircle(const Math::Vector2& center, float radius, const Color& color, int segments = 24);
    static void DrawWireRect(const Math::Vector2& position, const Math::Vector2& size, const Color& color);

    // Backend hook: Pluggable hardware renderer (OpenGL/Vulkan) execution callback
    using FlushCallback = std::function<void(const std::vector<Vertex2D>& vertices, const std::vector<uint32_t>& indices)>;
    static void SetBackendFlushCallback(FlushCallback callback);

    [[nodiscard]] static const RenderStats2D& GetStats();
    static void ResetStats();

    // Buffer inspection for testing & platform rendering
    [[nodiscard]] static const std::vector<Vertex2D>& GetVertexBuffer();
    [[nodiscard]] static const std::vector<uint32_t>& GetIndexBuffer();
    [[nodiscard]] static const std::vector<RenderBatch2D>& GetBatches();

private:
    static void CheckFlush();
    static void AddQuadBatch(const std::shared_ptr<Texture2D>& texture, uint32_t vertexCount, uint32_t indexCount);
};

} // namespace Sharp::Renderer
