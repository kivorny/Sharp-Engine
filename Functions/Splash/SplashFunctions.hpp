#pragma once

#include <cstdint>

namespace Sharp::Functions {

enum class SplashState {
    FadeInScaleUp,
    Pulsing,
    FadeOutScaleDown,
    Finished
};

class SplashFunctions {
public:
    SplashFunctions();
    ~SplashFunctions() = default;

    // Resets state machine to starting values
    void Reset();

    // Advances the splash animation by deltaTime seconds
    void Update(float deltaTime);

    // Returns true when the splash outro animation completes
    [[nodiscard]] bool IsFinished() const noexcept { return m_State == SplashState::Finished; }

    [[nodiscard]] SplashState GetState() const noexcept { return m_State; }
    [[nodiscard]] float GetScale() const noexcept { return m_CurrentScale; }
    [[nodiscard]] float GetAlpha() const noexcept { return m_CurrentAlpha; }
    [[nodiscard]] float GetTimer() const noexcept { return m_Timer; }
    [[nodiscard]] float GetGlow() const noexcept { return m_GlowIntensity; }
    [[nodiscard]] float GetTotalElapsedTime() const noexcept { return m_TotalElapsedTime; }
    [[nodiscard]] float GetTotalDuration() const noexcept { return m_FadeInDuration + m_PulseDuration + m_FadeOutDuration; }

    // Configuration
    void SetFadeInDuration(float duration) noexcept { m_FadeInDuration = duration; }
    [[nodiscard]] float GetFadeInDuration() const noexcept { return m_FadeInDuration; }

    void SetPulseDuration(float duration) noexcept { m_PulseDuration = duration; }
    [[nodiscard]] float GetPulseDuration() const noexcept { return m_PulseDuration; }

    void SetFadeOutDuration(float duration) noexcept { m_FadeOutDuration = duration; }
    [[nodiscard]] float GetFadeOutDuration() const noexcept { return m_FadeOutDuration; }

private:
    SplashState m_State = SplashState::FadeInScaleUp;
    float m_CurrentScale = 0.0f;
    float m_CurrentAlpha = 0.0f;
    float m_GlowIntensity = 0.0f;
    float m_Timer = 0.0f;
    float m_TotalElapsedTime = 0.0f;

    // Configured so that total splash time is well under max 5.0 seconds (1.0s + 1.2s + 0.8s = 3.0s)
    float m_FadeInDuration = 1.0f;
    float m_PulseDuration = 1.2f;
    float m_FadeOutDuration = 0.8f;
};

} // namespace Sharp::Functions
