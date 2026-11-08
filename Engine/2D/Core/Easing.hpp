#pragma once

#include <algorithm>
#include <cmath>

namespace Sharp::Core {

// Easing and animation interpolation helpers
class Easing {
public:
    // Clamps t to the normalized interval [0.0f, 1.0f]
    [[nodiscard]] static constexpr float Clamp01(float t) noexcept {
        return (t < 0.0f) ? 0.0f : ((t > 1.0f) ? 1.0f : t);
    }

    // Linear interpolation between a and b using factor t (clamped to [0.0f, 1.0f])
    [[nodiscard]] static constexpr float Lerp(float a, float b, float t) noexcept {
        float ct = Clamp01(t);
        return a + (b - a) * ct;
    }

    // Quadratic ease-out: starts fast, decelerates to stop
    // Formula: 1 - (1 - t)^2
    [[nodiscard]] static constexpr float EaseOutQuad(float t) noexcept {
        float ct = Clamp01(t);
        float inv = 1.0f - ct;
        return 1.0f - (inv * inv);
    }

    // Cubic ease-in-out: smooth acceleration then smooth deceleration
    // Formula: t < 0.5 ? 4 * t^3 : 1 - (-2 * t + 2)^3 / 2
    [[nodiscard]] static float EaseInOutCubic(float t) noexcept {
        float ct = Clamp01(t);
        if (ct < 0.5f) {
            return 4.0f * ct * ct * ct;
        } else {
            float f = -2.0f * ct + 2.0f;
            return 1.0f - (f * f * f) * 0.5f;
        }
    }

    // Gentle elastic pop: overshoots slightly and returns to 1.0
    // Standard EaseOutBack with c1 ≈ 1.70158 (or configurable overshoot)
    // Formula: 1 + c3 * (t - 1)^3 + c1 * (t - 1)^2 where c3 = c1 + 1
    [[nodiscard]] static float EaseOutBack(float t, float overshoot = 1.70158f) noexcept {
        float ct = Clamp01(t);
        float c1 = overshoot;
        float c3 = c1 + 1.0f;
        float f = ct - 1.0f;
        return 1.0f + c3 * (f * f * f) + c1 * (f * f);
    }
};

} // namespace Sharp::Core

namespace Sharp {
    using Easing = Core::Easing;
}
