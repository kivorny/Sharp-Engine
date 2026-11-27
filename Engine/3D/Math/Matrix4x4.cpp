#include "Engine/3D/Math/Matrix4x4.hpp"
#include <cmath>

namespace Sharp::Math {

Matrix4x4 Matrix4x4::Identity() {
    return Matrix4x4();
}

Matrix4x4 Matrix4x4::Translation(const Vector3& translation) {
    return Translation(translation.x, translation.y, translation.z);
}

Matrix4x4 Matrix4x4::Translation(float x, float y, float z) {
    Matrix4x4 mat;
    mat.m[12] = x;
    mat.m[13] = y;
    mat.m[14] = z;
    return mat;
}

Matrix4x4 Matrix4x4::Scale(const Vector3& scale) {
    return Scale(scale.x, scale.y, scale.z);
}

Matrix4x4 Matrix4x4::Scale(float x, float y, float z) {
    Matrix4x4 mat;
    mat.m[0]  = x;
    mat.m[5]  = y;
    mat.m[10] = z;
    return mat;
}

Matrix4x4 Matrix4x4::Scale(float uniformScale) {
    return Scale(uniformScale, uniformScale, uniformScale);
}

Matrix4x4 Matrix4x4::RotationX(float radians) {
    Matrix4x4 mat;
    float c = std::cos(radians);
    float s = std::sin(radians);
    mat.m[5]  = c;
    mat.m[6]  = s;
    mat.m[9]  = -s;
    mat.m[10] = c;
    return mat;
}

Matrix4x4 Matrix4x4::RotationY(float radians) {
    Matrix4x4 mat;
    float c = std::cos(radians);
    float s = std::sin(radians);
    mat.m[0]  = c;
    mat.m[2]  = -s;
    mat.m[8]  = s;
    mat.m[10] = c;
    return mat;
}

Matrix4x4 Matrix4x4::RotationZ(float radians) {
    Matrix4x4 mat;
    float c = std::cos(radians);
    float s = std::sin(radians);
    mat.m[0] = c;
    mat.m[1] = s;
    mat.m[4] = -s;
    mat.m[5] = c;
    return mat;
}

Matrix4x4 Matrix4x4::LookAt(const Vector3& eye, const Vector3& target, const Vector3& up) {
    // Right-handed LookAt (OpenGL standard):
    // forward / zAxis = normalize(eye - target)
    // right / xAxis = normalize(cross(up, forward))
    // trueUp / yAxis = cross(forward, right)
    Vector3 f = (eye - target).Normalized(); // zAxis
    Vector3 rRaw = Vector3::Cross(up, f);
    Vector3 r = rRaw.LengthSquared() > 1e-6f
                    ? rRaw.Normalized()
                    : Vector3::Cross(Vector3(0.0f, 0.0f, 1.0f), f).Normalized(); // fallback when looking straight up/down
    Vector3 u = Vector3::Cross(f, r); // yAxis

    Matrix4x4 mat;
    // Column 0
    mat.m[0] = r.x;
    mat.m[1] = u.x;
    mat.m[2] = f.x;
    mat.m[3] = 0.0f;

    // Column 1
    mat.m[4] = r.y;
    mat.m[5] = u.y;
    mat.m[6] = f.y;
    mat.m[7] = 0.0f;

    // Column 2
    mat.m[8] = r.z;
    mat.m[9] = u.z;
    mat.m[10] = f.z;
    mat.m[11] = 0.0f;

    // Column 3
    mat.m[12] = -Vector3::Dot(r, eye);
    mat.m[13] = -Vector3::Dot(u, eye);
    mat.m[14] = -Vector3::Dot(f, eye);
    mat.m[15] = 1.0f;

    return mat;
}

Matrix4x4 Matrix4x4::Perspective(float fovRadians, float aspectRatio, float nearPlane, float farPlane) {
    Matrix4x4 mat;
    float tanHalfFov = std::tan(fovRadians * 0.5f);
    mat.m[0]  = 1.0f / (aspectRatio * tanHalfFov);
    mat.m[5]  = 1.0f / tanHalfFov;
    mat.m[10] = -(farPlane + nearPlane) / (farPlane - nearPlane);
    mat.m[11] = -1.0f;
    mat.m[14] = -(2.0f * farPlane * nearPlane) / (farPlane - nearPlane);
    mat.m[15] = 0.0f;
    return mat;
}

Matrix4x4 Matrix4x4::Orthographic(float left, float right, float bottom, float top, float nearPlane, float farPlane) {
    Matrix4x4 mat;
    mat.m[0]  = 2.0f / (right - left);
    mat.m[5]  = 2.0f / (top - bottom);
    mat.m[10] = -2.0f / (farPlane - nearPlane);

    mat.m[12] = -(right + left) / (right - left);
    mat.m[13] = -(top + bottom) / (top - bottom);
    mat.m[14] = -(farPlane + nearPlane) / (farPlane - nearPlane);
    mat.m[15] = 1.0f;
    return mat;
}

Matrix4x4 Matrix4x4::operator*(const Matrix4x4& rhs) const {
    Matrix4x4 result;
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            result.m[col * 4 + row] =
                m[0 * 4 + row] * rhs.m[col * 4 + 0] +
                m[1 * 4 + row] * rhs.m[col * 4 + 1] +
                m[2 * 4 + row] * rhs.m[col * 4 + 2] +
                m[3 * 4 + row] * rhs.m[col * 4 + 3];
        }
    }
    return result;
}

