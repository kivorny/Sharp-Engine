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
    float m_Timer = 0.0f;

    float m_FadeInDuration = 1.0f;
    float m_PulseDuration = 1.2f;
    float m_FadeOutDuration = 0.8f;
};

} // namespace Sharp::Functions
