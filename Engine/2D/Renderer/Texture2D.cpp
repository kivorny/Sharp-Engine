#include "Engine/2D/Renderer/Texture2D.hpp"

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
    if (!data) {
        return nullptr;
    }

    std::vector<uint8_t> pixels(data, data + (w * h * 4));
    stbi_image_free(data);

    return std::make_shared<Texture2D>(w, h, std::move(pixels));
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

} // namespace Sharp::Renderer
