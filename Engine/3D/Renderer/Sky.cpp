#include "Engine/3D/Renderer/Sky.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Sharp::Renderer {

namespace {

constexpr float Pi = 3.14159265358979323846f;
constexpr float TwoPi = 6.28318530717958647692f;
constexpr float HalfPi = 1.57079632679489661923f;
constexpr float CloudLutCameraMoveThreshold = 8.0f;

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

float CloudDensity(const Math::Vector3& p, float height, float coverage,
                   float edgeWidth, CloudQuality quality, float detailFade = 1.0f) {
    if (height <= 0.0f || height >= 1.0f || coverage <= 0.0f) return 0.0f;

    const float weather = Perlin3D({p.x * 0.31f, 0.19f, p.z * 0.31f}) * 0.65f +
                          Perlin3D({p.x * 0.67f + 9.0f, 0.37f,
                                    p.z * 0.67f - 13.0f}) * 0.35f;
    const float regionalCoverage = Clamp01(coverage * Mix(0.48f, 1.68f, weather));
    if (regionalCoverage <= 0.025f) return 0.0f;

    const float warp = Perlin3D({p.x * 0.12f + 17.0f, 0.29f,
                                 p.z * 0.12f - 11.0f}) - 0.5f;
    const Math::Vector3 warped(
        p.x + warp * 0.68f, p.y,
        p.z - warp * 0.68f);

    const Math::Vector3 cellPosition(warped.x * 0.58f, warped.y * 0.92f,
                                     warped.z * 0.58f);
    const float lobes = 1.0f - Smoothstep(0.48f, 1.08f, Worley3D(cellPosition));
    const float broad = Perlin3D({warped.x * 0.26f, warped.y * 0.48f,
                                  warped.z * 0.26f}) * 0.56f +
                        Perlin3D({warped.x * 0.92f, warped.y * 1.55f,
                                  warped.z * 0.92f}) * 0.30f +
                        Perlin3D({warped.x * 2.2f, warped.y * 3.1f,
                                  warped.z * 2.2f}) * 0.14f;
    const     float shape = lobes * 0.58f + broad * 0.32f +
                        (weather - 0.5f) * 0.10f;

    const float threshold = Mix(1.08f, 0.55f, regionalCoverage) +
                            Smoothstep(0.48f, 0.96f, height) * 0.025f;
    const float top = Mix(0.58f, 0.99f,
                          Clamp01(weather * 0.30f + broad * 0.25f + lobes * 0.45f));
    const float base = Smoothstep(0.035f, 0.12f, height);
    const float profile = base *
                          (1.0f - Smoothstep(top - 0.08f, top + 0.015f, height));

    float body = Smoothstep(threshold, threshold + edgeWidth, shape);
    if (detailFade > 0.01f && body > 0.0f && body < 0.95f) {
        const float detailScale = quality == CloudQuality::High ? 10.5f :
            (quality == CloudQuality::Low ? 6.0f : 8.0f);
        const float detailAmount = quality == CloudQuality::Low ? 0.045f :
            (quality == CloudQuality::High ? 0.14f : 0.095f);
        const float erosionStrength = Mix(0.35f, 1.65f, height);
        float detail = Perlin3D(warped * detailScale);
        if (quality == CloudQuality::High && detailFade > 0.45f) {
            detail = detail * 0.72f +
                (1.0f - Clamp01(Worley3D(warped * (detailScale * 0.68f)))) * 0.28f;
        }
        const float erosion = std::max(0.0f, 0.5f - detail) * detailAmount * detailFade *
                              (1.0f - body) * erosionStrength;
        body = Smoothstep(threshold, threshold + edgeWidth, shape - erosion);
    }
    return body * profile;
}

int CloudMarchSteps(CloudQuality quality) {
    switch (quality) {
    case CloudQuality::Low: return 6;
    case CloudQuality::High: return 13;
    case CloudQuality::Balanced:
    default: return 9;
    }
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
    const Color sunColor = ColorLerp(Color(1.0f, 0.42f, 0.24f, 1.0f),
                                    Color(1.0f, 0.94f, 0.84f, 1.0f),
                                    Smoothstep(-0.15f, 0.32f, sunDirection.y));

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
    if (!settings.enableClouds || direction.y <= 0.02f) {
        return skyColor;
    }

    const int steps = CloudMarchSteps(settings.cloudQuality);
    // Cumulus cells about 400-900 m wide so many separate clouds fill the sky.
    const float scale = std::max(settings.cloudScale, 1e-6f) * 2.6f;
    const float cloudiness = Clamp01(settings.cloudCoverage);
    const float sharpness = std::clamp(settings.cloudSharpness, 0.1f, 4.0f);
    const float edgeWidth = 0.13f / sharpness;
    const float wind = settings.cloudTime * settings.cloudSpeed;
    const Math::Vector3 windDirection = WindVector(settings.cloudWindDirection);
    // The layer depth is scaled by the user facing thickness setting.
    const float thicknessScale = std::max(settings.cloudThickness, 0.05f);
    const float absorption = std::max(settings.cloudAbsorption, 0.0f);
    const float intensity = std::max(settings.cloudIntensity, 0.0f);
    const float sunDot = std::max(0.0f, direction.Dot(sunDirection));
    Color radiance(0.0f, 0.0f, 0.0f, 0.0f);
    float transmittance = 1.0f;

    for (int layer = 0; layer < 2 && transmittance > 0.025f; ++layer) {
        const float altitude = settings.cloudAltitude + (layer == 0 ? 0.0f : 1900.0f * thicknessScale);
        const float thickness = (layer == 0 ? 1050.0f : 1450.0f) * thicknessScale;
        const float layerScale = layer == 0 ? 1.0f : 0.68f;
        const float densityWeight = layer == 0 ? 1.0f : 0.58f;
        const float layerTop = altitude + thickness;
        if (cameraPosition.y >= layerTop) continue;
        const float startHeight = std::clamp(
            (std::max(altitude, cameraPosition.y) - altitude) / thickness, 0.0f, 1.0f);
        const float segmentLength = thickness * (1.0f - startHeight) /
                                    (static_cast<float>(steps) * direction.y);
        const float opticalStep = segmentLength / 900.0f * densityWeight;

        // The sample walks the ray; the horizontal advance per step is soft
        // limited so the steps stay correlated at grazing angles.  Without the
        // limit the layer tears into sheets near the horizon.
        const float startRayDistance =
            (altitude + startHeight * thickness - cameraPosition.y) / direction.y;
        float sampleX = cameraPosition.x + direction.x * startRayDistance;
        float sampleZ = cameraPosition.z + direction.z * startRayDistance;

        for (int step = 0; step < steps && transmittance > 0.025f; ++step) {
            // The height is never jittered per pixel: moving the sample height
            // moves the horizontal position by kilometres at grazing angles,
            // which shows up as vertical streaks.
            const float height = startHeight + (1.0f - startHeight) *
                (static_cast<float>(step) + 0.35f) / static_cast<float>(steps);
            const float rayDistance =
                (altitude + height * thickness - cameraPosition.y) / direction.y;
            const float layerOffset = static_cast<float>(layer) * 37.43f;

            float stepX = (cameraPosition.x + direction.x * rayDistance) - sampleX;
            float stepZ = (cameraPosition.z + direction.z * rayDistance) - sampleZ;
            const float stepCells = std::sqrt(stepX * stepX + stepZ * stepZ) * scale;
            const float limiter = 0.45f / (0.45f + stepCells);
            sampleX += stepX * limiter;
            sampleZ += stepZ * limiter;

            const Math::Vector3 worldPosition(sampleX, altitude + height * thickness, sampleZ);
            const Math::Vector3 position(
                (worldPosition.x * scale + wind * windDirection.x *
                 (layer == 0 ? 1.0f : 0.48f) +
                 layerOffset) * layerScale,
                (height * 0.72f + layerOffset * 0.113f) * layerScale,
                (worldPosition.z * scale + wind * windDirection.z *
                 (layer == 0 ? 1.0f : 0.48f) - layerOffset * 0.71f) * layerScale);
            const float localCoverage = cloudiness * (layer == 0 ? 1.0f : 0.64f);
            const float detailFade = 1.0f - Smoothstep(10000.0f, 30000.0f, rayDistance);
            const float occupancy = CloudDensity(position, height, localCoverage,
                                                  edgeWidth, settings.cloudQuality, detailFade);
            if (occupancy <= 1e-4f) continue;
            const float alpha = 1.0f - std::exp(-occupancy * opticalStep * 5.0f * absorption);
            const int shadowSamples = sunDirection.y <= 0.0f ? 0 :
                (settings.cloudQuality == CloudQuality::Low ? 1 :
                 (settings.cloudQuality == CloudQuality::High ? 3 : 2));
            float shadowDensity = 0.0f;
            for (int shadowStep = 0; shadowStep < shadowSamples; ++shadowStep) {
                const float sampleIndex = static_cast<float>(shadowStep + 1);
                const float lightDistance = 180.0f * sampleIndex * (sampleIndex + 1.0f) * 0.5f;
                const Math::Vector3 lightStep(
                    sunDirection.x * scale,
                    sunDirection.y * 0.65f / thickness,
                    sunDirection.z * scale);
                const Math::Vector3 shadowPosition =
                    position + lightStep * (layerScale * lightDistance);
                const float shadowHeight = height +
                    sunDirection.y * lightDistance / thickness;
                const float weight = 1.0f / (1.0f + 0.55f * static_cast<float>(shadowStep));
                shadowDensity += CloudDensity(shadowPosition, shadowHeight, localCoverage,
                                               edgeWidth, CloudQuality::Low, 0.0f) * weight;
            }
            const float sunlight = std::exp(-shadowDensity * 0.95f);
            const float edgeRim = 4.0f * occupancy * (1.0f - occupancy);
            const float silver = std::pow(sunDot, 8.0f) * edgeRim * sunlight * 1.05f;
            const float day = Smoothstep(-0.12f, 0.25f, sunDirection.y);
            const Color ambient = ColorLerp(Color(0.05f, 0.06f, 0.095f), Color(0.66f, 0.71f, 0.80f), day);
            const Color skyBounce = ColorScale(Color(0.40f, 0.52f, 0.72f), 0.11f * day);
            const Color warmLight = ColorLerp(Color(1.0f, 0.58f, 0.32f), Color(1.0f, 0.97f, 0.91f),
                Smoothstep(0.0f, 0.5f, sunDirection.y));
            const float underside = 1.0f - Smoothstep(0.06f, 0.58f, height);
            const float upperIllumination = Smoothstep(0.12f, 0.82f, height) *
                                            (0.55f + 0.45f * day);
            const float scatteringPhase = 0.35f + 0.65f * std::pow(sunDot, 4.0f);
            const Color shaded = ColorAdd(
                ColorScale(ambient, (0.62f + height * 0.45f) *
                                    (1.0f - underside * 0.28f)),
                skyBounce);
            const Color cloudColor = ColorAdd(shaded,
                ColorScale(warmLight, (sunlight * (0.45f + 0.75f * upperIllumination) *
                    scatteringPhase + silver) * day * intensity *
                    std::clamp(settings.sunIntensity / 3.0f, 0.0f, 2.0f)));

            const float distanceFade = 1.0f - Smoothstep(25000.0f, 70000.0f, rayDistance);
            const float coverage = alpha * Clamp01(settings.cloudOpacity) * distanceFade;
            const float covered = coverage * transmittance;
            const float aerialFade = Smoothstep(9000.0f, 48000.0f, rayDistance);
            const Color distantCloud = ColorLerp(cloudColor, skyColor,
                aerialFade * (0.22f + 0.30f * (1.0f - direction.y)));
            radiance = ColorAdd(radiance, ColorScale(distantCloud, covered));
            transmittance *= 1.0f - coverage;
        }
    }
    Color result = ColorAdd(ColorScale(skyColor, transmittance), radiance);
    result.a = 1.0f;
    return result;
}

// Cirrus veil, ported from the Sky3D plugin: a thin high layer projected on
// the view direction, sampled twice with different phases and scales so the
// veil has depth instead of reading as a flat sheet.
Color CirrusLayer(const Math::Vector3& direction,
                  const Math::Vector3& cameraPosition,
                  const Math::Vector3& sunDirection,
                  const SkySettings& settings,
                  const Color& skyColor) {
    (void)cameraPosition;
    if (!settings.enableCirrus || direction.y <= 0.02f) {
        return skyColor;
    }

    // Project the view ray onto a plane at infinity (Sky3D: pos.xz / pos.y).
    // The projection blows up towards the horizon; capping it keeps the veil
    // from aliasing into noise, and the fade below hides the cap.
    const float invHeight = std::min(1.0f / direction.y, 8.0f);
    const float scale = settings.cirrusScale;
    const float projectedX = direction.x * invHeight * scale;
    const float projectedZ = direction.z * invHeight * scale;

    // The veil drifts slower than the cumulus, which is what makes it read as
    // a much higher layer.
    const Math::Vector3 wind = WindVector(settings.cloudWindDirection);
    const float driftAmount = settings.cloudTime * settings.cloudSpeed * settings.cirrusSpeed;
    const float driftX = wind.x * driftAmount;
    const float driftZ = wind.z * driftAmount;

    const float first = Perlin3D({projectedX + driftX, 0.37f, projectedZ + driftZ});
    const float second = Perlin3D({projectedX * 2.13f + driftX * 1.7f + 11.3f, 0.71f,
                                   projectedZ * 2.13f + driftZ * 1.7f - 7.1f});
    const float noiseValue = (first + second) * 0.5f;

    // Sky3D: density = noise - (1 - coverage).
    const float density = Clamp01(noiseValue - (1.0f - Clamp01(settings.cirrusCoverage)));
    if (density <= 0.001f) {
        return skyColor;
    }

    const float shadow = std::exp(-std::max(settings.cirrusAbsorption, 0.0f) * density);
    float alpha = Clamp01(density * settings.cirrusThickness);

    const float day = Smoothstep(-0.12f, 0.25f, sunDirection.y);
    const Color tint = ColorLerp(Color(0.46f, 0.50f, 0.62f), Color(1.0f, 0.98f, 0.95f), day);
    const Color veil = ColorScale(tint, density * shadow * std::max(settings.cirrusIntensity, 0.0f));

    // Part of the sky keeps shining through the veil.  The veil fades out
    // towards the horizon, where the projection is compressed.
    alpha *= Smoothstep(0.02f, 0.16f, direction.y);
    Color result = ColorLerp(skyColor, ColorAdd(veil, ColorScale(skyColor, 0.5f)), alpha);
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
        const float below = Smoothstep(0.0f, 0.035f, -dir.y);
        color = ColorLerp(color, settings.groundColor, below);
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
           !NearlyEqual(settings.exposure, old.exposure) ||
           settings.enableSunDisc != old.enableSunDisc ||
           !NearlyEqual(settings.sunDiscIntensity, old.sunDiscIntensity) ||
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
            Color color = SampleAt(direction, settings, camera.position);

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