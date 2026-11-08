#pragma once

#include "Engine/3D/Math/Vector3.hpp"
#include "Engine/3D/Math/Quaternion.hpp"
#include "Engine/3D/Math/Matrix4x4.hpp"

namespace Sharp::Math {

class Transform3D {
public:
    Vector3 position{0.0f, 0.0f, 0.0f};
    Quaternion rotation = Quaternion::Identity();
    Vector3 scale{1.0f, 1.0f, 1.0f};

    Transform3D() = default;
    Transform3D(const Vector3& pos, const Quaternion& rot = Quaternion::Identity(), const Vector3& scl = Vector3::One)
        : position(pos), rotation(rot), scale(scl) {}
    Transform3D(const Vector3& pos, const Vector3& eulerRadians, const Vector3& scl = Vector3::One)
        : position(pos), rotation(Quaternion::FromEuler(eulerRadians)), scale(scl) {}

    [[nodiscard]] Matrix4x4 GetWorldMatrix() const;

    [[nodiscard]] Vector3 TransformPoint(const Vector3& point) const;
    [[nodiscard]] Vector3 InverseTransformPoint(const Vector3& point) const;

    [[nodiscard]] Vector3 TransformDirection(const Vector3& dir) const;
    [[nodiscard]] Vector3 InverseTransformDirection(const Vector3& dir) const;

    [[nodiscard]] Vector3 Forward() const;
    [[nodiscard]] Vector3 Up() const;
    [[nodiscard]] Vector3 Right() const;
};

} // namespace Sharp::Math
