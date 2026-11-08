#pragma once

#include "Engine/2D/Renderer/Color.hpp"
#include <vector>
#include <string>
#include <cstdint>
#include <memory>

namespace Sharp::Renderer {

struct Color32 {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 255;

    bool operator==(const Color32& other) const {
        return r == other.r && g == other.g && b == other.b && a == other.a;
    }
    bool operator!=(const Color32& other) const {
        return !(*this == other);
    }
};

class Texture2D {
public:
    Texture2D() = default;
    Texture2D(int32_t width, int32_t height, const Color32& clearColor = {0, 0, 0, 0});
    Texture2D(int32_t width, int32_t height, std::vector<uint8_t> pixelData);
    ~Texture2D() = default;

    // Factory methods
    static std::shared_ptr<Texture2D> Create(int32_t width, int32_t height, const Color32& clearColor = {0, 0, 0, 0});
    static std::shared_ptr<Texture2D> LoadFromFile(const std::string& filepath);
    static std::shared_ptr<Texture2D> LoadFromMemory(const uint8_t* data, size_t size);

    [[nodiscard]] int32_t GetWidth() const { return m_Width; }
    [[nodiscard]] int32_t GetHeight() const { return m_Height; }
    [[nodiscard]] int32_t GetChannels() const { return 4; } // Always RGBA32 (4 bytes per pixel)
    [[nodiscard]] bool IsValid() const { return m_Width > 0 && m_Height > 0 && !m_Pixels.empty(); }

    // Direct CPU pixel buffer access
    [[nodiscard]] const std::vector<uint8_t>& GetPixelBuffer() const { return m_Pixels; }
    [[nodiscard]] const uint8_t* GetData() const { return m_Pixels.data(); }
    [[nodiscard]] uint8_t* GetData() { return m_Pixels.data(); }
    [[nodiscard]] size_t GetByteSize() const { return m_Pixels.size(); }

    // Pixel manipulation
    [[nodiscard]] Color32 GetPixel(int32_t x, int32_t y) const;
    [[nodiscard]] Color GetPixelColor(int32_t x, int32_t y) const;
    void SetPixel(int32_t x, int32_t y, const Color32& color);
    void SetPixel(int32_t x, int32_t y, const Color& color);

    // UV sampling methods (support PNG & JPG textures)
    [[nodiscard]] Color SampleNearest(float u, float v) const;
    [[nodiscard]] Color SampleBilinear(float u, float v) const;

private:
    int32_t m_Width = 0;
    int32_t m_Height = 0;
    std::vector<uint8_t> m_Pixels; // Contiguous RGBA bytes
};

} // namespace Sharp::Renderer
