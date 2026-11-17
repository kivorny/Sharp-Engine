#include "Engine/3D/Renderer/Sky.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Sharp::Renderer {

namespace {

constexpr float Pi = 3.14159265358979323846f;
constexpr float TwoPi = 6.28318530717958647692f;
constexpr float HalfPi = 1.57079632679489661923f;

float Clamp01(float value) {
    return std::clamp(value, 0.0f, 1.0f);
}

float Mix(float a, float b, float t) {
    return a + (b - a) * t;
}

float Smoothstep(float edge0, float edge1, float x) {
    if (std::abs(edge1 - edge0) < 1e-8f) {
        return x < edge0 ? 0.0f : 1.0f;
    }
    const float t = Clamp01((x - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

float Fract(float value) {
    return value - std::floor(value);
}

Color ColorMul(const Color& a, const Color& b) {
    return Color(a.r * b.r, a.g * b.g, a.b * b.b, a.a * b.a);
}

Color ColorAdd(const Color& a, const Color& b) {
    return Color(a.r + b.r, a.g + b.g, a.b + b.b, a.a + b.a);
}

Color ColorScale(const Color& a, float s) {
    return Color(a.r * s, a.g * s, a.b * s, a.a * s);
}

Color ColorLerp(const Color& a, const Color& b, float t) {
    return Color(Mix(a.r, b.r, t), Mix(a.g, b.g, t),
                 Mix(a.b, b.b, t), Mix(a.a, b.a, t));
}

float Hash21(float x, float y) {
    return Fract(std::sin(x * 127.1f + y * 311.7f) * 43758.5453123f);
}

float Hash31(float x, float y, float z) {
    return Fract(std::sin(x * 127.1f + y * 311.7f + z * 74.7f) * 43758.5453123f);
}

float ValueNoise(float x, float y) {
    const float xi = std::floor(x);
    const float yi = std::floor(y);
    const float xf = x - xi;
    const float yf = y - yi;
    const float u = xf * xf * (3.0f - 2.0f * xf);
    const float v = yf * yf * (3.0f - 2.0f * yf);
    const float a = Hash21(xi, yi);
    const float b = Hash21(xi + 1.0f, yi);
    const float c = Hash21(xi, yi + 1.0f);
    const float d = Hash21(xi + 1.0f, yi + 1.0f);
    return Mix(Mix(a, b, u), Mix(c, d, u), v);
}

float Fbm(float x, float y, int octaves) {
    float value = 0.0f;
    float amplitude = 0.5f;
    float frequency = 1.0f;
    float total = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        value += ValueNoise(x * frequency, y * frequency) * amplitude;
        total += amplitude;
        frequency *= 2.03f;
        amplitude *= 0.5f;
    }
    return total > 1e-6f ? value / total : 0.0f;
}

float RayleighPhase(float cosTheta) {
    return 0.75f * (1.0f + cosTheta * cosTheta);
}

float MiePhase(float cosTheta, float g) {
    const float g2 = g * g;
    const float denominator = 1.0f + g2 - 2.0f * g * cosTheta;
    if (denominator <= 1e-5f) {
        return 0.0f;
    }
    return (1.0f - g2) /
           (4.0f * Pi * denominator * std::sqrt(denominator));
}

Color Atmosphere(const Math::Vector3& direction,
                 const Math::Vector3& sunDirection,
                 const SkySettings& settings) {
    const float sunAmount = std::max(0.0f, direction.Dot(sunDirection));
    const float zenith = std::max(0.0f, direction.y);
    const float zenithAngle = std::acos(std::clamp(direction.y, 0.0f, 1.0f));
    const float opticalDepth =
        1.0f / (zenith + 0.15f * std::pow(93.885f - zenithAngle * 180.0f / Pi, -1.253f));

    const float rayleighPhase = RayleighPhase(sunAmount);
    const float miePhase = MiePhase(sunAmount, settings.mieDirectionalG);

    Color betaR(5.5e-6f, 13.0e-6f, 22.4e-6f);
    betaR = ColorScale(betaR, settings.rayleigh);
    Color betaM(21.0e-6f, 21.0e-6f, 21.0e-6f);
    betaM = ColorScale(betaM, settings.mie * settings.turbidity);

    const Color betaRScat = ColorScale(betaR, 8.0e3f);
    const Color betaMScat = ColorScale(betaM, 1.2f);
    const Color sunColor(1.0f, 0.94f, 0.86f, 1.0f);

    Color scattering = ColorAdd(
        ColorScale(ColorMul(betaRScat, sunColor), rayleighPhase * settings.sunIntensity * opticalDepth),
        ColorScale(ColorMul(betaMScat, sunColor), miePhase * settings.sunIntensity * opticalDepth)
    );

    const Color extinction = Color(
        std::exp(-(betaR.r + betaM.r) * opticalDepth),
        std::exp(-(betaR.g + betaM.g) * opticalDepth),
        std::exp(-(betaR.b + betaM.b) * opticalDepth),
        1.0f
    );

    Color color = ColorMul(scattering, extinction);

    const float heightBlend = std::pow(1.0f - zenith, 3.0f);
    const Color gradient = ColorLerp(settings.zenithColor, settings.horizonColor, heightBlend);
    const float horizon = std::exp(-std::abs(direction.y) * 7.0f);
    color = ColorLerp(color, gradient, 0.65f + 0.18f * horizon);
    color = ColorAdd(color, ColorScale(gradient, settings.ambientIntensity));

    // Aerial perspective: the horizon is brighter and hazier than the zenith.
    color = ColorAdd(color, ColorScale(settings.horizonColor, horizon * 0.08f));

    return color;
}

Color CloudLayer(const Math::Vector3& direction,
                 const Math::Vector3& sunDirection,
                 const SkySettings& settings,
                 const Color& skyColor) {
    if (!settings.enableClouds || direction.y <= 0.012f) {
        return skyColor;
    }

    const float invY = 1.0f / std::max(direction.y, 0.025f);
    const float cloudPlane = settings.cloudAltitude * settings.cloudScale * 1.3f;
    const float px = direction.x * invY * cloudPlane;
    const float pz = direction.z * invY * cloudPlane;
    const float wind = settings.cloudTime * settings.cloudSpeed;

    const float sampleX = px + wind;
    const float sampleZ = pz - wind * 0.63f;
    const float warpX = ValueNoise(sampleX * 0.55f + 13.7f, sampleZ * 0.55f - 9.2f);
    const float warpZ = ValueNoise(sampleX * 0.55f - 5.3f, sampleZ * 0.55f + 17.1f);
    float f = Fbm(sampleX + (warpX - 0.5f) * 0.56f,
                  sampleZ + (warpZ - 0.5f) * 0.56f, 5);
    f = Clamp01((f - 0.5f) * (1.8f + std::max(0.0f, settings.cloudSharpness) * 1.25f) + 0.5f);

    const float coverage = Clamp01(1.0f - settings.cloudCoverage);
    float cloud = Smoothstep(coverage, coverage + 0.105f, f);
    cloud *= Smoothstep(0.0f, 0.10f, direction.y);
    cloud *= 1.0f - Smoothstep(0.72f, 1.0f, direction.y) * 0.25f;

    const float sunAmount = std::max(0.0f, direction.Dot(sunDirection));
    const float phase = std::pow(sunAmount, 6.0f);
    const float cloudInterior = Smoothstep(coverage + 0.12f, coverage + 0.36f, f);
    const Color cloudShadow(0.28f, 0.34f, 0.43f, 1.0f);
    const Color cloudLight = ColorLerp(Color(0.82f, 0.87f, 0.93f, 1.0f),
                                      Color(1.0f, 0.98f, 0.95f, 1.0f), phase);
    Color cloudColor = ColorLerp(cloudShadow, cloudLight, Clamp01(0.18f + phase * 0.82f));
    cloudColor = ColorLerp(cloudColor, cloudShadow,
                           cloudInterior * (0.20f + (1.0f - sunAmount) * 0.16f));
    cloudColor = ColorAdd(cloudColor, ColorScale(Color(1.0f, 0.84f, 0.62f, 1.0f),
                                                 std::pow(sunAmount, 8.0f) * 0.22f));

    return ColorLerp(skyColor, cloudColor, Clamp01(cloud * settings.cloudOpacity));
}

Color StarLayer(const Math::Vector3& direction, const SkySettings& settings) {
    if (!settings.enableStars || settings.starIntensity <= 0.001f || direction.y <= 0.0f) {
        return Color(0.0f, 0.0f, 0.0f, 0.0f);
    }

    const float scale = 620.0f;
    const float star = Hash31(std::floor(direction.x * scale),
                              std::floor(direction.y * scale),
                              std::floor(direction.z * scale));
    const float core = Smoothstep(0.9977f, 0.9997f, star);
    const float halo = Smoothstep(0.9990f, 1.0f, star) * 0.35f;
    const float horizonFade = Smoothstep(0.0f, 0.22f, direction.y);
    const float twinkle = 0.75f + 0.25f * std::sin(settings.cloudTime * 2.1f + star * 120.0f);
    return ColorScale(Color(0.86f, 0.92f, 1.0f, 1.0f),
                      (core + halo) * settings.starIntensity * horizonFade * twinkle);
}

bool NearlyEqual(float a, float b, float epsilon = 1e-4f) {
    return std::abs(a - b) <= epsilon;
}

bool SameColor(const Color& a, const Color& b) {
    return NearlyEqual(a.r, b.r) && NearlyEqual(a.g, b.g) &&
           NearlyEqual(a.b, b.b) && NearlyEqual(a.a, b.a);
}

} // namespace

Color TonemapColor(const Color& linear, float exposure, bool enableGamma) {
    const auto aces = [](float value) {
        const float x = std::max(0.0f, value);
        return Clamp01((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f));
    };

    Color mapped(aces(linear.r * exposure),
                 aces(linear.g * exposure),
                 aces(linear.b * exposure),
                 Clamp01(linear.a));

    if (enableGamma) {
        mapped.r = std::pow(mapped.r, 1.0f / 2.2f);
        mapped.g = std::pow(mapped.g, 1.0f / 2.2f);
        mapped.b = std::pow(mapped.b, 1.0f / 2.2f);
    }
    return mapped;
}

Color SampleSky(const Math::Vector3& direction, const SkySettings& settings) {
    Math::Vector3 dir = direction.Normalized();
    if (dir.LengthSquared() < 0.5f) {
        dir = Math::Vector3(0.0f, 1.0f, 0.0f);
    }

    Math::Vector3 sun = settings.sunDirection.Normalized();
    if (sun.LengthSquared() < 0.5f) {
        sun = Math::Vector3(0.35f, 0.62f, 0.42f).Normalized();
    }

    Color color = Atmosphere(dir, sun, settings);
    color = CloudLayer(dir, sun, settings, color);
    color = ColorAdd(color, StarLayer(dir, settings));

    if (dir.y < 0.0f) {
        const float below = Smoothstep(0.0f, 0.035f, -dir.y);
        color = ColorLerp(color, settings.groundColor, below);
    }

    return color;
}

bool SkyRenderer::LutNeedsUpdate(const SkySettings& settings) const {
    if (!m_LutValid || m_Lut.empty()) {
        return true;
    }
    if (std::abs(settings.cloudTime - m_LutTime) > 0.12f) {
        return true;
    }
    const Math::Vector3 normalizedSun = settings.sunDirection.Normalized();
    if ((normalizedSun - m_LutSunDirection).LengthSquared() > 1e-6f) {
        return true;
    }

    const SkySettings& old = m_LutSettings;
    return !NearlyEqual(settings.turbidity, old.turbidity) ||
           !NearlyEqual(settings.rayleigh, old.rayleigh) ||
           !NearlyEqual(settings.mie, old.mie) ||
           !NearlyEqual(settings.mieDirectionalG, old.mieDirectionalG) ||
           !NearlyEqual(settings.exposure, old.exposure) ||
           !NearlyEqual(settings.sunIntensity, old.sunIntensity) ||
           !NearlyEqual(settings.sunDiscIntensity, old.sunDiscIntensity) ||
           !NearlyEqual(settings.ambientIntensity, old.ambientIntensity) ||
           settings.enableClouds != old.enableClouds ||
           !NearlyEqual(settings.cloudCoverage, old.cloudCoverage) ||
           !NearlyEqual(settings.cloudSharpness, old.cloudSharpness) ||
           !NearlyEqual(settings.cloudAltitude, old.cloudAltitude) ||
           !NearlyEqual(settings.cloudScale, old.cloudScale) ||
           !NearlyEqual(settings.cloudSpeed, old.cloudSpeed) ||
           !NearlyEqual(settings.cloudOpacity, old.cloudOpacity) ||
           settings.enableStars != old.enableStars ||
           !NearlyEqual(settings.starIntensity, old.starIntensity) ||
           !SameColor(settings.zenithColor, old.zenithColor) ||
           !SameColor(settings.horizonColor, old.horizonColor) ||
           !SameColor(settings.groundColor, old.groundColor);
}

void SkyRenderer::UpdateLut(const SkySettings& settings) const {
    const int width = std::max(64, m_LutWidth);
    const int height = std::max(32, m_LutHeight);
    m_Lut.assign(static_cast<size_t>(width) * static_cast<size_t>(height), Color::Black);

    for (int y = 0; y < height; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height);
        const float latitude = (v * 2.0f - 1.0f) * HalfPi;
        const float cosLat = std::cos(latitude);
        const float sinLat = std::sin(latitude);

        for (int x = 0; x < width; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width);
            const float longitude = (u * 2.0f - 1.0f) * Pi;
            const Math::Vector3 direction(cosLat * std::sin(longitude),
                                          sinLat,
                                          cosLat * std::cos(longitude));
            m_Lut[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)] =
                SampleSky(direction, settings);
        }
    }

    m_LutValid = true;
    m_LutTime = settings.cloudTime;
    m_LutSunDirection = settings.sunDirection.Normalized();
    m_LutSettings = settings;
}

