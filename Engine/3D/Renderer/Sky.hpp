#pragma once

#include "Engine/2D/Renderer/Color.hpp"
#include "Engine/2D/Renderer/Framebuffer.hpp"
#include "Engine/3D/Camera/Camera3D.hpp"
#include "Engine/3D/Math/Vector3.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Sharp::Renderer {

// Readable solar disc at the editor's mobile viewport resolution (radians).
inline constexpr float SunDiscAngularRadius = 0.045f;

// Physically-inspired atmospheric sky configuration.
// All colours are linear RGB; the renderer applies exposure, ACES tone mapping
// and gamma correction when the sky is drawn into an 8-bit framebuffer.
struct SkySettings {
    // Direction pointing from the viewer toward the sun (does not need to be normalized).
    Math::Vector3 sunDirection{0.35f, 0.62f, 0.42f};

    // Atmosphere
    float turbidity = 2.4f;
    float rayleigh = 1.8f;
    float mie = 0.0045f;
    float mieDirectionalG = 0.82f;

    // Exposure / display
    float exposure = 0.75f;
    float sunIntensity = 5.0f;
    // Tinta da cor do sol: multiplica a cor do sol calculada pelo céu
    // (1,1,1 = sem mudança, o padrão). Força das sombras projetadas
    // no editor (1.0 = padrão).
    Color sunColor{1.0f, 1.0f, 1.0f, 1.0f};
    float shadowStrength = 1.0f;
    float sunDiscIntensity = 5.0f;
    float sunDiscSize = SunDiscAngularRadius;
    float sunGlare = 0.60f;
    bool enableGodRays = true;
    float godRaysIntensity = 0.45f;
    float ambientIntensity = 0.10f;
    bool enableSunDisc = true;

    float time = 0.0f;

    // Nuvens volumetricas 3D (raymarch na camada entre cloudHeight e
    // cloudHeight + cloudThickness). Vento em graus (0 = +X, 90 = +Z)
    // e velocidade relativa (1 = brisa normal).
    bool enableClouds = true;
    float cloudCoverage = 0.25f;   // 0..1 quanto do ceu cobre
    float cloudDensity = 1.0f;     // espessura optica
    float cloudWindDirection = 35.0f;
    float cloudWindSpeed = 1.0f;
    float cloudHeight = 120.0f;
    float cloudThickness = 60.0f;
    int cloudQuality = 0;          // 0 leve, 1 medio, 2 alto

    // Night / extras
    bool enableStars = true;
    float starIntensity = 0.0f;

    // Fallback colours (also used below the horizon)
    Color zenithColor{0.04f, 0.16f, 0.65f, 1.0f};
    Color horizonColor{0.52f, 0.72f, 0.92f, 1.0f};
    Color groundColor{0.36f, 0.43f, 0.52f, 0.55f};
};

// Estado de uma onda de movimentacao das nuvens, preparado pela CPU
// e guardado na RAM para a GPU consumir sem calcular nada por frame.
struct CloudWaveState {
    Math::Vector3 offset{0.0f, 0.0f, 0.0f}; // deslocamento do ruido
    float evolve = 0.0f;                    // evolucao da forma
    float densityScale = 1.0f;
    float blend = 0.0f;                     // 0..1 dentro da onda
};

// Pre-computacao temporal das nuvens.
// A CPU prepara ondas de movimentacao com 7 segundos de antecedencia
// (janela de preparacao) e guarda os resultados num anel fixo na RAM
// (sem alocacao por frame). Cada onda dura entre 2,5 e 5 segundos;
// a GPU consome a onda atual interpolando suavemente entre o estado
// inicial e o final dela. Se vento/cobertura mudarem, as ondas
// futuras sao repreparadas sem interromper a onda atual.
class CloudPrecompute {
public:
    static constexpr float kPrepareWindow = 7.0f;
    static constexpr int kRingSize = 8;

