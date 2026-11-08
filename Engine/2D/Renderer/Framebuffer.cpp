#include "Engine/2D/Renderer/Framebuffer.hpp"
#include <algorithm>
#include <cstring>

namespace Sharp::Renderer {

Framebuffer::Framebuffer(int32_t width, int32_t height, const Color& clearColor)
    : m_Width(std::max(0, width)), m_Height(std::max(0, height)) {
    if (m_Width > 0 && m_Height > 0) {
        m_Pixels.assign(static_cast<size_t>(m_Width * m_Height), clearColor.ToRGBA8());
    }
}

void Framebuffer::Resize(int32_t width, int32_t height, const Color& clearColor) {
    m_Width = std::max(0, width);
    m_Height = std::max(0, height);
    m_Pixels.assign(static_cast<size_t>(m_Width * m_Height), clearColor.ToRGBA8());
}

void Framebuffer::Clear(const Color& color) {
    Clear(color.ToRGBA8());
}

void Framebuffer::Clear(uint32_t colorRGBA) {
    std::fill(m_Pixels.begin(), m_Pixels.end(), colorRGBA);
}

void Framebuffer::SetPixel(int32_t x, int32_t y, const Color& color) {
    SetPixel(x, y, color.ToRGBA8());
}

void Framebuffer::SetPixel(int32_t x, int32_t y, uint32_t colorRGBA) {
    if (InBounds(x, y)) {
        m_Pixels[static_cast<size_t>(y * m_Width + x)] = colorRGBA;
    }
}

uint32_t Framebuffer::GetPixel(int32_t x, int32_t y) const noexcept {
    if (!InBounds(x, y)) {
        return 0;
    }
    return m_Pixels[static_cast<size_t>(y * m_Width + x)];
}

Color Framebuffer::GetPixelColor(int32_t x, int32_t y) const noexcept {
    return Color::FromRGBA8(GetPixel(x, y));
}

uint32_t Framebuffer::BlendPixel(uint32_t dst, uint32_t src) noexcept {
    uint32_t sa = (src >> 24) & 0xFF;
    if (sa == 0) return dst;
    if (sa == 255) return src;

    uint32_t invSa = 255 - sa;

    uint32_t sr = src & 0xFF;
    uint32_t sg = (src >> 8) & 0xFF;
    uint32_t sb = (src >> 16) & 0xFF;

    uint32_t dr = dst & 0xFF;
    uint32_t dg = (dst >> 8) & 0xFF;
    uint32_t db = (dst >> 16) & 0xFF;
    uint32_t da = (dst >> 24) & 0xFF;

    uint32_t outR = (sr * sa + dr * invSa + 127) / 255;
    uint32_t outG = (sg * sa + dg * invSa + 127) / 255;
    uint32_t outB = (sb * sa + db * invSa + 127) / 255;
    uint32_t outA = sa + (da * invSa + 127) / 255;

    return (std::min(outR, 255u)) |
           (std::min(outG, 255u) << 8) |
           (std::min(outB, 255u) << 16) |
           (std::min(outA, 255u) << 24);
}

void Framebuffer::SetPixelBlend(int32_t x, int32_t y, uint32_t colorRGBA) {
    if (InBounds(x, y)) {
        size_t idx = static_cast<size_t>(y * m_Width + x);
        m_Pixels[idx] = BlendPixel(m_Pixels[idx], colorRGBA);
    }
}

void Framebuffer::SetPixelBlend(int32_t x, int32_t y, const Color& color) {
    SetPixelBlend(x, y, color.ToRGBA8());
}

} // namespace Sharp::Renderer