Color SkyRenderer::Sample(const Math::Vector3& direction, const SkySettings& settings) const {
    if (LutNeedsUpdate(settings)) {
        UpdateLut(settings);
    }
    if (m_Lut.empty()) {
        return Color::Black;
    }

    Math::Vector3 dir = direction.Normalized();
    if (dir.LengthSquared() < 0.5f) {
        dir = Math::Vector3(0.0f, 1.0f, 0.0f);
    }

    const int width = std::max(64, m_LutWidth);
    const int height = std::max(32, m_LutHeight);
    const float u = std::atan2(dir.x, dir.z) / TwoPi + 0.5f;
    const float v = std::asin(std::clamp(dir.y, -1.0f, 1.0f)) / Pi + 0.5f;

    const float fx = u * static_cast<float>(width) - 0.5f;
    const float fy = v * static_cast<float>(height) - 0.5f;
    int x0 = static_cast<int>(std::floor(fx));
    int y0 = static_cast<int>(std::floor(fy));
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);
    x0 %= width;
    if (x0 < 0) x0 += width;
    const int x1 = (x0 + 1) % width;
    y0 = std::clamp(y0, 0, height - 1);
    const int y1 = std::clamp(y0 + 1, 0, height - 1);

    const Color c00 = m_Lut[static_cast<size_t>(y0) * static_cast<size_t>(width) + static_cast<size_t>(x0)];
    const Color c10 = m_Lut[static_cast<size_t>(y0) * static_cast<size_t>(width) + static_cast<size_t>(x1)];
    const Color c01 = m_Lut[static_cast<size_t>(y1) * static_cast<size_t>(width) + static_cast<size_t>(x0)];
    const Color c11 = m_Lut[static_cast<size_t>(y1) * static_cast<size_t>(width) + static_cast<size_t>(x1)];

    return ColorLerp(ColorLerp(c00, c10, tx), ColorLerp(c01, c11, tx), ty);
}

