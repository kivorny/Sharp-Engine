#include "Engine/3D/Math/Quaternion.hpp"
#include <algorithm>

namespace Sharp::Math {

Quaternion Quaternion::Identity() {
    return Quaternion(0.0f, 0.0f, 0.0f, 1.0f);
}

Quaternion Quaternion::FromEuler(const Vector3& eulerRadians) {
    return FromEuler(eulerRadians.x, eulerRadians.y, eulerRadians.z);
}

Quaternion Quaternion::FromEuler(float pitch, float yaw, float roll) {
    // Pitch (X), Yaw (Y), Roll (Z) - Intrinsic Tait-Bryan ZYX convention
    float cy = std::cos(yaw * 0.5f);
    float sy = std::sin(yaw * 0.5f);
    float cp = std::cos(pitch * 0.5f);
    float sp = std::sin(pitch * 0.5f);
    float cr = std::cos(roll * 0.5f);
    float sr = std::sin(roll * 0.5f);

    Quaternion q;
    q.w = cr * cp * cy + sr * sp * sy;
    q.x = cr * sp * cy + sr * cp * sy;
    q.y = cr * cp * sy - sr * sp * cy;
    q.z = sr * cp * cy - cr * sp * sy;
    return q.Normalized();
}

Quaternion Quaternion::FromAxisAngle(const Vector3& axis, float angleRadians) {
    Vector3 normAxis = axis.Normalized();
    float halfAngle = angleRadians * 0.5f;
    float s = std::sin(halfAngle);
    return Quaternion(normAxis.x * s, normAxis.y * s, normAxis.z * s, std::cos(halfAngle));
}

Matrix4x4 Quaternion::ToMatrix4x4() const {
    Matrix4x4 mat;
    float xx = x * x;
    float yy = y * y;
    float zz = z * z;
    float xy = x * y;
    float xz = x * z;
    float yz = y * z;
    float wx = w * x;
    float wy = w * y;
    float wz = w * z;

    mat.m[0]  = 1.0f - 2.0f * (yy + zz);
    mat.m[1]  = 2.0f * (xy + wz);
    mat.m[2]  = 2.0f * (xz - wy);
    mat.m[3]  = 0.0f;

    mat.m[4]  = 2.0f * (xy - wz);
    mat.m[5]  = 1.0f - 2.0f * (xx + zz);
    mat.m[6]  = 2.0f * (yz + wx);
    mat.m[7]  = 0.0f;

    mat.m[8]  = 2.0f * (xz + wy);
    mat.m[9]  = 2.0f * (yz - wx);
    mat.m[10] = 1.0f - 2.0f * (xx + yy);
    mat.m[11] = 0.0f;

    mat.m[12] = 0.0f;
    mat.m[13] = 0.0f;
    mat.m[14] = 0.0f;
    mat.m[15] = 1.0f;

    return mat;
}

Quaternion Quaternion::operator*(const Quaternion& rhs) const {
    return Quaternion(
        w * rhs.x + x * rhs.w + y * rhs.z - z * rhs.y,
        w * rhs.y - x * rhs.z + y * rhs.w + z * rhs.x,
        w * rhs.z + x * rhs.y - y * rhs.x + z * rhs.w,
        w * rhs.w - x * rhs.x - y * rhs.y - z * rhs.z
    );
}

Vector3 Quaternion::operator*(const Vector3& point) const {
    // v' = q * (point, 0) * q^-1
    Vector3 qv(x, y, z);
    Vector3 uv = Vector3::Cross(qv, point);
    Vector3 uuv = Vector3::Cross(qv, uv);
    return point + ((uv * w) + uuv) * 2.0f;
}

float Quaternion::LengthSquared() const {
    return x * x + y * y + z * z + w * w;
}

float Quaternion::Length() const {
    return std::sqrt(LengthSquared());
}

Quaternion Quaternion::Normalized() const {
    float len = Length();
    if (len > 1e-6f) {
        float inv = 1.0f / len;
        return Quaternion(x * inv, y * inv, z * inv, w * inv);
    }
    return Identity();
}

void Quaternion::Normalize() {
    *this = Normalized();
}

Quaternion Quaternion::Conjugate() const {
    return Quaternion(-x, -y, -z, w);
}

Quaternion Quaternion::Inversed() const {
    float lenSq = LengthSquared();
    if (lenSq > 1e-6f) {
        float inv = 1.0f / lenSq;
        return Quaternion(-x * inv, -y * inv, -z * inv, w * inv);
    }
    return Identity();
}

Quaternion Quaternion::Slerp(const Quaternion& a, const Quaternion& b, float t) {
    Quaternion q1 = a.Normalized();
    Quaternion q2 = b.Normalized();

    float dot = q1.x * q2.x + q1.y * q2.y + q1.z * q2.z + q1.w * q2.w;

    // Take the shortest path
    if (dot < 0.0f) {
        q2 = Quaternion(-q2.x, -q2.y, -q2.z, -q2.w);
        dot = -dot;
    }

    if (dot > 0.9995f) {
        // Linear interpolation for very close angles to avoid division by zero
        Quaternion res(
            q1.x + (q2.x - q1.x) * t,
            q1.y + (q2.y - q1.y) * t,
            q1.z + (q2.z - q1.z) * t,
            q1.w + (q2.w - q1.w) * t
        );
        return res.Normalized();
    }

    float theta0 = std::acos(dot);
    float theta = theta0 * t;
    float sinTheta = std::sin(theta);
    float sinTheta0 = std::sin(theta0);

    float s0 = std::cos(theta) - dot * sinTheta / sinTheta0;
    float s1 = sinTheta / sinTheta0;

    return Quaternion(
        s0 * q1.x + s1 * q2.x,
        s0 * q1.y + s1 * q2.y,
        s0 * q1.z + s1 * q2.z,
        s0 * q1.w + s1 * q2.w
    ).Normalized();
}

} // namespace Sharp::Math
