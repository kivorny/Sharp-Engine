#include "Engine/3D/Renderer/Sky.hpp"
#include "Engine/RustCore/rust_core.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <stdexcept>

namespace Sharp::Renderer {

namespace {

constexpr float Pi = 3.14159265358979323846f;
constexpr float TwoPi = 6.28318530717958647692f;
constexpr float HalfPi = 1.57079632679489661923f;
constexpr float CloudLutCameraMoveThreshold = 8.0f;
constexpr uint32_t CloudDensityResolution = 32;

float Mix(float a, float b, float t);

std::shared_ptr<const std::vector<float>> GetCloudDensityVolume(
    const SkySettings& settings) {
    static std::mutex cacheMutex;
    static std::shared_ptr<const std::vector<float>> cachedVolume;
    static float cachedCoverage = -1.0f;
    static float cachedScale = -1.0f;

    const float coverage = std::isfinite(settings.cloudCoverage)
        ? std::clamp(settings.cloudCoverage, 0.0f, 1.0f) : 0.0f;
    const float scale = std::isfinite(settings.cloudScale)
        ? std::clamp(settings.cloudScale, 0.00005f, 0.004f) : 0.00042f;

    std::lock_guard<std::mutex> lock(cacheMutex);
    if (!cachedVolume || cachedCoverage != coverage || cachedScale != scale) {
        const size_t count = static_cast<size_t>(CloudDensityResolution) *
                             CloudDensityResolution * CloudDensityResolution;
        auto volume = std::make_shared<std::vector<float>>(count);
        const int status = generate_volumetric_cloud_density(
            volume->data(), volume->size(), CloudDensityResolution,
            CloudDensityResolution, CloudDensityResolution, coverage, scale);
        if (status != 0) {
            throw std::runtime_error("Rust cloud density generation failed");
        }
        cachedVolume = std::move(volume);
        cachedCoverage = coverage;
        cachedScale = scale;
    }
    return cachedVolume;
}

float SampleCloudDensityVolume(const Math::Vector3& point,
                               const std::vector<float>& volume) {
    const auto coordinate = [](float value) {
        return value - std::floor(value);
    };
    const float fx = coordinate(point.x) * CloudDensityResolution;
    const float fy = coordinate(point.y) * CloudDensityResolution;
    const float fz = coordinate(point.z) * CloudDensityResolution;
    const uint32_t x0 = static_cast<uint32_t>(fx) % CloudDensityResolution;
    const uint32_t y0 = static_cast<uint32_t>(fy) % CloudDensityResolution;
    const uint32_t z0 = static_cast<uint32_t>(fz) % CloudDensityResolution;
    const uint32_t x1 = (x0 + 1) % CloudDensityResolution;
    const uint32_t y1 = (y0 + 1) % CloudDensityResolution;
    const uint32_t z1 = (z0 + 1) % CloudDensityResolution;
    const float tx = fx - std::floor(fx);
    const float ty = fy - std::floor(fy);
    const float tz = fz - std::floor(fz);
    const auto at = [&volume](uint32_t x, uint32_t y, uint32_t z) {
        return volume[(static_cast<size_t>(z) * CloudDensityResolution + y) *
                      CloudDensityResolution + x];
    };
    const float z0Value = Mix(
        Mix(Mix(at(x0, y0, z0), at(x1, y0, z0), tx),
            Mix(at(x0, y1, z0), at(x1, y1, z0), tx), ty),
        Mix(Mix(at(x0, y0, z1), at(x1, y0, z1), tx),
            Mix(at(x0, y1, z1), at(x1, y1, z1), tx), ty), tz);
    return z0Value;
}

float Clamp01(float value) {
    return std::clamp(value, 0.0f, 1.0f);
}

// Wind direction in the compass convention used by the Sky3D plugin:
// 0 rad = north (-Z), 90 deg = east (+X), 180 deg = south, 270 deg = west.
Math::Vector3 WindVector(float radians) {
    return Math::Vector3(std::sin(radians), 0.0f, -std::cos(radians));
}

float Fract(float value) {
    return value - std::floor(value);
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

uint32_t HashCell(int x, int y, int z) {
    uint32_t value = static_cast<uint32_t>(x) * 1597334677u ^
                     static_cast<uint32_t>(y) * 3812015801u ^
                     static_cast<uint32_t>(z) * 2798796415u;
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

float RandomCell(int x, int y, int z) {
    return static_cast<float>(HashCell(x, y, z)) * (1.0f / 4294967295.0f);
}

Math::Vector3 RandomVector(int x, int y, int z) {
    const float seed = RandomCell(x, y, z);
    return Math::Vector3(seed, Fract(seed * 1.2154f + 0.173f),
                         Fract(seed * 1.3453f + 0.417f));
}

Math::Vector3 Gradient(int x, int y, int z) {
    constexpr float Diagonal = 0.70710678118f;
    static const Math::Vector3 gradients[] = {
        { Diagonal,  Diagonal, 0.0f}, {-Diagonal,  Diagonal, 0.0f},
        { Diagonal, -Diagonal, 0.0f}, {-Diagonal, -Diagonal, 0.0f},
        { Diagonal, 0.0f,  Diagonal}, {-Diagonal, 0.0f,  Diagonal},
        { Diagonal, 0.0f, -Diagonal}, {-Diagonal, 0.0f, -Diagonal},
        {0.0f,  Diagonal,  Diagonal}, {0.0f, -Diagonal,  Diagonal},
        {0.0f,  Diagonal, -Diagonal}, {0.0f, -Diagonal, -Diagonal}
    };
    return gradients[HashCell(x, y, z) % 12u];
}

float Perlin3D(const Math::Vector3& point) {
    const int x = static_cast<int>(std::floor(point.x));
    const int y = static_cast<int>(std::floor(point.y));
    const int z = static_cast<int>(std::floor(point.z));
    const float fx = point.x - static_cast<float>(x);
    const float fy = point.y - static_cast<float>(y);
    const float fz = point.z - static_cast<float>(z);
    const float u = fx * fx * fx * (fx * (fx * 6.0f - 15.0f) + 10.0f);
    const float v = fy * fy * fy * (fy * (fy * 6.0f - 15.0f) + 10.0f);
    const float w = fz * fz * fz * (fz * (fz * 6.0f - 15.0f) + 10.0f);

    float corners[2][2][2]{};
    for (int dz = 0; dz < 2; ++dz) {
        for (int dy = 0; dy < 2; ++dy) {
            for (int dx = 0; dx < 2; ++dx) {
                const Math::Vector3 offset(fx - static_cast<float>(dx),
                                           fy - static_cast<float>(dy),
                                           fz - static_cast<float>(dz));
                corners[dz][dy][dx] =
                    Gradient(x + dx, y + dy, z + dz).Dot(offset);
            }
        }
    }

    const float z0 = Mix(Mix(Mix(corners[0][0][0], corners[0][0][1], u),
                             Mix(corners[0][1][0], corners[0][1][1], u), v),
                         Mix(Mix(corners[1][0][0], corners[1][0][1], u),
                             Mix(corners[1][1][0], corners[1][1][1], u), v), w);
    return Clamp01(0.5f + z0 * 1.35f);
}

float Worley3D(const Math::Vector3& point) {
    const int x = static_cast<int>(std::floor(point.x));
    const int y = static_cast<int>(std::floor(point.y));
    const int z = static_cast<int>(std::floor(point.z));
    float nearestSquared = 3.0f;
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const int cellX = x + dx;
                const int cellY = y + dy;
                const int cellZ = z + dz;
                const Math::Vector3 feature =
                    Math::Vector3(static_cast<float>(cellX), static_cast<float>(cellY),
                                  static_cast<float>(cellZ)) +
                    RandomVector(cellX, cellY, cellZ);
                const Math::Vector3 delta = feature - point;
                nearestSquared = std::min(nearestSquared, delta.Dot(delta));
            }
        }
    }
    return std::sqrt(nearestSquared);
}

// ---------------------------------------------------------------------------
// Volumetric cumulus, ported from kotivas/skygl (shaders/clouds_pass.frag).
// skygl samples 3D Perlin-Worley textures and a weather map on the GPU; here
// the same signals are evaluated procedurally so the CPU sky needs no textures.
// ---------------------------------------------------------------------------

constexpr float EarthRadius = 6360000.0f;

float Remap(float value, float oldMin, float oldMax, float newMin, float newMax) {
    const float range = oldMax - oldMin;
    if (std::abs(range) < 1e-6f) return newMin;
    return newMin + (value - oldMin) / range * (newMax - newMin);
}

// Inverted Worley fBm (skygl base_noise.comp G/B/A channels).
float WorleyFbm(const Math::Vector3& p) {
    const float w0 = 1.0f - Clamp01(Worley3D(p));
    const float w1 = 1.0f - Clamp01(Worley3D(p * 2.0f + Math::Vector3(3.1f, 1.7f, 5.3f)));
    return w0 * 0.75f + w1 * 0.25f;
}

float WorleyDetailFbm(const Math::Vector3& p) {
    const float w0 = 1.0f - Clamp01(Worley3D(p));
    const float w1 = 1.0f - Clamp01(Worley3D(p * 2.03f + Math::Vector3(7.1f, 2.8f, 4.3f)));
    const float w2 = 1.0f - Clamp01(Worley3D(p * 4.11f + Math::Vector3(2.4f, 8.2f, 1.6f)));
    return w0 * 0.55f + w1 * 0.30f + w2 * 0.15f;
}

float HeightGradient(float h, float cloudType) {
    const float stratus = Smoothstep(0.0f, 0.06f, h) *
                          (1.0f - Smoothstep(0.22f, 0.72f, h));
    const float cumulus = Smoothstep(0.0f, 0.24f, h) *
                          (1.0f - Smoothstep(0.58f, 1.0f, h));
    const float cumulonimbus = Smoothstep(0.0f, 0.18f, h) *
                               (1.0f - Smoothstep(0.76f, 1.0f, h));
    const float a = 1.0f - cloudType;
    return a * a * stratus + 2.0f * cloudType * a * cumulus +
           cloudType * cloudType * cumulonimbus;
}

struct CloudWeather {
    float coverage = 0.0f;
    float cloudType = 0.0f;
    float precipitation = 0.0f;
};

// Procedural stand-in for skygl's weather map (R coverage, G precipitation,
// B cloud type).  x/z are in base-noise units.
CloudWeather SampleWeather(float x, float z, float userCoverage) {
    const float wx = x * 0.11f;
    const float wz = z * 0.11f;
    const float large = Perlin3D({wx, 0.21f, wz}) * 0.65f +
                        Perlin3D({wx * 2.3f + 7.1f, 0.53f, wz * 2.3f - 3.9f}) * 0.35f;
    CloudWeather weather;
    weather.coverage = Smoothstep(0.62f - userCoverage * 0.42f, 0.78f - userCoverage * 0.30f, large) *
                       Mix(0.3f, 0.8f, userCoverage);
    weather.cloudType = Clamp01(Perlin3D({wx * 0.7f - 13.0f, 0.77f, wz * 0.7f + 4.0f}) * 1.5f - 0.15f);
    weather.precipitation = Clamp01((weather.coverage - 0.75f) * 2.0f);
    return weather;
}

// skygl SampleDensity.  `p` is in base-noise units, `h` the height fraction
// inside the layer (0 = base, 1 = top).
float CloudDensity(const Math::Vector3& p, float h, const CloudWeather& weather,
                   float detailStrength, bool withDetail,
                   const std::vector<float>& rustDensity) {
    if (h <= 0.0f || h >= 1.0f || weather.coverage <= 0.01f) return 0.0f;
    const float gradient = HeightGradient(h, weather.cloudType);
    if (gradient <= 1e-3f) return 0.0f;

    // === base form: Perlin-Worley ===
    const float perlinRaw = Perlin3D(p) * 0.65f +
                            Perlin3D(p * 2.0f + Math::Vector3(11.0f, 3.0f, 7.0f)) * 0.35f;
    const float perlin = Clamp01((perlinRaw - 0.5f) * 2.2f + 0.5f);
    const float lowFbm = WorleyFbm(p * 1.4f);
    const float perlinWorley = Remap(perlin, lowFbm - 1.0f, 1.0f, 0.0f, 1.0f);
    float baseCloud = Remap(perlinWorley, -(1.0f - lowFbm), 1.0f, 0.0f, 1.0f);

    // === compose ===
    baseCloud = Remap(baseCloud, 1.0f - weather.coverage, 1.0f, 0.0f, 1.0f);
    baseCloud *= weather.coverage * gradient;
    if (baseCloud <= 0.0f) return 0.0f;

    // === details: erode the edges with high-frequency Worley ===
    float density = baseCloud;
    if (withDetail && detailStrength > 0.0f) {
        const Math::Vector3 detailPosition =
            p * 3.6f + Math::Vector3(0.0f, h * 2.3f, 0.0f);
        const float detailFbm = WorleyDetailFbm(detailPosition);
        const float erosion = detailFbm * detailStrength * (1.0f - baseCloud * 0.35f);
        density = Remap(baseCloud, erosion, 1.0f, 0.0f, 1.0f);
    }
    density = std::pow(Clamp01(density), Mix(1.0f, 0.5f, weather.precipitation));
    return Clamp01(density * SampleCloudDensityVolume(p, rustDensity));
}

float HenyeyGreenstein(float g, float cosTheta) {
    const float g2 = g * g;
    const float denom = std::max(1.0f + g2 - 2.0f * g * cosTheta, 1e-4f);
    return (1.0f - g2) / (4.0f * Pi * denom * std::sqrt(denom));
}

float CloudPhase(float cosTheta) {
    const float forward = HenyeyGreenstein(0.72f, cosTheta);
    const float backward = HenyeyGreenstein(-0.25f, cosTheta);
    return Mix(backward, forward, 0.78f) * (4.0f * Pi);
}

struct CloudQualityParams {
    int viewSteps;
    int lightSteps;
    float detail;
};

CloudQualityParams CloudQualityFor(CloudQuality quality) {
    switch (quality) {
    case CloudQuality::Low: return {12, 3, 0.14f};
    case CloudQuality::High: return {16, 4, 0.34f};
    case CloudQuality::Balanced:
    default: return {14, 3, 0.24f};
    }
}

// Intersect a ray from the local tangent point with a spherical altitude shell.
bool RayShell(float originHeight, const Math::Vector3& direction, float radius,
              float& tNear, float& tFar) {
    const float directionLengthSquared = direction.Dot(direction);
    if (directionLengthSquared < 1e-8f) return false;
    const float oy = originHeight + EarthRadius;
    const float b = oy * direction.y;
    const float c = oy * oy - radius * radius;
    const float disc = b * b - directionLengthSquared * c;
    if (disc < 0.0f) return false;
    const float s = std::sqrt(disc);
    const float inverseDirectionLengthSquared = 1.0f / directionLengthSquared;
    tNear = (-b - s) * inverseDirectionLengthSquared;
    tFar = (-b + s) * inverseDirectionLengthSquared;
    return true;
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
    const Color sunColor = ColorMul(
        ColorLerp(Color(1.0f, 0.42f, 0.24f, 1.0f),
                  Color(1.0f, 0.94f, 0.84f, 1.0f),
                  Smoothstep(-0.15f, 0.32f, sunDirection.y)),
        settings.sunColor);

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
    color = ColorLerp(color, gradient, 0.40f + 0.10f * horizon);
    color = ColorAdd(color, ColorScale(gradient, settings.ambientIntensity));

    // Aerial perspective: the horizon is brighter and hazier than the zenith.
    color = ColorAdd(color, ColorScale(settings.horizonColor, horizon * 0.08f));

    return color;
}

Color CloudLayer(const Math::Vector3& direction,
                 const Math::Vector3& cameraPosition,
                 const Math::Vector3& sunDirection,
                 const SkySettings& settings,
                 const Color& skyColor) {
    if (!settings.enableClouds || settings.cloudCoverage <= 0.0f || direction.y <= 0.0f) {
        return skyColor;
    }

    const CloudQualityParams quality = CloudQualityFor(settings.cloudQuality);
    const auto rustDensity = GetCloudDensityVolume(settings);
    const float layerBottom = std::max(settings.cloudAltitude, 50.0f);
    const float layerThickness = 2200.0f * std::max(settings.cloudThickness, 0.05f);
    const float layerTop = layerBottom + layerThickness;
    const float camHeight = cameraPosition.y;
    if (camHeight >= layerTop) return skyColor;

    // Spherical layer like skygl: the curvature bends the layer down to the
    // horizon instead of stretching it into streaks.
    float tEnter = 0.0f;
    float tExit = 0.0f;
    float unused = 0.0f;
    if (!RayShell(camHeight, direction, EarthRadius + layerTop, unused, tExit)) return skyColor;
    if (camHeight < layerBottom) {
        float bottomFar = 0.0f;
        if (!RayShell(camHeight, direction, EarthRadius + layerBottom, unused, bottomFar)) {
            return skyColor;
        }
        tEnter = bottomFar;
    }
    constexpr float MaxDistance = 80000.0f;
    if (tEnter >= MaxDistance) return skyColor;
    tExit = std::min(tExit, std::min(MaxDistance, tEnter + layerThickness * 6.0f));
    if (tExit <= tEnter) return skyColor;

    // Base-noise frequency per metre.
    const float baseFreq = std::max(settings.cloudScale, 1e-6f) * 2.4f;
    const float userCoverage = Clamp01(settings.cloudCoverage);
    const float sharpness = std::clamp(settings.cloudSharpness, 0.1f, 4.0f);
    const Math::Vector3 wind = WindVector(settings.cloudWindDirection);
    const float drift = settings.cloudTime * settings.cloudSpeed;
    const float windX = wind.x * drift;
    const float windZ = wind.z * drift;

    // Extinction and scattering coefficients in inverse metres.
    const float sigmaT = 0.00022f * std::max(settings.cloudAbsorption, 0.05f) * sharpness;
    const float sigmaS = sigmaT * 0.90f;
    const float lightAbsorption = sigmaT * 1.35f;

    // Sun and sky light, in place of skygl's Bruneton atmosphere lookups.
    const float day = Smoothstep(-0.12f, 0.25f, sunDirection.y);
    const Color sunColor = ColorMul(
        ColorLerp(Color(1.0f, 0.50f, 0.26f), Color(1.0f, 0.96f, 0.90f),
                  Smoothstep(0.0f, 0.45f, sunDirection.y)),
        settings.sunColor);
    const float sunStrength = std::clamp(settings.sunIntensity / 5.0f, 0.0f, 2.0f) *
                              std::max(settings.cloudIntensity, 0.0f) * day * 1.8f;
    const Color sunLight = ColorScale(sunColor, sunStrength);
    const Color skyAmbient = ColorAdd(
        ColorScale(ColorLerp(settings.horizonColor, settings.zenithColor, 0.45f), 0.24f * day + 0.012f),
        ColorScale(Color(0.62f, 0.68f, 0.80f), 0.12f * day + 0.008f));
    const float mu = direction.Dot(sunDirection);
    const float lightPathLength = std::min(
        layerThickness * 4.0f,
        layerThickness / std::max(sunDirection.y, 0.15f));
    const float lightStepLength = lightPathLength / static_cast<float>(quality.lightSteps);
    const float horizontal2 = direction.x * direction.x + direction.z * direction.z;

    const int steps = quality.viewSteps;
    const float dt = (tExit - tEnter) / static_cast<float>(steps);
    const float jitter = RandomCell(
        static_cast<int>(std::floor(direction.x * 4096.0f)),
        static_cast<int>(std::floor(direction.y * 4096.0f)),
        static_cast<int>(std::floor(direction.z * 4096.0f)));
    float t = tEnter + dt * jitter;

    Color radiance(0.0f, 0.0f, 0.0f, 0.0f);
    float transmittance = 1.0f;
    float firstHit = -1.0f;

    for (int i = 0; i < steps && transmittance > 0.02f; ++i, t += dt) {
        const float px = cameraPosition.x + direction.x * t;
        const float pz = cameraPosition.z + direction.z * t;
        const float radialY = EarthRadius + camHeight + direction.y * t;
        const float altitude = std::sqrt(radialY * radialY + horizontal2 * t * t) -
                               EarthRadius;
        const float h = (altitude - layerBottom) / layerThickness;
        if (h <= 0.0f || h >= 1.0f) continue;

        const float bx = px * baseFreq + windX;
        const float bz = pz * baseFreq + windZ;
        const CloudWeather weather = SampleWeather(bx, bz, userCoverage);
        if (weather.coverage <= 0.01f) continue;

        const Math::Vector3 p(bx, altitude * baseFreq * 1.6f, bz);
        const float detailFade = 1.0f - Smoothstep(8000.0f, 30000.0f, t);
        const float density = CloudDensity(p, h, weather, quality.detail * detailFade,
                                           quality.detail > 0.0f && detailFade > 0.05f,
                                           *rustDensity);
        if (density <= 1e-4f) continue;
        if (firstHit < 0.0f) firstHit = t;

        // Integrate cloud optical depth toward the sun for Beer-Lambert shadowing.
        float lightDepth = 0.0f;
        float directTransmittance = 0.0f;
        if (sunDirection.y > 0.0f) {
            for (int s = 0; s < quality.lightSteps; ++s) {
                const float lt = lightStepLength * (static_cast<float>(s) + 0.5f);
                const float sunHorizontal2 =
                    sunDirection.x * sunDirection.x + sunDirection.z * sunDirection.z;
                const float lAlt = altitude + sunDirection.y * lt -
                                   (sunHorizontal2 * lt * lt) / (2.0f * EarthRadius);
                const float lh = (lAlt - layerBottom) / layerThickness;
                if (lh <= 0.0f || lh >= 1.0f) break;
                const float lx = (px + sunDirection.x * lt) * baseFreq + windX;
                const float lz = (pz + sunDirection.z * lt) * baseFreq + windZ;
                const CloudWeather lw = SampleWeather(lx, lz, userCoverage);
                lightDepth += CloudDensity(Math::Vector3(lx, lAlt * baseFreq * 1.6f, lz),
                                           lh, lw, 0.0f, false, *rustDensity);
            }
            lightDepth *= lightStepLength;
            directTransmittance = std::exp(-lightDepth * lightAbsorption);
        }
        const float phase = CloudPhase(mu);

        const float sampleSigmaS = sigmaS * density;
        const float sampleSigmaT = std::max(sigmaT * density, 1e-6f);
        // The powder term keeps the forward-lit interior from looking flat.
        const float powder = 1.0f - std::exp(-density * 2.0f);
        const float powderEffect = Mix(1.0f, powder, Smoothstep(-0.2f, 0.8f, mu));
        const float ambientHeight = Mix(0.18f, 0.62f, Smoothstep(0.08f, 0.72f, h));
        const Color inscatter = ColorScale(
            ColorAdd(ColorScale(sunLight, phase * directTransmittance * powderEffect),
                     ColorScale(skyAmbient, ambientHeight)),
            sampleSigmaS);

        const float stepTransmittance = std::exp(-sampleSigmaT * dt);
        // Energy-conserving integration (Hillaire 2016), as in skygl.
        const float integral = (1.0f - stepTransmittance) / sampleSigmaT;
        radiance = ColorAdd(radiance, ColorScale(inscatter, transmittance * integral));
        transmittance *= stepTransmittance;
    }

    if (firstHit < 0.0f) return skyColor;

    const float opacity = 1.0f - transmittance;
    if (opacity <= 1e-4f) return skyColor;
    // Aerial perspective: distant clouds melt into the sky (skygl fog).
    const float fog = std::exp(-firstHit / (MaxDistance / 2.5f));
    const float horizonFade = Smoothstep(0.0f, 0.06f, direction.y);
    const Color cloudColor = ColorLerp(skyColor, ColorScale(radiance, 1.0f / opacity), fog);
    const float alpha = opacity * Clamp01(settings.cloudOpacity) * Mix(0.35f, 1.0f, fog) * horizonFade;
    Color result = ColorLerp(skyColor, cloudColor, alpha);
    result.a = 1.0f;
    return result;
}

// High-altitude clouds (skygl HighAltitudeCloud): cirrus and altocumulus on a
// shell far above the cumulus.  skygl paints them from a texture; here cirrus
// is fBm stretched along the wind and alto is a cellular field.
Color CirrusLayer(const Math::Vector3& direction,
                  const Math::Vector3& cameraPosition,
                  const Math::Vector3& sunDirection,
                  const SkySettings& settings,
                  const Color& skyColor) {
    if (!settings.enableCirrus || settings.cirrusCoverage <= 0.0f || direction.y <= 0.0f) {
        return skyColor;
    }

    constexpr float HighCloudsHeight = 8500.0f;
    float unused = 0.0f;
    float t = 0.0f;
    if (!RayShell(cameraPosition.y, direction, EarthRadius + HighCloudsHeight, unused, t) ||
        t <= 0.0f) {
        return skyColor;
    }

    const Math::Vector3 wind = WindVector(settings.cloudWindDirection);
    const float drift = settings.cloudTime * settings.cloudSpeed * settings.cirrusSpeed * 3.5f;
    const float freq = 0.00011f * std::max(settings.cirrusScale, 0.05f);
    const float x = (cameraPosition.x + direction.x * t) * freq;
    const float z = (cameraPosition.z + direction.z * t) * freq;

    // Wind space, so cirrus streaks line up with the wind.
    const float along = x * wind.x + z * wind.z + drift;
    const float across = -x * wind.z + z * wind.x;

    // === Cirrus (skygl R channel): wispy and anisotropic ===
    const float warp = Perlin3D({along * 0.6f, 0.13f, across * 0.6f}) - 0.5f;
    float cirrus = Perlin3D({along * 0.55f, 0.41f, (across + warp * 0.9f) * 3.2f}) * 0.6f +
                   Perlin3D({along * 1.3f + 5.0f, 0.83f, (across + warp) * 7.5f}) * 0.4f;
    const float coverage = Clamp01(settings.cirrusCoverage);
    cirrus = Clamp01(Remap(cirrus, 1.0f - coverage * 0.75f, 1.0f, 0.0f, 1.0f));
    cirrus *= Perlin3D({along * 0.18f - 3.0f, 0.57f, across * 0.18f}) * 1.4f;

    // === Alto (skygl G channel): small puffs, slower than cirrus ===
    const float altoDrift = drift * (2.0f / 3.5f);
    const Math::Vector3 altoP((x + wind.x * altoDrift) * 6.0f, 0.3f,
                              (z + wind.z * altoDrift) * 6.0f);
    const float altoMask = Clamp01(Remap(Perlin3D({x * 0.45f + 9.0f, 0.61f, z * 0.45f}),
                                         1.05f - coverage * 0.6f, 1.0f, 0.0f, 1.0f));
    const float alto = altoMask > 0.0f
        ? Clamp01((1.0f - Worley3D(altoP)) * 1.6f - 0.7f) * altoMask
        : 0.0f;

    const float thickness = std::max(settings.cirrusThickness, 0.0f) * 0.25f;
    float alphaCirrus = Clamp01(cirrus * thickness);
    float alphaAlto = Clamp01(alto * thickness * 0.9f);

    // Forward-scattering phase plus sky light (skygl).
    const float mu = direction.Dot(sunDirection);
    const float phase = Mix(HenyeyGreenstein(-0.1f, mu), HenyeyGreenstein(0.2f, mu), 0.2f) * 4.0f * Pi;
    const float day = Smoothstep(-0.12f, 0.25f, sunDirection.y);
    const Color sunColor = ColorMul(
        ColorLerp(Color(1.0f, 0.55f, 0.32f), Color(1.0f, 0.97f, 0.93f),
                  Smoothstep(0.0f, 0.4f, sunDirection.y)),
        settings.sunColor);
    const float shadow = std::exp(-std::max(settings.cirrusAbsorption, 0.0f) * 0.25f * (cirrus + alto));
    const Color scatter = ColorAdd(
        ColorScale(sunColor, phase * day * shadow * std::max(settings.cirrusIntensity, 0.0f) * 0.9f),
        ColorScale(settings.zenithColor, 0.35f * day + 0.02f));

    const float fog = std::exp(-t / 90000.0f) * Smoothstep(0.0f, 0.12f, direction.y);
    alphaCirrus *= fog;
    alphaAlto *= fog;

    Color result = ColorLerp(skyColor, scatter, alphaCirrus);
    result = ColorLerp(result, ColorScale(scatter, 0.92f), alphaAlto);
    result.a = 1.0f;
    return result;
}

Color StarLayer(const Math::Vector3& direction, const SkySettings& settings) {
    if (!settings.enableStars || settings.starIntensity <= 0.001f || direction.y <= 0.0f) {
        return Color(0.0f, 0.0f, 0.0f, 0.0f);
    }

    const float scale = 620.0f;
    const float star = RandomCell(static_cast<int>(std::floor(direction.x * scale)),
                                  static_cast<int>(std::floor(direction.y * scale)),
                                  static_cast<int>(std::floor(direction.z * scale)));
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

Color SampleSkyAt(const Math::Vector3& direction, const SkySettings& settings,
                  const Math::Vector3& cameraPosition) {
    Math::Vector3 dir = direction.Normalized();
    if (dir.LengthSquared() < 0.5f) {
        dir = Math::Vector3(0.0f, 1.0f, 0.0f);
    }

    Math::Vector3 sun = settings.sunDirection.Normalized();
    if (sun.LengthSquared() < 0.5f) {
        sun = Math::Vector3(0.35f, 0.62f, 0.42f).Normalized();
    }

    Color color = Atmosphere(dir, sun, settings);
    color = CloudLayer(dir, cameraPosition, sun, settings, color);
    color = CirrusLayer(dir, cameraPosition, sun, settings, color);
    color = ColorAdd(color, StarLayer(dir, settings));

    if (dir.y < 0.0f) {
        const float below = Smoothstep(0.0f, 0.85f, -dir.y);
        color = ColorLerp(color, ColorScale(settings.horizonColor, 0.70f), below);
    }

    // Feixe volumetrico LOCALIZADO (mesma ideia do shader da GPU, para
    // a viewport desktop): um cone estreito em volta da direcao do sol,
    // com faixas claras e escuras dentro dele, para dar para diferenciar
    // onde a luz entra e onde fica a sombra — como a luz entrando pela
    // abertura de uma caverna. Fora do cone, zero luz. Antes o envelope
    // radial exp(-angle / (discSize * 12)) ainda valia ~0.4 a 30 graus
    // do sol e o ganho 0.8 * 0.85 lavava o ceu todo.
    // Limitacao honesta: nao ha shadow map nem profundidade da cena
    // neste shader, entao o feixe e direcional no ceu e nao e ocluido
    // por rochas ou objetos da cena.
    if (settings.enableGodRays && settings.godRaysIntensity > 0.001f &&
        dir.y >= -0.05f && sun.y >= -0.05f) {
        const float sunAmount = std::clamp(dir.Dot(sun), 0.0f, 1.0f);
        const float angle = std::acos(sunAmount);
        const float discSize = std::clamp(settings.sunDiscSize, 0.01f, 0.12f);
        const Math::Vector3 up = std::abs(sun.y) < 0.99f
                                     ? Math::Vector3(0.0f, 1.0f, 0.0f)
                                     : Math::Vector3(1.0f, 0.0f, 0.0f);
        const Math::Vector3 axisX = up.Cross(sun).Normalized();
        const Math::Vector3 axisY = sun.Cross(axisX);
        const Math::Vector3 local = dir - sun * sunAmount;
        const float azimuth = std::atan2(local.Dot(axisY), local.Dot(axisX));
        const float a = azimuth / (2.0f * Pi) + 0.5f;
        const float drift = settings.cloudTime * 0.0015f;

        // Cone do feixe: ~0.37 rad (~21 graus). Borda suave, mas a
        // transicao luz -> sombra acontece numa faixa curta.
        const float shaftRadius = discSize * 6.0f + 0.10f;
        const float inShaft = 1.0f - Smoothstep(shaftRadius * 0.55f, shaftRadius, angle);
        const float startFade = Smoothstep(discSize * 0.9f, discSize * 2.2f, angle);
        const float horizonFade = Smoothstep(-0.08f, 0.06f, dir.y);
        const float sunFade = Smoothstep(-0.1f, 0.15f, sun.y);

        // Faixas de luz e sombra dentro do feixe: poucas faixas largas,
        // com contraste forte — escuras perto de zero, claras perto de um.
        const float streaks = Smoothstep(0.30f, 0.75f,
            std::pow(std::max(0.0f, 0.5f + 0.5f * std::sin(
                (a + drift) * 2.0f * Pi * 5.0f)), 2.0f) * 0.65f +
            std::pow(std::max(0.0f, 0.5f + 0.5f * std::sin(
                (a + drift) * 2.0f * Pi * 9.0f + 1.7f)), 2.0f) * 0.35f);
        const float alongFade = std::exp(-angle / (shaftRadius * 1.4f));

        // Poeira no ar dentro do feixe: brilho fino, animado devagar,
        // que so existe onde o feixe existe — fora dele, zero.
        const float dust = std::pow(std::max(0.0f, 0.5f + 0.5f * std::sin(
            (a + settings.cloudTime * 0.004f) * 2.0f * Pi * 23.0f)), 8.0f) * 0.18f;

        // Trava de seguranca: o feixe nunca soma mais que 0.45, nao
        // importa o valor do slider — sem whiteout.
        const float rayMask = std::min(
            (streaks * 0.85f + dust) * inShaft * startFade * horizonFade *
                sunFade * alongFade *
                std::clamp(settings.godRaysIntensity, 0.0f, 2.0f),
            0.45f);
        const Color rayColor = Color(1.0f, 0.72f, 0.42f, 1.0f);
        color = ColorAdd(color, ColorScale(rayColor, rayMask));
    }

    if (settings.enableSunDisc) {
        const float sunAmount = std::clamp(dir.Dot(sun), -1.0f, 1.0f);
        const float angle = std::acos(sunAmount);
        const float discSize = std::clamp(settings.sunDiscSize, 0.01f, 0.12f);
        const float edge = 0.0015f;
        const float disc = 1.0f - Smoothstep(discSize - edge, discSize + edge, angle);
        const float limb = std::clamp(1.0f - angle / discSize, 0.0f, 1.0f);
        // Escurecimento de borda forte o bastante para sobreviver ao
        // tone mapping: antes 0.72 + 0.28 * limb saturava e o disco
        // parecia um circulo chapado.
        const float limbDarkening = 0.30f + 0.70f * std::pow(limb, 0.5f);
        const float corona = std::exp(-std::pow(angle / (discSize * 2.8f), 2.0f));
        const Color core = Color(1.0f, 0.78f, 0.48f, 1.0f);
        const Color solar = ColorScale(core, disc * settings.sunDiscIntensity *
                                             limbDarkening);
        const Color halo = ColorScale(Color(1.0f, 0.55f, 0.28f, 1.0f),
                                      corona * settings.sunGlare * 0.22f);
        color = ColorAdd(ColorAdd(color, solar), halo);
    }
    return color;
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
    return SampleSkyAt(direction, settings, Math::Vector3::Zero);
}

bool SkyRenderer::LutNeedsUpdate(const SkySettings& settings,
                                 const Math::Vector3& cameraPosition) const {
    if (!m_LutValid || m_Lut.empty()) {
        return true;
    }
    if (settings.enableClouds &&
        (cameraPosition - m_LutCameraPosition).LengthSquared() >
            CloudLutCameraMoveThreshold * CloudLutCameraMoveThreshold) {
        return true;
    }
    const bool animatedClouds = settings.enableClouds &&
                                std::abs(settings.cloudSpeed) > 1e-6f;
    const bool animatedStars = settings.enableStars && settings.starIntensity > 0.001f;
    if ((animatedClouds || animatedStars) &&
        std::abs(settings.cloudTime - m_LutTime) > 1.0f) {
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
           !NearlyEqual(settings.sunIntensity, old.sunIntensity) ||
           !SameColor(settings.sunColor, old.sunColor) ||
           !NearlyEqual(settings.exposure, old.exposure) ||
           settings.enableSunDisc != old.enableSunDisc ||
           !NearlyEqual(settings.sunDiscIntensity, old.sunDiscIntensity) ||
           !NearlyEqual(settings.sunDiscSize, old.sunDiscSize) ||
           !NearlyEqual(settings.sunGlare, old.sunGlare) ||
           settings.enableGodRays != old.enableGodRays ||
           !NearlyEqual(settings.godRaysIntensity, old.godRaysIntensity) ||
           !NearlyEqual(settings.ambientIntensity, old.ambientIntensity) ||
           settings.enableClouds != old.enableClouds ||
           !NearlyEqual(settings.cloudCoverage, old.cloudCoverage) ||
           !NearlyEqual(settings.cloudSharpness, old.cloudSharpness) ||
           !NearlyEqual(settings.cloudAltitude, old.cloudAltitude) ||
           !NearlyEqual(settings.cloudScale, old.cloudScale) ||
           !NearlyEqual(settings.cloudSpeed, old.cloudSpeed) ||
           !NearlyEqual(settings.cloudOpacity, old.cloudOpacity) ||
           settings.cloudQuality != old.cloudQuality ||
           !NearlyEqual(settings.cloudWindDirection, old.cloudWindDirection) ||
           !NearlyEqual(settings.cloudThickness, old.cloudThickness) ||
           !NearlyEqual(settings.cloudAbsorption, old.cloudAbsorption) ||
           !NearlyEqual(settings.cloudIntensity, old.cloudIntensity) ||
           settings.enableCirrus != old.enableCirrus ||
           !NearlyEqual(settings.cirrusCoverage, old.cirrusCoverage) ||
           !NearlyEqual(settings.cirrusThickness, old.cirrusThickness) ||
           !NearlyEqual(settings.cirrusAbsorption, old.cirrusAbsorption) ||
           !NearlyEqual(settings.cirrusIntensity, old.cirrusIntensity) ||
           !NearlyEqual(settings.cirrusScale, old.cirrusScale) ||
           !NearlyEqual(settings.cirrusSpeed, old.cirrusSpeed) ||
           settings.enableStars != old.enableStars ||
           !NearlyEqual(settings.starIntensity, old.starIntensity) ||
           !SameColor(settings.zenithColor, old.zenithColor) ||
           !SameColor(settings.horizonColor, old.horizonColor) ||
           !SameColor(settings.groundColor, old.groundColor);
}

void SkyRenderer::UpdateLut(const SkySettings& settings,
                            const Math::Vector3& cameraPosition) const {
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
                SampleSkyAt(direction, settings, cameraPosition);
        }
    }

    m_LutValid = true;
    m_LutTime = settings.cloudTime;
    m_LutSunDirection = settings.sunDirection.Normalized();
    m_LutCameraPosition = cameraPosition;
    m_LutSettings = settings;
}

Color SkyRenderer::Sample(const Math::Vector3& direction, const SkySettings& settings) const {
    return SampleAt(direction, settings, Math::Vector3::Zero);
}

Color SkyRenderer::SampleAt(const Math::Vector3& direction,
                            const SkySettings& settings,
                            const Math::Vector3& cameraPosition) const {
    if (LutNeedsUpdate(settings, cameraPosition)) {
        UpdateLut(settings, cameraPosition);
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

    if (LutNeedsUpdate(settings, camera.position)) {
        UpdateLut(settings, camera.position);
    }

    Math::Vector3 forward = (camera.target - camera.position).Normalized();
    if (forward.LengthSquared() < 0.5f) {
        forward = Math::Vector3(0.0f, 0.0f, -1.0f);
    }
    const Math::Vector3 crossProd = camera.up.Cross(forward);
    Math::Vector3 right;
    if (crossProd.LengthSquared() < 1e-6f) {
        right = Math::Vector3(1.0f, 0.0f, 0.0f);
    } else {
        right = crossProd.Normalized();
    }
    const Math::Vector3 up = forward.Cross(right).Normalized();

    const float tanHalfFov = std::tan(camera.fov * 0.5f);
    const float aspect = camera.aspectRatio > 1e-5f ? camera.aspectRatio : 1.0f;
    const int width = framebuffer.GetWidth();
    const int height = framebuffer.GetHeight();

    for (int y = 0; y < height; ++y) {
        const float ndcY = 1.0f - (static_cast<float>(y) + 0.5f) / static_cast<float>(height) * 2.0f;
        for (int x = 0; x < width; ++x) {
            const float ndcX = (static_cast<float>(x) + 0.5f) / static_cast<float>(width) * 2.0f - 1.0f;
            const Math::Vector3 direction = (forward +
                                             right * (ndcX * tanHalfFov * aspect) +
                                             up * (ndcY * tanHalfFov)).Normalized();
            Color color = SampleAt(direction, settings, camera.position);


            color = TonemapColor(color, settings.exposure, true);
            framebuffer.SetPixelUnchecked(x, y, color.ToRGBA8());
        }
    }
}

} // namespace Sharp::Renderer