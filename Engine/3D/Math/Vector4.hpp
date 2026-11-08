#pragma once

#include "Engine/3D/Math/Vector3.hpp"
#include <cmath>
#include <iostream>

namespace Sharp::Math {

struct Vector4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;

    constexpr Vector4() = default;
    constexpr Vector4(float x_, float y_, float z_, float w_ = 1.0f) : x(x_), y(y_), z(z_), w(w_) {}
    constexpr Vector4(const Vector3& v, float w_ = 1.0f) : x(v.x), y(v.y), z(v.z), w(w_) {}

    // Static constants
    static const Vector4 Zero;
    static const Vector4 One;

    // Conversions
    [[nodiscard]] constexpr Vector3 ToVector3() const { return {x, y, z}; }
    [[nodiscard]] Vector3 PerspectiveDivided() const {
        if (std::abs(w) > 1e-6f) {
            float invW = 1.0f / w;
            return {x * invW, y * invW, z * invW};
        }
        return {x, y, z};
    }

    // Arithmetic operators
    constexpr Vector4 operator+(const Vector4& rhs) const { return {x + rhs.x, y + rhs.y, z + rhs.z, w + rhs.w}; }
    constexpr Vector4 operator-(const Vector4& rhs) const { return {x - rhs.x, y - rhs.y, z - rhs.z, w - rhs.w}; }
    constexpr Vector4 operator*(float scalar) const { return {x * scalar, y * scalar, z * scalar, w * scalar}; }
    friend constexpr Vector4 operator*(float scalar, const Vector4& v) { return {v.x * scalar, v.y * scalar, v.z * scalar, v.w * scalar}; }
    constexpr Vector4 operator/(float scalar) const { return {x / scalar, y / scalar, z / scalar, w / scalar}; }
    constexpr Vector4 operator-() const { return {-x, -y, -z, -w}; }

    Vector4& operator+=(const Vector4& rhs) { x += rhs.x; y += rhs.y; z += rhs.z; w += rhs.w; return *this; }
    Vector4& operator-=(const Vector4& rhs) { x -= rhs.x; y -= rhs.y; z -= rhs.z; w -= rhs.w; return *this; }
    Vector4& operator*=(float scalar) { x *= scalar; y *= scalar; z *= scalar; w *= scalar; return *this; }
    Vector4& operator/=(float scalar) { x /= scalar; y /= scalar; z /= scalar; w /= scalar; return *this; }

    constexpr bool operator==(const Vector4& rhs) const {
        return std::abs(x - rhs.x) < 1e-5f && std::abs(y - rhs.y) < 1e-5f &&
               std::abs(z - rhs.z) < 1e-5f && std::abs(w - rhs.w) < 1e-5f;
    }
    constexpr bool operator!=(const Vector4& rhs) const { return !(*this == rhs); }

    [[nodiscard]] constexpr float Dot(const Vector4& rhs) const {
        return x * rhs.x + y * rhs.y + z * rhs.z + w * rhs.w;
    }

    static constexpr float Dot(const Vector4& a, const Vector4& b) {
        return a.Dot(b);
    }
};

inline std::ostream& operator<<(std::ostream& os, const Vector4& v) {
    return os << "(" << v.x << ", " << v.y << ", " << v.z << ", " << v.w << ")";
}

} // namespace Sharp::Math
