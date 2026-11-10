#pragma once

#include "Engine/2D/Renderer/Color.hpp"
#include <vector>
#include <cstdint>
#include <cstddef>

namespace Sharp::Renderer {

class Framebuffer {
public:
    Framebuffer() = default;
    Framebuffer(int32_t width, int32_t height, const Color& clearColor = Color::Black);
    ~Framebuffer() = default;

    void Resize(int32_t width, int32_t height, const Color& clearColor = Color::Black);
    void Clear(const Color& color);
    void Clear(uint32_t colorRGBA);

    [[nodiscard]] int32_t GetWidth() const noexcept { return m_Width; }
    [[nodiscard]] int32_t GetHeight() const noexcept { return m_Height; }
    [[nodiscard]] size_t GetPixelCount() const noexcept { return static_cast<size_t>(m_Width * m_Height); }
    [[nodiscard]] size_t GetByteSize() const noexcept { return static_cast<size_t>(m_Width * m_Height * 4); }
    [[nodiscard]] bool IsValid() const noexcept { return m_Width > 0 && m_Height > 0 && !m_Pixels.empty(); }

    // Direct pixel buffer access (contiguous RGBA32)
    [[nodiscard]] uint32_t* GetPixels32() noexcept { return m_Pixels.data(); }
    [[nodiscard]] const uint32_t* GetPixels32() const noexcept { return m_Pixels.data(); }
    [[nodiscard]] uint8_t* GetData() noexcept { return reinterpret_cast<uint8_t*>(m_Pixels.data()); }
    [[nodiscard]] const uint8_t* GetData() const noexcept { return reinterpret_cast<const uint8_t*>(m_Pixels.data()); }
    [[nodiscard]] const uint8_t* GetColorBuffer() const noexcept { return reinterpret_cast<const uint8_t*>(m_Pixels.data()); }
    [[nodiscard]] uint8_t* GetColorBuffer() noexcept { return reinterpret_cast<uint8_t*>(m_Pixels.data()); }
    [[nodiscard]] const std::vector<uint32_t>& GetBuffer() const noexcept { return m_Pixels; }

    // Pixel manipulation with bounds checking
    void SetPixel(int32_t x, int32_t y, const Color& color);
    void SetPixel(int32_t x, int32_t y, uint32_t colorRGBA);
    void SetPixelUnchecked(int32_t x, int32_t y, uint32_t colorRGBA) noexcept {
        m_Pixels[static_cast<size_t>(y * m_Width + x)] = colorRGBA;
    }

    [[nodiscard]] uint32_t GetPixel(int32_t x, int32_t y) const noexcept;
    [[nodiscard]] Color GetPixelColor(int32_t x, int32_t y) const noexcept;
    [[nodiscard]] uint32_t GetPixelUnchecked(int32_t x, int32_t y) const noexcept {
        return m_Pixels[static_cast<size_t>(y * m_Width + x)];
    }

    // Alpha blending helper
    static uint32_t BlendPixel(uint32_t dst, uint32_t src) noexcept;

    // Set pixel with standard alpha blending (Source Alpha + One Minus Source Alpha)
    void SetPixelBlend(int32_t x, int32_t y, uint32_t colorRGBA);
    void SetPixelBlend(int32_t x, int32_t y, const Color& color);

    [[nodiscard]] bool InBounds(int32_t x, int32_t y) const noexcept {
        return x >= 0 && x < m_Width && y >= 0 && y < m_Height;
    }

private:
    int32_t m_Width = 0;
    int32_t m_Height = 0;
    std::vector<uint32_t> m_Pixels; // RGBA32 format (0xAABBGGRR in little-endian)
};

} // namespace Sharp::Renderer
