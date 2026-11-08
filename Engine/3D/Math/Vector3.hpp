#pragma once

#include <cmath>
#include <iostream>

namespace Sharp::Math {

struct Vector3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Vector3() = default;
    constexpr Vector3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}

    // Static constants
    static const Vector3 Zero;
    static const Vector3 One;
    static const Vector3 Up;
    static const Vector3 Down;
    static const Vector3 Forward;
    static const Vector3 Back;
    static const Vector3 Left;
    static const Vector3 Right;

    // Static helper methods
    static constexpr Vector3 ZeroVec() { return {0.0f, 0.0f, 0.0f}; }
    static constexpr Vector3 OneVec() { return {1.0f, 1.0f, 1.0f}; }
    static constexpr Vector3 UpVec() { return {0.0f, 1.0f, 0.0f}; }
    static constexpr Vector3 DownVec() { return {0.0f, -1.0f, 0.0f}; }
    static constexpr Vector3 ForwardVec() { return {0.0f, 0.0f, 1.0f}; }
    static constexpr Vector3 BackVec() { return {0.0f, 0.0f, -1.0f}; }
    static constexpr Vector3 LeftVec() { return {-1.0f, 0.0f, 0.0f}; }
    static constexpr Vector3 RightVec() { return {1.0f, 0.0f, 0.0f}; }

    // Arithmetic operators
    constexpr Vector3 operator+(const Vector3& rhs) const { return {x + rhs.x, y + rhs.y, z + rhs.z}; }
    constexpr Vector3 operator-(const Vector3& rhs) const { return {x - rhs.x, y - rhs.y, z - rhs.z}; }
    constexpr Vector3 operator*(float scalar) const { return {x * scalar, y * scalar, z * scalar}; }
    friend constexpr Vector3 operator*(float scalar, const Vector3& v) { return {v.x * scalar, v.y * scalar, v.z * scalar}; }
    constexpr Vector3 operator*(const Vector3& rhs) const { return {x * rhs.x, y * rhs.y, z * rhs.z}; }
    constexpr Vector3 operator/(float scalar) const { return {x / scalar, y / scalar, z / scalar}; }
    constexpr Vector3 operator/(const Vector3& rhs) const { return {x / rhs.x, y / rhs.y, z / rhs.z}; }
    constexpr Vector3 operator-() const { return {-x, -y, -z}; }

    Vector3& operator+=(const Vector3& rhs) { x += rhs.x; y += rhs.y; z += rhs.z; return *this; }
    Vector3& operator-=(const Vector3& rhs) { x -= rhs.x; y -= rhs.y; z -= rhs.z; return *this; }
    Vector3& operator*=(float scalar) { x *= scalar; y *= scalar; z *= scalar; return *this; }
    Vector3& operator/=(float scalar) { x /= scalar; y /= scalar; z /= scalar; return *this; }

    constexpr bool operator==(const Vector3& rhs) const {
        return std::abs(x - rhs.x) < 1e-5f && std::abs(y - rhs.y) < 1e-5f && std::abs(z - rhs.z) < 1e-5f;
    }
    constexpr bool operator!=(const Vector3& rhs) const { return !(*this == rhs); }

    [[nodiscard]] constexpr float Dot(const Vector3& rhs) const {
        return x * rhs.x + y * rhs.y + z * rhs.z;
    }

    static constexpr float Dot(const Vector3& a, const Vector3& b) {
        return a.Dot(b);
    }

    [[nodiscard]] constexpr Vector3 Cross(const Vector3& rhs) const {
        return {
            y * rhs.z - z * rhs.y,
            z * rhs.x - x * rhs.z,
            x * rhs.y - y * rhs.x
        };
    }

    static constexpr Vector3 Cross(const Vector3& a, const Vector3& b) {
        return a.Cross(b);
    }

    [[nodiscard]] constexpr float LengthSquared() const {
        return x * x + y * y + z * z;
    }

    [[nodiscard]] float Length() const {
        return std::sqrt(LengthSquared());
    }

    [[nodiscard]] Vector3 Normalized() const {
        float len = Length();
        if (len > 1e-6f) {
            return *this / len;
        }
        return {0.0f, 0.0f, 0.0f};
    }

    void Normalize() {
        *this = Normalized();
    }

    [[nodiscard]] float Distance(const Vector3& rhs) const {
        return (*this - rhs).Length();
    }

    static float Distance(const Vector3& a, const Vector3& b) {
        return a.Distance(b);
    }

    [[nodiscard]] constexpr float DistanceSquared(const Vector3& rhs) const {
        return (*this - rhs).LengthSquared();
    }

    static constexpr float DistanceSquared(const Vector3& a, const Vector3& b) {
        return a.DistanceSquared(b);
    }

    static constexpr Vector3 Lerp(const Vector3& a, const Vector3& b, float t) {
        return a + (b - a) * t;
    }
};

inline std::ostream& operator<<(std::ostream& os, const Vector3& v) {
    return os << "(" << v.x << ", " << v.y << ", " << v.z << ")";
}

} // namespace Sharp::Math
