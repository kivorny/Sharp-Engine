#include "Engine/2D/Renderer/Texture2D.hpp"
#include "Engine/Platform/AndroidAssetManager.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include "Engine/Vendor/stb_image.h"

#include <algorithm>
#include <iostream>

namespace Sharp::Renderer {

Texture2D::Texture2D(int32_t width, int32_t height, const Color32& clearColor)
    : m_Width(std::max(0, width)), m_Height(std::max(0, height)) {
    if (m_Width > 0 && m_Height > 0) {
        m_Pixels.resize(static_cast<size_t>(m_Width * m_Height * 4));
        for (int32_t i = 0; i < m_Width * m_Height; ++i) {
            m_Pixels[i * 4 + 0] = clearColor.r;
            m_Pixels[i * 4 + 1] = clearColor.g;
            m_Pixels[i * 4 + 2] = clearColor.b;
            m_Pixels[i * 4 + 3] = clearColor.a;
        }
    }
}

Texture2D::Texture2D(int32_t width, int32_t height, std::vector<uint8_t> pixelData)
    : m_Width(std::max(0, width)), m_Height(std::max(0, height)), m_Pixels(std::move(pixelData)) {
    if (static_cast<size_t>(m_Width * m_Height * 4) != m_Pixels.size()) {
        m_Pixels.resize(static_cast<size_t>(m_Width * m_Height * 4), 0);
    }
}

std::shared_ptr<Texture2D> Texture2D::Create(int32_t width, int32_t height, const Color32& clearColor) {
    return std::make_shared<Texture2D>(width, height, clearColor);
}

std::shared_ptr<Texture2D> Texture2D::LoadFromFile(const std::string& filepath) {
    int w = 0, h = 0, channels = 0;
    stbi_set_flip_vertically_on_load(false);
    uint8_t* data = stbi_load(filepath.c_str(), &w, &h, &channels, 4); // Force 4 channels (RGBA)
    if (data) {
        std::vector<uint8_t> pixels(data, data + (w * h * 4));
        stbi_image_free(data);
        return std::make_shared<Texture2D>(w, h, std::move(pixels));
    }

    // Fallback: If running on Android or file not accessible directly on filesystem, try APK assets
    std::vector<uint8_t> assetData;
    if (Sharp::Platform::AndroidAssetManager::ReadAsset(filepath, assetData)) {
        return LoadFromMemory(assetData.data(), assetData.size());
    }

    return nullptr;
}

std::shared_ptr<Texture2D> Texture2D::LoadFromMemory(const uint8_t* data, size_t size) {
    if (!data || size == 0) return nullptr;

    int w = 0, h = 0, channels = 0;
    stbi_set_flip_vertically_on_load(false);
    uint8_t* decoded = stbi_load_from_memory(data, static_cast<int>(size), &w, &h, &channels, 4);
    if (!decoded) {
        return nullptr;
    }

    std::vector<uint8_t> pixels(decoded, decoded + (w * h * 4));
    stbi_image_free(decoded);

    return std::make_shared<Texture2D>(w, h, std::move(pixels));
}

Color32 Texture2D::GetPixel(int32_t x, int32_t y) const {
    if (x < 0 || x >= m_Width || y < 0 || y >= m_Height || m_Pixels.empty()) {
        return Color32{0, 0, 0, 0};
    }
    size_t index = static_cast<size_t>((y * m_Width + x) * 4);
    return Color32{
        m_Pixels[index + 0],
        m_Pixels[index + 1],
        m_Pixels[index + 2],
        m_Pixels[index + 3]
    };
}

Color Texture2D::GetPixelColor(int32_t x, int32_t y) const {
    Color32 c = GetPixel(x, y);
    return Color(
        static_cast<float>(c.r) / 255.0f,
        static_cast<float>(c.g) / 255.0f,
        static_cast<float>(c.b) / 255.0f,
        static_cast<float>(c.a) / 255.0f
    );
}

void Texture2D::SetPixel(int32_t x, int32_t y, const Color32& color) {
    if (x < 0 || x >= m_Width || y < 0 || y >= m_Height) return;
    size_t index = static_cast<size_t>((y * m_Width + x) * 4);
    if (index + 3 < m_Pixels.size()) {
        m_Pixels[index + 0] = color.r;
        m_Pixels[index + 1] = color.g;
        m_Pixels[index + 2] = color.b;
        m_Pixels[index + 3] = color.a;
    }
}

void Texture2D::SetPixel(int32_t x, int32_t y, const Color& color) {
    Color32 c{
        static_cast<uint8_t>(std::clamp(color.r * 255.0f, 0.0f, 255.0f)),
        static_cast<uint8_t>(std::clamp(color.g * 255.0f, 0.0f, 255.0f)),
        static_cast<uint8_t>(std::clamp(color.b * 255.0f, 0.0f, 255.0f)),
        static_cast<uint8_t>(std::clamp(color.a * 255.0f, 0.0f, 255.0f))
    };
    SetPixel(x, y, c);
}

Color Texture2D::SampleNearest(float u, float v) const {
    if (m_Width <= 0 || m_Height <= 0) return Color::Transparent;
    u = u - std::floor(u);
    v = v - std::floor(v);
    int32_t px = std::clamp(static_cast<int32_t>(u * static_cast<float>(m_Width)), 0, m_Width - 1);
    int32_t py = std::clamp(static_cast<int32_t>(v * static_cast<float>(m_Height)), 0, m_Height - 1);
    return GetPixelColor(px, py);
}

Color Texture2D::SampleBilinear(float u, float v) const {
    if (m_Width <= 0 || m_Height <= 0) return Color::Transparent;
    u = u - std::floor(u);
    v = v - std::floor(v);

    float fx = u * static_cast<float>(m_Width) - 0.5f;
    float fy = v * static_cast<float>(m_Height) - 0.5f;

    int32_t x0 = static_cast<int32_t>(std::floor(fx));
    int32_t y0 = static_cast<int32_t>(std::floor(fy));
    int32_t x1 = x0 + 1;
    int32_t y1 = y0 + 1;

    float s = fx - static_cast<float>(x0);
    float t = fy - static_cast<float>(y0);

    x0 = std::clamp(x0, 0, m_Width - 1);
    x1 = std::clamp(x1, 0, m_Width - 1);
    y0 = std::clamp(y0, 0, m_Height - 1);
    y1 = std::clamp(y1, 0, m_Height - 1);

    Color c00 = GetPixelColor(x0, y0);
    Color c10 = GetPixelColor(x1, y0);
    Color c01 = GetPixelColor(x0, y1);
    Color c11 = GetPixelColor(x1, y1);

    auto bilerp = [s, t](float v00, float v10, float v01, float v11) -> float {
        float top = (1.0f - s) * v00 + s * v10;
        float bot = (1.0f - s) * v01 + s * v11;
        return (1.0f - t) * top + t * bot;
    };

    return Color(
        bilerp(c00.r, c10.r, c01.r, c11.r),
        bilerp(c00.g, c10.g, c01.g, c11.g),
        bilerp(c00.b, c10.b, c01.b, c11.b),
        bilerp(c00.a, c10.a, c01.a, c11.a)
    );
}

} // namespace Sharp::Renderer