    CloudWaveState Update(float time, const SkySettings& s) {
        const bool configChanged =
            !m_Ready || std::abs(s.cloudWindDirection - m_WindDir) > 0.01f ||
            std::abs(s.cloudWindSpeed - m_WindSpeed) > 0.001f ||
            std::abs(s.cloudCoverage - m_Coverage) > 0.001f ||
            std::abs(s.cloudDensity - m_Density) > 0.001f;
        if (!m_Ready || time < m_Waves[m_Head].start - 0.001f) {
            m_Head = 0; m_Count = 0;
            m_PreparedUntil = time;
            m_NextOffset = WindVector(s) * (time * 2.2f);
            m_NextEvolve = time * 0.015f;
            m_Ready = true;
        } else if (configChanged && m_Count > 1) {
            // Mantem a onda atual tocando; reprepara so o futuro.
            m_Count = 1;
            m_PreparedUntil = m_Waves[m_Head].start + m_Waves[m_Head].duration;
            m_NextOffset = m_Waves[m_Head].offsetB;
            m_NextEvolve = m_Waves[m_Head].evolveB;
        }
        m_WindDir = s.cloudWindDirection; m_WindSpeed = s.cloudWindSpeed;
        m_Coverage = s.cloudCoverage; m_Density = s.cloudDensity;

        // Descarta ondas ja consumidas.
        while (m_Count > 1 && time >= m_Waves[m_Head].start + m_Waves[m_Head].duration) {
            m_Head = (m_Head + 1) % kRingSize;
            --m_Count;
        }
        // Prepara ate cobrir a janela de 7 s a frente.
        while (m_PreparedUntil < time + kPrepareWindow && m_Count < kRingSize) {
            Wave& w = m_Waves[(m_Head + m_Count) % kRingSize];
            const float speed = std::clamp(s.cloudWindSpeed, 0.0f, 4.0f);
            w.start = m_PreparedUntil;
            w.duration = std::clamp(5.0f - speed * 0.9f, 2.5f, 5.0f);
            w.offsetA = m_NextOffset;
            w.offsetB = m_NextOffset + WindVector(s) * (w.duration * 2.2f);
            w.evolveA = m_NextEvolve;
            w.evolveB = m_NextEvolve + w.duration * 0.015f * (0.5f + speed * 0.5f);
            const float wavePhase = std::sin(w.start * 0.11f) * 0.5f + 0.5f;
            w.densityA = m_NextDensity;
            w.densityB = 0.9f + wavePhase * 0.2f;
            m_NextOffset = w.offsetB;
            m_NextEvolve = w.evolveB;
            m_NextDensity = w.densityB;
            m_PreparedUntil += w.duration;
            ++m_Count;
        }
        const Wave& cur = m_Waves[m_Head];
        const float t = std::clamp((time - cur.start) / cur.duration, 0.0f, 1.0f);
        const float smooth = t * t * (3.0f - 2.0f * t);
        CloudWaveState out;
        out.offset = cur.offsetA + (cur.offsetB - cur.offsetA) * smooth;
        out.evolve = cur.evolveA + (cur.evolveB - cur.evolveA) * smooth;
        out.densityScale = cur.densityA + (cur.densityB - cur.densityA) * smooth;
        out.blend = t;
        return out;
    }
    [[nodiscard]] float PreparedUntil() const { return m_PreparedUntil; }
    [[nodiscard]] int PreparedWaves() const { return m_Count; }

private:
    struct Wave {
        float start = 0.0f, duration = 2.5f;
        Math::Vector3 offsetA{}, offsetB{};
        float evolveA = 0.0f, evolveB = 0.0f;
        float densityA = 1.0f, densityB = 1.0f;
    };
    static Math::Vector3 WindVector(const SkySettings& s) {
        const float rad = s.cloudWindDirection * 3.14159265f / 180.0f;
        const float speed = std::clamp(s.cloudWindSpeed, 0.0f, 4.0f);
        return Math::Vector3(std::cos(rad) * speed, 0.0f, std::sin(rad) * speed);
    }
    Wave m_Waves[kRingSize];
    int m_Head = 0, m_Count = 0;
    float m_PreparedUntil = 0.0f;
    Math::Vector3 m_NextOffset{};
    float m_NextEvolve = 0.0f, m_NextDensity = 1.0f;
    float m_WindDir = 0.0f, m_WindSpeed = 0.0f, m_Coverage = 0.0f, m_Density = 0.0f;
    bool m_Ready = false;
};

// CPU sky renderer. The procedural sky is cached in a small equirectangular
// lookup table and refreshed when lighting or animation changes; per-pixel
// work is a bilinear lookup plus a sun disc.
class SkyRenderer {
public:
    // Render the sky into every pixel of the framebuffer.  The depth buffer is
    // intentionally untouched so geometry can be drawn afterwards.
    void Render(const Camera3D& camera, Framebuffer& framebuffer, const SkySettings& settings) const;

    // Sample the cached sky in a world-space direction.
    [[nodiscard]] Color Sample(const Math::Vector3& direction, const SkySettings& settings) const;

    // Invalidate the cached lookup table (e.g. after changing many settings).
    void Invalidate() noexcept { m_LutValid = false; }

    // Drop the cache to free memory.
    void Reset() noexcept {
        m_Lut.clear();
        m_LutValid = false;
        m_LutTime = -1.0f;
    }

private:
    void UpdateLut(const SkySettings& settings) const;
    [[nodiscard]] bool LutNeedsUpdate(const SkySettings& settings) const;
    [[nodiscard]] Color SampleAt(const Math::Vector3& direction,
                                 const SkySettings& settings) const;

    mutable std::vector<Color> m_Lut;
    mutable int m_LutWidth = 256;
    mutable int m_LutHeight = 128;
    mutable bool m_LutValid = false;
    mutable float m_LutTime = -1.0f;
    mutable Math::Vector3 m_LutSunDirection{0.0f, 0.0f, 0.0f};
    mutable SkySettings m_LutSettings;
};

// Evaluate the procedural sky directly (no caching).  Useful for tests and for
// generating cubemaps / thumbnails.
[[nodiscard]] Color SampleSky(const Math::Vector3& direction, const SkySettings& settings);

// Convert a linear colour to an 8-bit framebuffer colour with ACES tone mapping
// and sRGB-ish gamma correction.
[[nodiscard]] Color TonemapColor(const Color& linear, float exposure, bool enableGamma = true);

} // namespace Sharp::Renderer

namespace Sharp {
    using Renderer::SkyRenderer;
    using Renderer::SkySettings;
    using Renderer::SampleSky;
}