#include "Engine/3D/Math/Transform3D.hpp"

namespace Sharp::Math {

Matrix4x4 Transform3D::GetWorldMatrix() const {
    // Translation * Rotation * Scale (TRS)
    Matrix4x4 t = Matrix4x4::Translation(position);
    Matrix4x4 r = rotation.ToMatrix4x4();
    Matrix4x4 s = Matrix4x4::Scale(scale);
    return t * (r * s);
}

Vector3 Transform3D::TransformPoint(const Vector3& point) const {
    return GetWorldMatrix().MultiplyPoint(point);
}

Vector3 Transform3D::InverseTransformPoint(const Vector3& point) const {
    return GetWorldMatrix().Inversed().MultiplyPoint(point);
}

Vector3 Transform3D::TransformDirection(const Vector3& dir) const {
    return GetWorldMatrix().MultiplyDirection(dir);
}

Vector3 Transform3D::InverseTransformDirection(const Vector3& dir) const {
    return GetWorldMatrix().Inversed().MultiplyDirection(dir);
}

Vector3 Transform3D::Forward() const {
    return rotation * Vector3::Forward;
}

Vector3 Transform3D::Up() const {
    return rotation * Vector3::Up;
}

Vector3 Transform3D::Right() const {
    return rotation * Vector3::Right;
}

} // namespace Sharp::Math
