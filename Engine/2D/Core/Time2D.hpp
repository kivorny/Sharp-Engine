#pragma once

#include <cstdint>
#include <chrono>

namespace Sharp::Core {

class Time2D {
public:
    // Update delta time and frame counters. Handles target FPS sleep/capping if configured.
    static void Update();

    // Get time elapsed since previous frame in seconds.
    [[nodiscard]] static float GetDeltaTime() noexcept;

    // Get total time elapsed since engine initialization in seconds.
    [[nodiscard]] static float GetTotalTime() noexcept;

    // Get estimated frames per second.
    [[nodiscard]] static float GetFPS() noexcept;

    // Configure optional target FPS limit (<= 0 disables limit).
    static void SetTargetFPS(int32_t fps) noexcept;
    [[nodiscard]] static int32_t GetTargetFPS() noexcept;

    // Reset clock state and timing statistics (useful for tests or level loads).
    static void Reset();

    // Explicitly set delta time (e.g. For deterministic simulation / tests).
    static void SetCustomDeltaTime(float dt) noexcept;

private:
    static inline std::chrono::high_resolution_clock::time_point s_StartTime{};
    static inline std::chrono::high_resolution_clock::time_point s_LastFrameTime{};
    static inline float s_DeltaTime = 0.0f;
    static inline float s_TotalTime = 0.0f;
    static inline float s_FPS = 0.0f;
    static inline int32_t s_TargetFPS = 0;
    static inline bool s_Initialized = false;
    static inline bool s_CustomDeltaTimeActive = false;
};

} // namespace Sharp::Core

namespace Sharp {
    using Time2D = Core::Time2D;
}
