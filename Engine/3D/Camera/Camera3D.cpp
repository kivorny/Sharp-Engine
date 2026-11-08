#include "Engine/3D/Camera/Camera3D.hpp"

namespace Sharp::Renderer {

Math::Matrix4x4 Camera3D::GetViewMatrix() const {
    return Math::Matrix4x4::LookAt(position, target, up);
}

Math::Matrix4x4 Camera3D::GetProjectionMatrix() const {
    return Math::Matrix4x4::Perspective(fov, aspectRatio, nearPlane, farPlane);
}

Math::Matrix4x4 Camera3D::GetViewProjectionMatrix() const {
    return GetProjectionMatrix() * GetViewMatrix();
}

Math::Vector3 Camera3D::GetForward() const {
    return (target - position).Normalized();
}

Math::Vector3 Camera3D::GetRight() const {
    return Math::Vector3::Cross(GetForward(), up).Normalized();
}

Math::Vector3 Camera3D::GetUp() const {
    return Math::Vector3::Cross(GetRight(), GetForward()).Normalized();
}

} // namespace Sharp::Renderer
