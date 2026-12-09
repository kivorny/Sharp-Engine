#pragma once

#include "Engine/2D/Renderer/Color.hpp"
#include "Engine/2D/Renderer/Framebuffer.hpp"
#include "Engine/3D/Camera/Camera3D.hpp"
#include "Engine/3D/Math/Vector3.hpp"

#include <vector>

namespace Sharp::Renderer {

// Readable solar disc at the editor's mobile viewport resolution (radians).
inline constexpr float SunDiscAngularRadius = 0.045f;

enum class CloudQuality : int {
    Low = 0,
    Balanced = 1,
    High = 2
};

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

    // Clouds
    bool enableClouds = true;
    float cloudCoverage = 0.46f;
    float cloudSharpness = 1.15f;
    float cloudAltitude = 1200.0f;
    float cloudScale = 0.00042f;
    float cloudSpeed = 0.0045f;
    float cloudTime = 0.0f;
    float cloudOpacity = 0.92f;
    CloudQuality cloudQuality = CloudQuality::Balanced;

    // Wind direction in radians, compass style: 0 = north, 90 = east,
    // 180 = south, 270 = west. cloudSpeed is the drift magnitude.
    float cloudWindDirection = 0.0f;

    // Vertical structure of the cumulus layer (Godot Sky3D model).
    // cloudThickness is the layer depth in units of 900 m, cloudAbsorption
    // controls how quickly the layer self-shadows and cloudIntensity scales
    // the light the clouds receive from the sun.
    float cloudThickness = 1.0f;
    float cloudAbsorption = 2.0f;
    float cloudIntensity = 1.0f;

    // Cirrus layer (Godot Sky3D model): a thin, high, fast-dispersing veil
    // drawn on top of the cumulus.
    bool enableCirrus = true;
    float cirrusCoverage = 0.45f;
    float cirrusThickness = 1.7f;
    float cirrusAbsorption = 2.0f;
    float cirrusIntensity = 1.6f;
    float cirrusScale = 1.2f;
    float cirrusSpeed = 0.2f;

    // Night / extras
    bool enableStars = true;
    float starIntensity = 0.0f;

    // Fallback colours (also used below the horizon)
    Color zenithColor{0.04f, 0.16f, 0.65f, 1.0f};
    Color horizonColor{0.52f, 0.72f, 0.92f, 1.0f};
    Color groundColor{0.36f, 0.43f, 0.52f, 0.55f};
};

// CPU sky renderer. The procedural sky is cached in a small equirectangular
// lookup table and refreshed when lighting, clouds, or the camera's world
// position changes; per-pixel work is a bilinear lookup plus a sun disc.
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
        m_LutCameraPosition = Math::Vector3::Zero;
    }

private:
    void UpdateLut(const SkySettings& settings,
                   const Math::Vector3& cameraPosition = Math::Vector3::Zero) const;
    [[nodiscard]] bool LutNeedsUpdate(
        const SkySettings& settings,
        const Math::Vector3& cameraPosition = Math::Vector3::Zero) const;
    [[nodiscard]] Color SampleAt(const Math::Vector3& direction,
                                 const SkySettings& settings,
                                 const Math::Vector3& cameraPosition) const;

    mutable std::vector<Color> m_Lut;
    mutable int m_LutWidth = 256;
    mutable int m_LutHeight = 128;
    mutable bool m_LutValid = false;
    mutable float m_LutTime = -1.0f;
    mutable Math::Vector3 m_LutSunDirection{0.0f, 0.0f, 0.0f};
    mutable Math::Vector3 m_LutCameraPosition = Math::Vector3::Zero;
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