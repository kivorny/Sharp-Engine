#pragma once

#include "Engine/3D/Math/Vector3.hpp"
#include "Engine/3D/Math/Matrix4x4.hpp"

namespace Sharp::Renderer {

class Camera3D {
public:
    Math::Vector3 position{0.0f, 0.0f, 5.0f};
    Math::Vector3 target{0.0f, 0.0f, 0.0f};
    Math::Vector3 up{0.0f, 1.0f, 0.0f};

    float fov = 1.04719755f; // ~60 degrees in radians (pi / 3)
    float aspectRatio = 4.0f / 3.0f;
    float nearPlane = 0.1f;
    float farPlane = 1000.0f;

    Camera3D() = default;
    Camera3D(const Math::Vector3& pos, const Math::Vector3& tgt, float fovRadians = 1.04719755f, float aspect = 4.0f / 3.0f, float nearP = 0.1f, float farP = 1000.0f)
        : position(pos), target(tgt), fov(fovRadians), aspectRatio(aspect), nearPlane(nearP), farPlane(farP) {}

    [[nodiscard]] Math::Matrix4x4 GetViewMatrix() const;
    [[nodiscard]] Math::Matrix4x4 GetProjectionMatrix() const;
    [[nodiscard]] Math::Matrix4x4 GetViewProjectionMatrix() const;

    [[nodiscard]] Math::Vector3 GetForward() const;
    [[nodiscard]] Math::Vector3 GetRight() const;
    [[nodiscard]] Math::Vector3 GetUp() const;
};

} // namespace Sharp::Renderer

namespace Sharp {
    using Renderer::Camera3D;
}
