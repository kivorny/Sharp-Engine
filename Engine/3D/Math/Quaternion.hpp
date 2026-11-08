#pragma once

#include "Engine/3D/Math/Vector3.hpp"
#include "Engine/3D/Math/Matrix4x4.hpp"
#include <cmath>
#include <iostream>

namespace Sharp::Math {

struct Quaternion {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;

    constexpr Quaternion() = default;
    constexpr Quaternion(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}

    static Quaternion Identity();
    static Quaternion FromEuler(const Vector3& eulerRadians);
    static Quaternion FromEuler(float pitch, float yaw, float roll);
    static Quaternion FromAxisAngle(const Vector3& axis, float angleRadians);

    [[nodiscard]] Matrix4x4 ToMatrix4x4() const;

    Quaternion operator*(const Quaternion& rhs) const;
    Vector3 operator*(const Vector3& point) const;

    [[nodiscard]] float Length() const;
    [[nodiscard]] float LengthSquared() const;
    [[nodiscard]] Quaternion Normalized() const;
    void Normalize();

    [[nodiscard]] Quaternion Conjugate() const;
    [[nodiscard]] Quaternion Inversed() const;

    static Quaternion Slerp(const Quaternion& a, const Quaternion& b, float t);

    constexpr bool operator==(const Quaternion& rhs) const {
        return std::abs(x - rhs.x) < 1e-5f && std::abs(y - rhs.y) < 1e-5f &&
               std::abs(z - rhs.z) < 1e-5f && std::abs(w - rhs.w) < 1e-5f;
    }
    constexpr bool operator!=(const Quaternion& rhs) const { return !(*this == rhs); }
};

inline std::ostream& operator<<(std::ostream& os, const Quaternion& q) {
    return os << "(" << q.x << ", " << q.y << ", " << q.z << ", " << q.w << ")";
}

} // namespace Sharp::Math
