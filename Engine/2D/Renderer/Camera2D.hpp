#pragma once

#include "Engine/2D/Math/Vector2.hpp"
#include "Engine/2D/Math/Transform2D.hpp"

namespace Sharp::Renderer {

class Camera2D {
public:
    Math::Vector2 position{0.0f, 0.0f};
    float zoom = 1.0f;
    float rotation = 0.0f; // radians
    Math::Vector2 viewportSize{800.0f, 600.0f};

    Camera2D() = default;
    Camera2D(float viewportWidth, float viewportHeight)
        : viewportSize(viewportWidth, viewportHeight) {}

    [[nodiscard]] Math::Matrix3x3 GetViewMatrix() const {
        Math::Matrix3x3 t = Math::Matrix3x3::Translation(-position);
        Math::Matrix3x3 r = Math::Matrix3x3::Rotation(-rotation);
        Math::Matrix3x3 s = Math::Matrix3x3::Scale({zoom, zoom});
        return s * (r * t);
    }

    [[nodiscard]] Math::Matrix3x3 GetProjectionMatrix() const {
        // Orthographic projection mapping [-w/2, w/2] x [-h/2, h/2] to [-1, 1]
        float invHalfW = 2.0f / viewportSize.x;
        float invHalfH = 2.0f / viewportSize.y;
        return Math::Matrix3x3::Scale({invHalfW, invHalfH});
    }

    [[nodiscard]] Math::Matrix3x3 GetViewProjectionMatrix() const {
        return GetProjectionMatrix() * GetViewMatrix();
    }

    [[nodiscard]] Math::Vector2 ScreenToWorld(const Math::Vector2& screenPos) const {
        // Screen coords with top-left origin (0,0) to viewport center
        Math::Vector2 ndc(
            (screenPos.x / viewportSize.x) * 2.0f - 1.0f,
            1.0f - (screenPos.y / viewportSize.y) * 2.0f
        );

        auto invVP = GetViewProjectionMatrix().Inversed();
        return invVP.TransformPoint(ndc);
    }

    [[nodiscard]] Math::Vector2 WorldToScreen(const Math::Vector2& worldPos) const {
        Math::Vector2 ndc = GetViewProjectionMatrix().TransformPoint(worldPos);
        return Math::Vector2(
            (ndc.x + 1.0f) * 0.5f * viewportSize.x,
            (1.0f - ndc.y) * 0.5f * viewportSize.y
        );
    }
};

} // namespace Sharp::Renderer
