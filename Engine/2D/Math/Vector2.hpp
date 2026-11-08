#pragma once

#include <cmath>
#include <iostream>
#include <string>

namespace Sharp::Math {

struct Vector2 {
    float x = 0.0f;
    float y = 0.0f;

    constexpr Vector2() = default;
    constexpr Vector2(float x_, float y_) : x(x_), y(y_) {}

    // Constant vectors
    static const Vector2 Zero;
    static const Vector2 One;
    static const Vector2 Up;
    static const Vector2 Down;
    static const Vector2 Left;
    static const Vector2 Right;

    // Vector operations
    constexpr Vector2 operator+(const Vector2& rhs) const { return {x + rhs.x, y + rhs.y}; }
    constexpr Vector2 operator-(const Vector2& rhs) const { return {x - rhs.x, y - rhs.y}; }
    constexpr Vector2 operator*(float scalar) const { return {x * scalar, y * scalar}; }
    friend constexpr Vector2 operator*(float scalar, const Vector2& v) { return {v.x * scalar, v.y * scalar}; }
    constexpr Vector2 operator/(float scalar) const { return {x / scalar, y / scalar}; }

    constexpr Vector2 operator-() const { return {-x, -y}; }

    Vector2& operator+=(const Vector2& rhs) { x += rhs.x; y += rhs.y; return *this; }
    Vector2& operator-=(const Vector2& rhs) { x -= rhs.x; y -= rhs.y; return *this; }
    Vector2& operator*=(float scalar) { x *= scalar; y *= scalar; return *this; }
    Vector2& operator/=(float scalar) { x /= scalar; y /= scalar; return *this; }

    constexpr bool operator==(const Vector2& rhs) const {
        return std::abs(x - rhs.x) < 1e-5f && std::abs(y - rhs.y) < 1e-5f;
    }
    constexpr bool operator!=(const Vector2& rhs) const { return !(*this == rhs); }

    [[nodiscard]] constexpr float Dot(const Vector2& rhs) const { return x * rhs.x + y * rhs.y; }
    [[nodiscard]] constexpr float Cross(const Vector2& rhs) const { return x * rhs.y - y * rhs.x; }

    [[nodiscard]] constexpr float LengthSquared() const { return x * x + y * y; }
    [[nodiscard]] float Length() const { return std::sqrt(LengthSquared()); }

    [[nodiscard]] Vector2 Normalized() const {
        float len = Length();
        if (len > 1e-6f) {
            return *this / len;
        }
        return {0.0f, 0.0f};
    }

    void Normalize() {
        *this = Normalized();
    }

    [[nodiscard]] float Distance(const Vector2& rhs) const {
        return (*this - rhs).Length();
    }

    [[nodiscard]] constexpr float DistanceSquared(const Vector2& rhs) const {
        return (*this - rhs).LengthSquared();
    }

    [[nodiscard]] Vector2 Perpendicular() const {
        return {-y, x};
    }

    [[nodiscard]] Vector2 Reflect(const Vector2& normal) const {
        return *this - normal * (2.0f * Dot(normal));
    }

    [[nodiscard]] Vector2 Rotated(float radians) const {
        float c = std::cos(radians);
        float s = std::sin(radians);
        return {x * c - y * s, x * s + y * c};
    }

    [[nodiscard]] float Angle() const {
        return std::atan2(y, x);
    }
};

inline std::ostream& operator<<(std::ostream& os, const Vector2& v) {
    return os << "(" << v.x << ", " << v.y << ")";
}

} // namespace Sharp::Math
