#pragma once

#include "Engine/2D/Math/Vector2.hpp"
#include <array>

namespace Sharp::Math {

// 3x3 Transformation Matrix for 2D Affine Transforms
// [ m00 m01 m02 ]   [ [0] [3] [6] ]
// [ m10 m11 m12 ] = [ [1] [4] [7] ]
// [ m20 m21 m22 ]   [ [2] [5] [8] ]
struct Matrix3x3 {
    std::array<float, 9> m{
        1.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 1.0f
    };

    static Matrix3x3 Identity();
    static Matrix3x3 Translation(const Vector2& translation);
    static Matrix3x3 Rotation(float radians);
    static Matrix3x3 Scale(const Vector2& scale);

    Matrix3x3 operator*(const Matrix3x3& rhs) const;
    Vector2 TransformPoint(const Vector2& point) const;
    Vector2 TransformDirection(const Vector2& dir) const;

    [[nodiscard]] Matrix3x3 Inversed() const;
};

class Transform2D {
public:
    Vector2 position{0.0f, 0.0f};
    float rotation = 0.0f; // in radians
    Vector2 scale{1.0f, 1.0f};

    Transform2D() = default;
    Transform2D(const Vector2& pos, float rot = 0.0f, const Vector2& scl = {1.0f, 1.0f})
        : position(pos), rotation(rot), scale(scl) {}

    [[nodiscard]] float GetRotationDegrees() const { return rotation * (180.0f / 3.14159265358979323846f); }
    void SetRotationDegrees(float degrees) { rotation = degrees * (3.14159265358979323846f / 180.0f); }

    [[nodiscard]] Matrix3x3 GetLocalMatrix() const;
    [[nodiscard]] Vector2 TransformPoint(const Vector2& localPoint) const;
    [[nodiscard]] Vector2 InverseTransformPoint(const Vector2& worldPoint) const;

    [[nodiscard]] Vector2 TransformDirection(const Vector2& localDir) const;
    [[nodiscard]] Vector2 InverseTransformDirection(const Vector2& worldDir) const;

    [[nodiscard]] Vector2 Right() const;
    [[nodiscard]] Vector2 Up() const;
};

} // namespace Sharp::Math