Vector4 Matrix4x4::operator*(const Vector4& rhs) const {
    return Vector4(
        m[0] * rhs.x + m[4] * rhs.y + m[8]  * rhs.z + m[12] * rhs.w,
        m[1] * rhs.x + m[5] * rhs.y + m[9]  * rhs.z + m[13] * rhs.w,
        m[2] * rhs.x + m[6] * rhs.y + m[10] * rhs.z + m[14] * rhs.w,
        m[3] * rhs.x + m[7] * rhs.y + m[11] * rhs.z + m[15] * rhs.w
    );
}

Vector3 Matrix4x4::MultiplyPoint(const Vector3& point) const {
    Vector4 v(point, 1.0f);
    Vector4 res = (*this) * v;
    if (std::abs(res.w) > 1e-6f) {
        float invW = 1.0f / res.w;
        return {res.x * invW, res.y * invW, res.z * invW};
    }
    return {res.x, res.y, res.z};
}

Vector3 Matrix4x4::MultiplyDirection(const Vector3& dir) const {
    return Vector3(
        m[0] * dir.x + m[4] * dir.y + m[8]  * dir.z,
        m[1] * dir.x + m[5] * dir.y + m[9]  * dir.z,
        m[2] * dir.x + m[6] * dir.y + m[10] * dir.z
    );
}

Matrix4x4 Matrix4x4::Transposed() const {
    Matrix4x4 res;
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            res.m[row * 4 + col] = m[col * 4 + row];
        }
    }
    return res;
}

