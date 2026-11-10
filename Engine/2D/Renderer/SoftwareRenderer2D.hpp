#pragma once

#include "Engine/2D/Math/Vector2.hpp"
#include "Engine/2D/Renderer/Color.hpp"
#include "Engine/2D/Renderer/Framebuffer.hpp"
#include "Engine/2D/Renderer/Texture2D.hpp"
#include "Engine/2D/Renderer/Renderer2D.hpp"
#include <memory>

namespace Sharp::Renderer {

enum class TextureFilterMode {
    Nearest,
    Bilinear
};

class SoftwareRenderer2D {
public:
    SoftwareRenderer2D() = default;
    explicit SoftwareRenderer2D(std::shared_ptr<Framebuffer> target);
    explicit SoftwareRenderer2D(Framebuffer* rawTarget);
    ~SoftwareRenderer2D() = default;

    void SetTarget(std::shared_ptr<Framebuffer> target) { m_Target = std::move(target); }
    [[nodiscard]] std::shared_ptr<Framebuffer> GetTarget() const { return m_Target; }

    void SetFilterMode(TextureFilterMode mode) { m_FilterMode = mode; }
    [[nodiscard]] TextureFilterMode GetFilterMode() const { return m_FilterMode; }

    // Primitive rasterization (directly on target Framebuffer)
    void Clear(const Color& color);

    // Lines (Bresenham's algorithm with alpha blending and clipping)
    void DrawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, const Color& color);
    void DrawLine(const Math::Vector2& p0, const Math::Vector2& p1, const Color& color);

    // Circles (Midpoint circle algorithm)
    void DrawCircle(int32_t centerX, int32_t centerY, int32_t radius, const Color& color);
    void DrawFilledCircle(int32_t centerX, int32_t centerY, int32_t radius, const Color& color);

    // Wire rectangle
    void DrawWireRect(int32_t x, int32_t y, int32_t width, int32_t height, const Color& color);

    // Triangles
    void DrawFilledTriangle(
        const Math::Vector2& p0, const Math::Vector2& p1, const Math::Vector2& p2,
        const Color& c0, const Color& c1, const Color& c2
    );
    void DrawFilledTriangle(
        const Math::Vector2& p0, const Math::Vector2& p1, const Math::Vector2& p2,
        const Color& color
    );

    // Textured Triangles
    void DrawTexturedTriangle(
        const Math::Vector2& p0, const Math::Vector2& p1, const Math::Vector2& p2,
        const Math::Vector2& uv0, const Math::Vector2& uv1, const Math::Vector2& uv2,
        const Texture2D& texture,
        const Color& tint0 = Color::White,
        const Color& tint1 = Color::White,
        const Color& tint2 = Color::White
    );

    // Quads
    void DrawQuad(const Math::Vector2& position, const Math::Vector2& size, const Color& color);
    void DrawRotatedQuad(const Math::Vector2& position, const Math::Vector2& size, float rotationRadians, const Color& color);

    // Textured Quads
    void DrawTexturedQuad(
        const Math::Vector2& position, const Math::Vector2& size,
        const Texture2D& texture,
        const Math::Vector2& uvMin = {0.0f, 0.0f}, const Math::Vector2& uvMax = {1.0f, 1.0f},
        const Color& tint = Color::White
    );

    void DrawRotatedTexturedQuad(
        const Math::Vector2& position, const Math::Vector2& size,
        float rotationRadians,
        const Texture2D& texture,
        const Math::Vector2& uvMin = {0.0f, 0.0f}, const Math::Vector2& uvMax = {1.0f, 1.0f},
        const Color& tint = Color::White
    );

    // Batch rendering helpers
    void BeginBatch(const Camera2D& camera) {
        m_ActiveBatchCamera = camera;
        m_HasActiveBatchCamera = true;
    }
    void EndBatch() {
        m_HasActiveBatchCamera = false;
    }

    // Render batch from Renderer2D directly to target framebuffer
    void RenderBatch(
        const std::vector<Vertex2D>& vertices,
        const std::vector<uint32_t>& indices,
        const std::vector<RenderBatch2D>& batches,
        const Camera2D* camera = nullptr
    );

private:
    std::shared_ptr<Framebuffer> m_Target;
    TextureFilterMode m_FilterMode = TextureFilterMode::Bilinear;
    Camera2D m_ActiveBatchCamera;
    bool m_HasActiveBatchCamera = false;

    uint32_t SampleTexture(const Texture2D& texture, float u, float v) const;
};

} // namespace Sharp::Renderer
