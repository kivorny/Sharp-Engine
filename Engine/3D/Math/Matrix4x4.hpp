#pragma once

#include "Engine/3D/Math/Vector3.hpp"
#include "Engine/3D/Math/Vector4.hpp"
#include <array>

namespace Sharp::Math {

// 4x4 Matrix stored in column-major order:
// m[0]=m00, m[1]=m10, m[2]=m20, m[3]=m30 (col 0)
// m[4]=m01, m[5]=m11, m[6]=m21, m[7]=m31 (col 1)
// m[8]=m02, m[9]=m12, m[10]=m22, m[11]=m32 (col 2)
// m[12]=m03, m[13]=m13, m[14]=m23, m[15]=m33 (col 3)
struct Matrix4x4 {
    std::array<float, 16> m{
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };

    constexpr Matrix4x4() = default;
    constexpr explicit Matrix4x4(const std::array<float, 16>& elements) : m(elements) {}

    static Matrix4x4 Identity();
    static Matrix4x4 Translation(const Vector3& translation);
    static Matrix4x4 Translation(float x, float y, float z);
    static Matrix4x4 Scale(const Vector3& scale);
    static Matrix4x4 Scale(float x, float y, float z);
    static Matrix4x4 Scale(float uniformScale);

    static Matrix4x4 RotationX(float radians);
    static Matrix4x4 RotationY(float radians);
    static Matrix4x4 RotationZ(float radians);

    static Matrix4x4 LookAt(const Vector3& eye, const Vector3& target, const Vector3& up = Vector3::Up);
    static Matrix4x4 Perspective(float fovRadians, float aspectRatio, float nearPlane, float farPlane);
    static Matrix4x4 Orthographic(float left, float right, float bottom, float top, float nearPlane, float farPlane);

    Matrix4x4 operator*(const Matrix4x4& rhs) const;
    Vector4 operator*(const Vector4& rhs) const;
    Vector3 MultiplyPoint(const Vector3& point) const;
    Vector3 MultiplyDirection(const Vector3& dir) const;

    [[nodiscard]] Matrix4x4 Transposed() const;
    [[nodiscard]] Matrix4x4 Inversed() const;

    float& operator()(size_t row, size_t col) { return m[col * 4 + row]; }
    const float& operator()(size_t row, size_t col) const { return m[col * 4 + row]; }
};

} // namespace Sharp::Math
