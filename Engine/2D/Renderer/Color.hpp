#pragma once

#include <cstdint>
#include <algorithm>

namespace Sharp::Renderer {

struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;

    constexpr Color() = default;
    constexpr Color(float r_, float g_, float b_, float a_ = 1.0f)
        : r(r_), g(g_), b(b_), a(a_) {}

    static const Color White;
    static const Color Black;
    static const Color Red;
    static const Color Green;
    static const Color Blue;
    static const Color Yellow;
    static const Color Cyan;
    static const Color Magenta;
    static const Color Transparent;

    constexpr bool operator==(const Color& rhs) const {
        return r == rhs.r && g == rhs.g && b == rhs.b && a == rhs.a;
    }
    constexpr bool operator!=(const Color& rhs) const { return !(*this == rhs); }

    [[nodiscard]] uint32_t ToRGBA8() const {
        uint8_t R = static_cast<uint8_t>(std::clamp(r * 255.0f, 0.0f, 255.0f));
        uint8_t G = static_cast<uint8_t>(std::clamp(g * 255.0f, 0.0f, 255.0f));
        uint8_t B = static_cast<uint8_t>(std::clamp(b * 255.0f, 0.0f, 255.0f));
        uint8_t A = static_cast<uint8_t>(std::clamp(a * 255.0f, 0.0f, 255.0f));
        return (static_cast<uint32_t>(R)) |
               (static_cast<uint32_t>(G) << 8) |
               (static_cast<uint32_t>(B) << 16) |
               (static_cast<uint32_t>(A) << 24);
    }

    static Color FromRGBA8(uint32_t rgba) {
        float R = (rgba & 0xFF) / 255.0f;
        float G = ((rgba >> 8) & 0xFF) / 255.0f;
        float B = ((rgba >> 16) & 0xFF) / 255.0f;
        float A = ((rgba >> 24) & 0xFF) / 255.0f;
        return Color(R, G, B, A);
    }
};

inline const Color Color::White = Color(1.0f, 1.0f, 1.0f, 1.0f);
inline const Color Color::Black = Color(0.0f, 0.0f, 0.0f, 1.0f);
inline const Color Color::Red = Color(1.0f, 0.0f, 0.0f, 1.0f);
inline const Color Color::Green = Color(0.0f, 1.0f, 0.0f, 1.0f);
inline const Color Color::Blue = Color(0.0f, 0.0f, 1.0f, 1.0f);
inline const Color Color::Yellow = Color(1.0f, 1.0f, 0.0f, 1.0f);
inline const Color Color::Cyan = Color(0.0f, 1.0f, 1.0f, 1.0f);
inline const Color Color::Magenta = Color(1.0f, 0.0f, 1.0f, 1.0f);
inline const Color Color::Transparent = Color(0.0f, 0.0f, 0.0f, 0.0f);

} // namespace Sharp::Renderer