void SkyRenderer::Render(const Camera3D& camera,
                         Framebuffer& framebuffer,
                         const SkySettings& settings) const {
    if (!framebuffer.IsValid() || settings.exposure <= 0.0f) {
        return;
    }

    if (LutNeedsUpdate(settings)) {
        UpdateLut(settings);
    }

    Math::Vector3 forward = (camera.target - camera.position).Normalized();
    if (forward.LengthSquared() < 0.5f) {
        forward = Math::Vector3(0.0f, 0.0f, -1.0f);
    }
    Math::Vector3 right = forward.Cross(camera.up).Normalized();
    if (right.LengthSquared() < 0.5f) {
        right = Math::Vector3(1.0f, 0.0f, 0.0f);
    }
    const Math::Vector3 up = right.Cross(forward).Normalized();

    const float tanHalfFov = std::tan(camera.fov * 0.5f);
    const float aspect = camera.aspectRatio > 1e-5f ? camera.aspectRatio : 1.0f;
    const Math::Vector3 sun = settings.sunDirection.Normalized();
    const int width = framebuffer.GetWidth();
    const int height = framebuffer.GetHeight();

    for (int y = 0; y < height; ++y) {
        const float ndcY = 1.0f - (static_cast<float>(y) + 0.5f) / static_cast<float>(height) * 2.0f;
        for (int x = 0; x < width; ++x) {
            const float ndcX = (static_cast<float>(x) + 0.5f) / static_cast<float>(width) * 2.0f - 1.0f;
            const Math::Vector3 direction = (forward +
                                             right * (ndcX * tanHalfFov * aspect) +
                                             up * (ndcY * tanHalfFov)).Normalized();
            Color color = Sample(direction, settings);

            if (settings.enableSunDisc && sun.LengthSquared() > 0.5f) {
                const float angle = std::acos(std::clamp(direction.Dot(sun), -1.0f, 1.0f));
                const float edge = std::max(0.0005f, tanHalfFov * 2.0f / height);
                const float disc = 1.0f - Smoothstep(SunDiscAngularRadius - edge,
                                                     SunDiscAngularRadius + edge, angle);
                const float glow = std::exp(-std::pow(angle / (SunDiscAngularRadius * 2.0f), 2.0f)) * 0.12f;
                color = ColorAdd(color, ColorScale(Color(1.0f, 0.94f, 0.76f, 1.0f),
                                                   (disc + glow) * std::max(0.0f, settings.sunDiscIntensity)));
            }

            color = TonemapColor(color, settings.exposure, true);
            framebuffer.SetPixelUnchecked(x, y, color.ToRGBA8());
        }
    }
}

} // namespace Sharp::Renderer