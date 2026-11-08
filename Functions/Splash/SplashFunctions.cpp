#include "Functions/Splash/SplashFunctions.hpp"
#include "Engine/2D/Core/Easing.hpp"
#include <cmath>
#include <algorithm>

namespace Sharp::Functions {

constexpr float PI = 3.14159265358979323846f;

SplashFunctions::SplashFunctions() {
    Reset();
}

void SplashFunctions::Reset() {
    m_State = SplashState::FadeInScaleUp;
    m_Timer = 0.0f;
    m_TotalElapsedTime = 0.0f;
    m_CurrentScale = 0.7f;
    m_CurrentAlpha = 0.0f;
    m_GlowIntensity = 0.0f;
}

void SplashFunctions::Update(float deltaTime) {
    if (deltaTime < 0.0f) deltaTime = 0.0f;
    if (m_State == SplashState::Finished) {
        m_CurrentAlpha = 0.0f;
        m_CurrentScale = 0.8f;
        m_GlowIntensity = 0.0f;
        return;
    }

    m_Timer += deltaTime;
    m_TotalElapsedTime += deltaTime;

    switch (m_State) {
        case SplashState::FadeInScaleUp: {
            float dur = (m_FadeInDuration > 0.0001f) ? m_FadeInDuration : 0.0001f;
            float t = std::clamp(m_Timer / dur, 0.0f, 1.0f);

            // Scale goes from 0.7 to 1.0 with EaseOutBack for gentle pop
            float easeScale = Core::Easing::EaseOutBack(t);
            m_CurrentScale = 0.7f + (1.0f - 0.7f) * easeScale;

            // Alpha fades in smoothly with EaseOutQuad
            m_CurrentAlpha = Core::Easing::EaseOutQuad(t);
            m_GlowIntensity = m_CurrentAlpha * 0.75f;

            if (m_Timer >= dur) {
                m_State = SplashState::Pulsing;
                m_Timer = 0.0f;
                m_CurrentAlpha = 1.0f;
                m_CurrentScale = 1.0f;
                m_GlowIntensity = 0.75f;
            }
            break;
        }

        case SplashState::Pulsing: {
            float dur = (m_PulseDuration > 0.0001f) ? m_PulseDuration : 0.0001f;
            m_CurrentAlpha = 1.0f;

            // Subtle pulse using sine wave: 1.0f + 0.08f * sin(...)
            // A full cycle (or double cycle) during pulse duration
            float waveProgress = (m_Timer / dur) * (2.0f * PI);
            m_CurrentScale = 1.0f + 0.08f * std::sin(waveProgress);

            // Glow intensity breathes smoothly during pulse
            m_GlowIntensity = 0.6f + 0.4f * std::sin(waveProgress);

            if (m_Timer >= dur) {
                m_State = SplashState::FadeOutScaleDown;
                m_Timer = 0.0f;
            }
            break;
        }

        case SplashState::FadeOutScaleDown: {
            float dur = (m_FadeOutDuration > 0.0001f) ? m_FadeOutDuration : 0.0001f;
            float t = std::clamp(m_Timer / dur, 0.0f, 1.0f);

            // Alpha fades out with EaseOutQuad
            m_CurrentAlpha = 1.0f - Core::Easing::EaseOutQuad(t);

            // Scale slightly shrinks down: 1.0 -> 0.8
            float easeScale = Core::Easing::EaseOutQuad(t);
            m_CurrentScale = 1.0f - (0.2f * easeScale);
            m_GlowIntensity = m_CurrentAlpha * 0.5f;

            if (m_Timer >= dur) {
                m_State = SplashState::Finished;
                m_Timer = dur;
                m_CurrentAlpha = 0.0f;
                m_CurrentScale = 0.8f;
                m_GlowIntensity = 0.0f;
            }
            break;
        }

        case SplashState::Finished:
            m_CurrentAlpha = 0.0f;
            m_CurrentScale = 0.8f;
            m_GlowIntensity = 0.0f;
            break;
    }

    // Safety bounds clamp
    m_CurrentAlpha = std::clamp(m_CurrentAlpha, 0.0f, 1.0f);
    m_CurrentScale = std::clamp(m_CurrentScale, 0.0f, 1.08f);
    m_GlowIntensity = std::clamp(m_GlowIntensity, 0.0f, 1.0f);
}

} // namespace Sharp::Functions