Matrix4x4 Matrix4x4::Inversed() const {
    const float* a = m.data();
    float inv[16];

    inv[0] = a[5]  * a[10] * a[15] -
             a[5]  * a[11] * a[14] -
             a[9]  * a[6]  * a[15] +
             a[9]  * a[7]  * a[14] +
             a[13] * a[6]  * a[11] -
             a[13] * a[7]  * a[10];

    inv[4] = -a[4]  * a[10] * a[15] +
              a[4]  * a[11] * a[14] +
              a[8]  * a[6]  * a[15] -
              a[8]  * a[7]  * a[14] -
              a[12] * a[6]  * a[11] +
              a[12] * a[7]  * a[10];

    inv[8] = a[4]  * a[9] * a[15] -
             a[4]  * a[11] * a[13] -
             a[8]  * a[5] * a[15] +
             a[8]  * a[7] * a[13] +
             a[12] * a[5] * a[11] -
             a[12] * a[7] * a[9];

    inv[12] = -a[4]  * a[9] * a[14] +
               a[4]  * a[10] * a[13] +
               a[8]  * a[5] * a[14] -
               a[8]  * a[6] * a[13] -
               a[12] * a[5] * a[10] +
               a[12] * a[6] * a[9];

    inv[1] = -a[1]  * a[10] * a[15] +
              a[1]  * a[11] * a[14] +
              a[9]  * a[2] * a[15] -
              a[9]  * a[3] * a[14] -
              a[13] * a[2] * a[11] +
              a[13] * a[3] * a[10];

    inv[5] = a[0]  * a[10] * a[15] -
             a[0]  * a[11] * a[14] -
             a[8]  * a[2] * a[15] +
             a[8]  * a[3] * a[14] +
             a[12] * a[2] * a[11] -
             a[12] * a[3] * a[10];

    inv[9] = -a[0]  * a[9] * a[15] +
              a[0]  * a[11] * a[13] +
              a[8]  * a[1] * a[15] -
              a[8]  * a[3] * a[13] -
              a[12] * a[1] * a[11] +
              a[12] * a[3] * a[9];

    inv[13] = a[0]  * a[9] * a[14] -
              a[0]  * a[10] * a[13] -
              a[8]  * a[1] * a[14] +
              a[8]  * a[2] * a[13] +
              a[12] * a[1] * a[10] -
              a[12] * a[2] * a[9];

    inv[2] = a[1]  * a[6] * a[15] -
             a[1]  * a[7] * a[14] -
             a[5]  * a[2] * a[15] +
             a[5]  * a[3] * a[14] +
             a[13] * a[2] * a[7] -
             a[13] * a[3] * a[6];

    inv[6] = -a[0]  * a[6] * a[15] +
              a[0]  * a[7] * a[14] +
              a[4]  * a[2] * a[15] -
              a[4]  * a[3] * a[14] -
              a[12] * a[2] * a[7] +
              a[12] * a[3] * a[6];

    inv[10] = a[0]  * a[5] * a[15] -
              a[0]  * a[7] * a[13] -
              a[4]  * a[1] * a[15] +
              a[4]  * a[3] * a[13] +
              a[12] * a[1] * a[7] -
              a[12] * a[3] * a[5];

    inv[14] = -a[0]  * a[5] * a[14] +
               a[0]  * a[6] * a[13] +
               a[4]  * a[1] * a[14] -
               a[4]  * a[2] * a[13] -
               a[12] * a[1] * a[6] +
               a[12] * a[2] * a[5];

    inv[3] = -a[1] * a[6] * a[11] +
              a[1] * a[7] * a[10] +
              a[5] * a[2] * a[11] -
              a[5] * a[3] * a[10] -
              a[9] * a[2] * a[7] +
              a[9] * a[3] * a[6];

    inv[7] = a[0] * a[6] * a[11] -
             a[0] * a[7] * a[10] -
             a[4] * a[2] * a[11] +
             a[4] * a[3] * a[10] +
             a[8] * a[2] * a[7] -
             a[8] * a[3] * a[6];

    inv[11] = -a[0] * a[5] * a[11] +
               a[0] * a[7] * a[9] +
               a[4] * a[1] * a[11] -
               a[4] * a[3] * a[9] -
               a[8] * a[1] * a[7] +
               a[8] * a[3] * a[5];

    inv[15] = a[0] * a[5] * a[10] -
              a[0] * a[6] * a[9] -
              a[4] * a[1] * a[10] +
              a[4] * a[2] * a[9] +
              a[8] * a[1] * a[6] -
              a[8] * a[2] * a[5];

    float det = a[0] * inv[0] + a[1] * inv[4] + a[2] * inv[8] + a[3] * inv[12];
    if (std::abs(det) < 1e-6f) {
        return Matrix4x4::Identity();
    }

    float invDet = 1.0f / det;
    Matrix4x4 res;
    for (int i = 0; i < 16; ++i) {
        res.m[i] = inv[i] * invDet;
    }
    return res;
}

} // namespace Sharp::Math
