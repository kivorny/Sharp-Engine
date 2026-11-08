#include "Engine/2D/Core/Time2D.hpp"
#include <thread>
#include <algorithm>

namespace Sharp::Core {

void Time2D::Reset() {
    s_StartTime = std::chrono::high_resolution_clock::now();
    s_LastFrameTime = s_StartTime;
    s_DeltaTime = 0.0f;
    s_TotalTime = 0.0f;
    s_FPS = 0.0f;
    s_TargetFPS = 0;
    s_Initialized = false;
    s_CustomDeltaTimeActive = false;
}

void Time2D::Update() {
    auto now = std::chrono::high_resolution_clock::now();

    if (!s_Initialized) {
        s_StartTime = now;
        s_LastFrameTime = now;
        s_DeltaTime = 0.0f;
        s_TotalTime = 0.0f;
        s_FPS = 0.0f;
        s_Initialized = true;
        return;
    }

    if (s_CustomDeltaTimeActive) {
        s_TotalTime += s_DeltaTime;
        s_FPS = (s_DeltaTime > 0.0f) ? (1.0f / s_DeltaTime) : 0.0f;
        s_LastFrameTime = now;
        return;
    }

    // Frame rate limiter
    if (s_TargetFPS > 0) {
        const double targetFrameDurationSeconds = 1.0 / static_cast<double>(s_TargetFPS);
        std::chrono::duration<double> elapsed = now - s_LastFrameTime;
        while (elapsed.count() < targetFrameDurationSeconds) {
            double remainingSeconds = targetFrameDurationSeconds - elapsed.count();
            if (remainingSeconds > 0.002) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            } else {
                std::this_thread::yield();
            }
            now = std::chrono::high_resolution_clock::now();
            elapsed = now - s_LastFrameTime;
        }
    }

    std::chrono::duration<float> deltaDuration = now - s_LastFrameTime;
    s_DeltaTime = std::max(0.0f, deltaDuration.count());
    s_LastFrameTime = now;

    std::chrono::duration<float> totalDuration = now - s_StartTime;
    s_TotalTime = totalDuration.count();

    // Instantaneous / smoothed FPS calculation
    if (s_DeltaTime > 0.00001f) {
        float instantFPS = 1.0f / s_DeltaTime;
        if (s_FPS <= 0.0f) {
            s_FPS = instantFPS;
        } else {
            // Exponential moving average for stable display
            s_FPS = (s_FPS * 0.9f) + (instantFPS * 0.1f);
        }
    }
}

float Time2D::GetDeltaTime() noexcept {
    return s_DeltaTime;
}

float Time2D::GetTotalTime() noexcept {
    return s_TotalTime;
}

float Time2D::GetFPS() noexcept {
    return s_FPS;
}

void Time2D::SetTargetFPS(int32_t fps) noexcept {
    s_TargetFPS = fps;
}

int32_t Time2D::GetTargetFPS() noexcept {
    return s_TargetFPS;
}

void Time2D::SetCustomDeltaTime(float dt) noexcept {
    s_DeltaTime = std::max(0.0f, dt);
    s_CustomDeltaTimeActive = true;
}

} // namespace Sharp::Core
