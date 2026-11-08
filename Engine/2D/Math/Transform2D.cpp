#include "Engine/2D/Math/Transform2D.hpp"
#include <cmath>

namespace Sharp::Math {

Matrix3x3 Matrix3x3::Identity() {
    return Matrix3x3();
}

Matrix3x3 Matrix3x3::Translation(const Vector2& translation) {
    Matrix3x3 mat;
    mat.m[6] = translation.x;
    mat.m[7] = translation.y;
    return mat;
}

Matrix3x3 Matrix3x3::Rotation(float radians) {
    Matrix3x3 mat;
    float c = std::cos(radians);
    float s = std::sin(radians);
    mat.m[0] = c;
    mat.m[1] = s;
    mat.m[3] = -s;
    mat.m[4] = c;
    return mat;
}

Matrix3x3 Matrix3x3::Scale(const Vector2& scale) {
    Matrix3x3 mat;
    mat.m[0] = scale.x;
    mat.m[4] = scale.y;
    return mat;
}

Matrix3x3 Matrix3x3::operator*(const Matrix3x3& rhs) const {
    Matrix3x3 result;
    for (int col = 0; col < 3; ++col) {
        for (int row = 0; row < 3; ++row) {
            result.m[col * 3 + row] =
                m[0 * 3 + row] * rhs.m[col * 3 + 0] +
                m[1 * 3 + row] * rhs.m[col * 3 + 1] +
                m[2 * 3 + row] * rhs.m[col * 3 + 2];
        }
    }
    return result;
}

Vector2 Matrix3x3::TransformPoint(const Vector2& point) const {
    float x = m[0] * point.x + m[3] * point.y + m[6];
    float y = m[1] * point.x + m[4] * point.y + m[7];
    return {x, y};
}

Vector2 Matrix3x3::TransformDirection(const Vector2& dir) const {
    float x = m[0] * dir.x + m[3] * dir.y;
    float y = m[1] * dir.x + m[4] * dir.y;
    return {x, y};
}

Matrix3x3 Matrix3x3::Inversed() const {
    float det = m[0] * (m[4] * m[8] - m[7] * m[5]) -
                m[3] * (m[1] * m[8] - m[7] * m[2]) +
                m[6] * (m[1] * m[5] - m[4] * m[2]);

    if (std::abs(det) < 1e-6f) {
        return Matrix3x3::Identity();
    }

    float invDet = 1.0f / det;
    Matrix3x3 inv;
    inv.m[0] = (m[4] * m[8] - m[5] * m[7]) * invDet;
    inv.m[1] = (m[2] * m[7] - m[1] * m[8]) * invDet;
    inv.m[2] = (m[1] * m[5] - m[2] * m[4]) * invDet;

    inv.m[3] = (m[5] * m[6] - m[3] * m[8]) * invDet;
    inv.m[4] = (m[0] * m[8] - m[2] * m[6]) * invDet;
    inv.m[5] = (m[2] * m[3] - m[0] * m[5]) * invDet;

    inv.m[6] = (m[3] * m[7] - m[4] * m[6]) * invDet;
    inv.m[7] = (m[1] * m[6] - m[0] * m[7]) * invDet;
    inv.m[8] = (m[0] * m[4] - m[1] * m[3]) * invDet;

    return inv;
}

Matrix3x3 Transform2D::GetLocalMatrix() const {
    Matrix3x3 t = Matrix3x3::Translation(position);
    Matrix3x3 r = Matrix3x3::Rotation(rotation);
    Matrix3x3 s = Matrix3x3::Scale(scale);
    return t * (r * s);
}

Vector2 Transform2D::TransformPoint(const Vector2& localPoint) const {
    return GetLocalMatrix().TransformPoint(localPoint);
}

Vector2 Transform2D::InverseTransformPoint(const Vector2& worldPoint) const {
    return GetLocalMatrix().Inversed().TransformPoint(worldPoint);
}

Vector2 Transform2D::TransformDirection(const Vector2& localDir) const {
    return GetLocalMatrix().TransformDirection(localDir);
}

Vector2 Transform2D::InverseTransformDirection(const Vector2& worldDir) const {
    return GetLocalMatrix().Inversed().TransformDirection(worldDir);
}

Vector2 Transform2D::Right() const {
    return Vector2(std::cos(rotation), std::sin(rotation));
}

Vector2 Transform2D::Up() const {
    return Vector2(-std::sin(rotation), std::cos(rotation));
}

} // namespace Sharp::Math
