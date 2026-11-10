#include "Engine/2D/Renderer/SoftwareRenderer2D.hpp"
#include <cmath>
#include <algorithm>

namespace Sharp::Renderer {

SoftwareRenderer2D::SoftwareRenderer2D(std::shared_ptr<Framebuffer> target)
    : m_Target(std::move(target)) {}

SoftwareRenderer2D::SoftwareRenderer2D(Framebuffer* rawTarget)
    : m_Target(rawTarget, [](Framebuffer*){}) {}

void SoftwareRenderer2D::Clear(const Color& color) {
    if (m_Target) {
        m_Target->Clear(color);
    }
}

// Bresenham's line algorithm
void SoftwareRenderer2D::DrawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, const Color& color) {
    if (!m_Target) return;

    int32_t dx = std::abs(x1 - x0);
    int32_t dy = -std::abs(y1 - y0);
    int32_t sx = (x0 < x1) ? 1 : -1;
    int32_t sy = (y0 < y1) ? 1 : -1;
    int32_t err = dx + dy;

    uint32_t colRGBA = color.ToRGBA8();

    while (true) {
        m_Target->SetPixelBlend(x0, y0, colRGBA);
        if (x0 == x1 && y0 == y1) break;
        int32_t e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void SoftwareRenderer2D::DrawLine(const Math::Vector2& p0, const Math::Vector2& p1, const Color& color) {
    DrawLine(
        static_cast<int32_t>(std::round(p0.x)),
        static_cast<int32_t>(std::round(p0.y)),
        static_cast<int32_t>(std::round(p1.x)),
        static_cast<int32_t>(std::round(p1.y)),
        color
    );
}

// Midpoint circle algorithm
void SoftwareRenderer2D::DrawCircle(int32_t centerX, int32_t centerY, int32_t radius, const Color& color) {
    if (!m_Target || radius < 0) return;

    uint32_t colRGBA = color.ToRGBA8();
    int32_t x = 0;
    int32_t y = radius;
    int32_t d = 3 - 2 * radius;

    auto plot8 = [&](int32_t cx, int32_t cy, int32_t px, int32_t py) {
        m_Target->SetPixelBlend(cx + px, cy + py, colRGBA);
        m_Target->SetPixelBlend(cx - px, cy + py, colRGBA);
        m_Target->SetPixelBlend(cx + px, cy - py, colRGBA);
        m_Target->SetPixelBlend(cx - px, cy - py, colRGBA);
        m_Target->SetPixelBlend(cx + py, cy + px, colRGBA);
        m_Target->SetPixelBlend(cx - py, cy + px, colRGBA);
        m_Target->SetPixelBlend(cx + py, cy - px, colRGBA);
        m_Target->SetPixelBlend(cx - py, cy - px, colRGBA);
    };

    plot8(centerX, centerY, x, y);

    while (y >= x) {
        x++;
        if (d > 0) {
            y--;
            d = d + 4 * (x - y) + 10;
        } else {
            d = d + 4 * x + 6;
        }
        plot8(centerX, centerY, x, y);
    }
}

void SoftwareRenderer2D::DrawFilledCircle(int32_t centerX, int32_t centerY, int32_t radius, const Color& color) {
    if (!m_Target || radius < 0) return;

    uint32_t colRGBA = color.ToRGBA8();
    int32_t r2 = radius * radius;

    int32_t minY = std::max(0, centerY - radius);
    int32_t maxY = std::min(m_Target->GetHeight() - 1, centerY + radius);

    for (int32_t y = minY; y <= maxY; ++y) {
        int32_t dy = y - centerY;
        int32_t dx = static_cast<int32_t>(std::sqrt(r2 - dy * dy));
        int32_t minX = std::max(0, centerX - dx);
        int32_t maxX = std::min(m_Target->GetWidth() - 1, centerX + dx);

        for (int32_t x = minX; x <= maxX; ++x) {
            m_Target->SetPixelBlend(x, y, colRGBA);
        }
    }
}

void SoftwareRenderer2D::DrawWireRect(int32_t x, int32_t y, int32_t width, int32_t height, const Color& color) {
    if (!m_Target || width <= 0 || height <= 0) return;

    DrawLine(x, y, x + width - 1, y, color);
    DrawLine(x + width - 1, y, x + width - 1, y + height - 1, color);
    DrawLine(x + width - 1, y + height - 1, x, y + height - 1, color);
    DrawLine(x, y + height - 1, x, y, color);
}

// Barycentric helper
static inline float EdgeFunction(const Math::Vector2& a, const Math::Vector2& b, const Math::Vector2& c) {
    return (c.x - a.x) * (b.y - a.y) - (c.y - a.y) * (b.x - a.x);
}

// Top-left fill rule test: avoids double rasterization of shared edges
static inline bool IsTopLeftEdge(const Math::Vector2& v0, const Math::Vector2& v1) {
    Math::Vector2 edge = v1 - v0;
    bool isTopEdge = (edge.y == 0.0f && edge.x > 0.0f);
    bool isLeftEdge = (edge.y < 0.0f);
    return isTopEdge || isLeftEdge;
}

void SoftwareRenderer2D::DrawFilledTriangle(
    const Math::Vector2& p0, const Math::Vector2& p1, const Math::Vector2& p2,
    const Color& c0, const Color& c1, const Color& c2
) {
    if (!m_Target) return;

    float area = EdgeFunction(p0, p1, p2);
    if (std::abs(area) < 1e-5f) return; // Degenerate triangle

    // Ensure counter-clockwise winding order for standard top-left fill rule
    Math::Vector2 v0 = p0, v1 = p1, v2 = p2;
    Color col0 = c0, col1 = c1, col2 = c2;
    if (area < 0.0f) {
        std::swap(v1, v2);
        std::swap(col1, col2);
        area = -area;
    }

    // Bounding box of the triangle clamped to target dimensions
    int32_t minX = std::max(0, static_cast<int32_t>(std::floor(std::min({v0.x, v1.x, v2.x}))));
    int32_t maxX = std::min(m_Target->GetWidth() - 1, static_cast<int32_t>(std::ceil(std::max({v0.x, v1.x, v2.x}))));
    int32_t minY = std::max(0, static_cast<int32_t>(std::floor(std::min({v0.y, v1.y, v2.y}))));
    int32_t maxY = std::min(m_Target->GetHeight() - 1, static_cast<int32_t>(std::ceil(std::max({v0.y, v1.y, v2.y}))));

    float invArea = 1.0f / area;

    bool tl0 = IsTopLeftEdge(v1, v2);
    bool tl1 = IsTopLeftEdge(v2, v0);
    bool tl2 = IsTopLeftEdge(v0, v1);

    for (int32_t y = minY; y <= maxY; ++y) {
        for (int32_t x = minX; x <= maxX; ++x) {
            Math::Vector2 p(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);

            float w0 = EdgeFunction(v1, v2, p);
            float w1 = EdgeFunction(v2, v0, p);
            float w2 = EdgeFunction(v0, v1, p);

            bool inside0 = tl0 ? (w0 >= 0.0f) : (w0 > 0.0f);
            bool inside1 = tl1 ? (w1 >= 0.0f) : (w1 > 0.0f);
            bool inside2 = tl2 ? (w2 >= 0.0f) : (w2 > 0.0f);

            if (inside0 && inside1 && inside2) {
                float b0 = w0 * invArea;
                float b1 = w1 * invArea;
                float b2 = w2 * invArea;

                float r = b0 * col0.r + b1 * col1.r + b2 * col2.r;
                float g = b0 * col0.g + b1 * col1.g + b2 * col2.g;
                float b = b0 * col0.b + b1 * col1.b + b2 * col2.b;
                float a = b0 * col0.a + b1 * col1.a + b2 * col2.a;

                Color interpColor(r, g, b, a);
                m_Target->SetPixelBlend(x, y, interpColor.ToRGBA8());
            }
        }
    }
}

void SoftwareRenderer2D::DrawFilledTriangle(
    const Math::Vector2& p0, const Math::Vector2& p1, const Math::Vector2& p2,
    const Color& color
) {
    DrawFilledTriangle(p0, p1, p2, color, color, color);
}

uint32_t SoftwareRenderer2D::SampleTexture(const Texture2D& texture, float u, float v) const {
    int32_t w = texture.GetWidth();
    int32_t h = texture.GetHeight();
    if (w <= 0 || h <= 0) return 0;

    // Wrap / clamp UV
    u = u - std::floor(u);
    v = v - std::floor(v);

    if (m_FilterMode == TextureFilterMode::Nearest) {
        int32_t px = std::clamp(static_cast<int32_t>(u * static_cast<float>(w)), 0, w - 1);
        int32_t py = std::clamp(static_cast<int32_t>(v * static_cast<float>(h)), 0, h - 1);
        Color32 c = texture.GetPixel(px, py);
        return (static_cast<uint32_t>(c.r)) |
               (static_cast<uint32_t>(c.g) << 8) |
               (static_cast<uint32_t>(c.b) << 16) |
               (static_cast<uint32_t>(c.a) << 24);
    }

    // Bilinear filtering
    float fx = u * static_cast<float>(w) - 0.5f;
    float fy = v * static_cast<float>(h) - 0.5f;

    int32_t x0 = static_cast<int32_t>(std::floor(fx));
    int32_t y0 = static_cast<int32_t>(std::floor(fy));
    int32_t x1 = x0 + 1;
    int32_t y1 = y0 + 1;

    float s = fx - static_cast<float>(x0);
    float t = fy - static_cast<float>(y0);

    x0 = std::clamp(x0, 0, w - 1);
    x1 = std::clamp(x1, 0, w - 1);
    y0 = std::clamp(y0, 0, h - 1);
    y1 = std::clamp(y1, 0, h - 1);

    Color32 c00 = texture.GetPixel(x0, y0);
    Color32 c10 = texture.GetPixel(x1, y0);
    Color32 c01 = texture.GetPixel(x0, y1);
    Color32 c11 = texture.GetPixel(x1, y1);

    auto bilerp = [s, t](uint8_t v00, uint8_t v10, uint8_t v01, uint8_t v11) -> uint32_t {
        float top = (1.0f - s) * v00 + s * v10;
        float bot = (1.0f - s) * v01 + s * v11;
        float val = (1.0f - t) * top + t * bot;
        return static_cast<uint32_t>(std::clamp(std::round(val), 0.0f, 255.0f));
    };

    uint32_t r = bilerp(c00.r, c10.r, c01.r, c11.r);
    uint32_t g = bilerp(c00.g, c10.g, c01.g, c11.g);
    uint32_t b = bilerp(c00.b, c10.b, c01.b, c11.b);
    uint32_t a = bilerp(c00.a, c10.a, c01.a, c11.a);

    return r | (g << 8) | (b << 16) | (a << 24);
}

void SoftwareRenderer2D::DrawTexturedTriangle(
    const Math::Vector2& p0, const Math::Vector2& p1, const Math::Vector2& p2,
    const Math::Vector2& uv0, const Math::Vector2& uv1, const Math::Vector2& uv2,
    const Texture2D& texture,
    const Color& tint0, const Color& tint1, const Color& tint2
) {
    if (!m_Target) return;

    float area = EdgeFunction(p0, p1, p2);
    if (std::abs(area) < 1e-5f) return;

    Math::Vector2 v0 = p0, v1 = p1, v2 = p2;
    Math::Vector2 tex0 = uv0, tex1 = uv1, tex2 = uv2;
    Color t0 = tint0, t1 = tint1, t2 = tint2;

    if (area < 0.0f) {
        std::swap(v1, v2);
        std::swap(tex1, tex2);
        std::swap(t1, t2);
        area = -area;
    }

    int32_t minX = std::max(0, static_cast<int32_t>(std::floor(std::min({v0.x, v1.x, v2.x}))));
    int32_t maxX = std::min(m_Target->GetWidth() - 1, static_cast<int32_t>(std::ceil(std::max({v0.x, v1.x, v2.x}))));
    int32_t minY = std::max(0, static_cast<int32_t>(std::floor(std::min({v0.y, v1.y, v2.y}))));
    int32_t maxY = std::min(m_Target->GetHeight() - 1, static_cast<int32_t>(std::ceil(std::max({v0.y, v1.y, v2.y}))));

    float invArea = 1.0f / area;

    bool tl0 = IsTopLeftEdge(v1, v2);
    bool tl1 = IsTopLeftEdge(v2, v0);
    bool tl2 = IsTopLeftEdge(v0, v1);

    for (int32_t y = minY; y <= maxY; ++y) {
        for (int32_t x = minX; x <= maxX; ++x) {
            Math::Vector2 p(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);

            float w0 = EdgeFunction(v1, v2, p);
            float w1 = EdgeFunction(v2, v0, p);
            float w2 = EdgeFunction(v0, v1, p);

            bool inside0 = tl0 ? (w0 >= 0.0f) : (w0 > 0.0f);
            bool inside1 = tl1 ? (w1 >= 0.0f) : (w1 > 0.0f);
            bool inside2 = tl2 ? (w2 >= 0.0f) : (w2 > 0.0f);

            if (inside0 && inside1 && inside2) {
                float b0 = w0 * invArea;
                float b1 = w1 * invArea;
                float b2 = w2 * invArea;

                float u = b0 * tex0.x + b1 * tex1.x + b2 * tex2.x;
                float v = b0 * tex0.y + b1 * tex1.y + b2 * tex2.y;

                float tr = b0 * t0.r + b1 * t1.r + b2 * t2.r;
                float tg = b0 * t0.g + b1 * t1.g + b2 * t2.g;
                float tb = b0 * t0.b + b1 * t1.b + b2 * t2.b;
                float ta = b0 * t0.a + b1 * t1.a + b2 * t2.a;

                uint32_t texPixel = SampleTexture(texture, u, v);
                uint32_t pr = texPixel & 0xFF;
                uint32_t pg = (texPixel >> 8) & 0xFF;
                uint32_t pb = (texPixel >> 16) & 0xFF;
                uint32_t pa = (texPixel >> 24) & 0xFF;

                uint32_t finalR = static_cast<uint32_t>(std::clamp(pr * tr, 0.0f, 255.0f));
                uint32_t finalG = static_cast<uint32_t>(std::clamp(pg * tg, 0.0f, 255.0f));
                uint32_t finalB = static_cast<uint32_t>(std::clamp(pb * tb, 0.0f, 255.0f));
                uint32_t finalA = static_cast<uint32_t>(std::clamp(pa * ta, 0.0f, 255.0f));

                uint32_t blendedCol = finalR | (finalG << 8) | (finalB << 16) | (finalA << 24);
                m_Target->SetPixelBlend(x, y, blendedCol);
            }
        }
    }
}

void SoftwareRenderer2D::DrawQuad(const Math::Vector2& position, const Math::Vector2& size, const Color& color) {
    Math::Vector2 half = size * 0.5f;
    Math::Vector2 p0 = position + Math::Vector2(-half.x, -half.y);
    Math::Vector2 p1 = position + Math::Vector2( half.x, -half.y);
    Math::Vector2 p2 = position + Math::Vector2( half.x,  half.y);
    Math::Vector2 p3 = position + Math::Vector2(-half.x,  half.y);

    DrawFilledTriangle(p0, p1, p2, color);
    DrawFilledTriangle(p2, p3, p0, color);
}

void SoftwareRenderer2D::DrawRotatedQuad(const Math::Vector2& position, const Math::Vector2& size, float rotationRadians, const Color& color) {
    Math::Vector2 half = size * 0.5f;
    Math::Vector2 p0 = position + Math::Vector2(-half.x, -half.y).Rotated(rotationRadians);
    Math::Vector2 p1 = position + Math::Vector2( half.x, -half.y).Rotated(rotationRadians);
    Math::Vector2 p2 = position + Math::Vector2( half.x,  half.y).Rotated(rotationRadians);
    Math::Vector2 p3 = position + Math::Vector2(-half.x,  half.y).Rotated(rotationRadians);

    DrawFilledTriangle(p0, p1, p2, color);
    DrawFilledTriangle(p2, p3, p0, color);
}

void SoftwareRenderer2D::DrawTexturedQuad(
    const Math::Vector2& position, const Math::Vector2& size,
    const Texture2D& texture,
    const Math::Vector2& uvMin, const Math::Vector2& uvMax,
    const Color& tint
) {
    Math::Vector2 half = size * 0.5f;
    Math::Vector2 p0 = position + Math::Vector2(-half.x, -half.y);
    Math::Vector2 p1 = position + Math::Vector2( half.x, -half.y);
    Math::Vector2 p2 = position + Math::Vector2( half.x,  half.y);
    Math::Vector2 p3 = position + Math::Vector2(-half.x,  half.y);

    Math::Vector2 uv0(uvMin.x, uvMin.y);
    Math::Vector2 uv1(uvMax.x, uvMin.y);
    Math::Vector2 uv2(uvMax.x, uvMax.y);
    Math::Vector2 uv3(uvMin.x, uvMax.y);

    DrawTexturedTriangle(p0, p1, p2, uv0, uv1, uv2, texture, tint, tint, tint);
    DrawTexturedTriangle(p2, p3, p0, uv2, uv3, uv0, texture, tint, tint, tint);
}

void SoftwareRenderer2D::DrawRotatedTexturedQuad(
    const Math::Vector2& position, const Math::Vector2& size,
    float rotationRadians,
    const Texture2D& texture,
    const Math::Vector2& uvMin, const Math::Vector2& uvMax,
    const Color& tint
) {
    Math::Vector2 half = size * 0.5f;
    Math::Vector2 p0 = position + Math::Vector2(-half.x, -half.y).Rotated(rotationRadians);
    Math::Vector2 p1 = position + Math::Vector2( half.x, -half.y).Rotated(rotationRadians);
    Math::Vector2 p2 = position + Math::Vector2( half.x,  half.y).Rotated(rotationRadians);
    Math::Vector2 p3 = position + Math::Vector2(-half.x,  half.y).Rotated(rotationRadians);

    Math::Vector2 uv0(uvMin.x, uvMin.y);
    Math::Vector2 uv1(uvMax.x, uvMin.y);
    Math::Vector2 uv2(uvMax.x, uvMax.y);
    Math::Vector2 uv3(uvMin.x, uvMax.y);

    DrawTexturedTriangle(p0, p1, p2, uv0, uv1, uv2, texture, tint, tint, tint);
    DrawTexturedTriangle(p2, p3, p0, uv2, uv3, uv0, texture, tint, tint, tint);
}

void SoftwareRenderer2D::RenderBatch(
    const std::vector<Vertex2D>& vertices,
    const std::vector<uint32_t>& indices,
    const std::vector<RenderBatch2D>& batches,
    const Camera2D* camera
) {
    if (!m_Target) return;

    auto transformPos = [&](const Math::Vector2& pos) -> Math::Vector2 {
        if (camera) {
            return camera->WorldToScreen(pos);
        }
        return pos;
    };

    for (const auto& batch : batches) {
        for (uint32_t i = 0; i < batch.indexCount; i += 3) {
            if (i + 2 >= batch.indexCount) break;

            uint32_t idx0 = indices[batch.indexOffset + i + 0];
            uint32_t idx1 = indices[batch.indexOffset + i + 1];
            uint32_t idx2 = indices[batch.indexOffset + i + 2];

            if (idx0 >= vertices.size() || idx1 >= vertices.size() || idx2 >= vertices.size()) continue;

            const auto& v0 = vertices[idx0];
            const auto& v1 = vertices[idx1];
            const auto& v2 = vertices[idx2];

            Math::Vector2 p0 = transformPos(v0.position);
            Math::Vector2 p1 = transformPos(v1.position);
            Math::Vector2 p2 = transformPos(v2.position);

            if (batch.texture) {
                DrawTexturedTriangle(p0, p1, p2, v0.texCoord, v1.texCoord, v2.texCoord, *batch.texture, v0.color, v1.color, v2.color);
            } else {
                DrawFilledTriangle(p0, p1, p2, v0.color, v1.color, v2.color);
            }
        }
    }
}

} // namespace Sharp::Renderer
