#include "Engine/3D/Renderer/Sky.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Sharp::Renderer {

namespace {

constexpr float Pi = 3.14159265358979323846f;
constexpr float TwoPi = 6.28318530717958647692f;
constexpr float HalfPi = 1.57079632679489661923f;

float Mix(float a, float b, float t);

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
    const float twinkle = 0.75f + 0.25f * std::sin(settings.time * 2.1f + star * 120.0f);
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


// ── Nuvens volumetricas (caminho CPU/desktop, mesma ideia do shader
// da GPU: raymarch curto na camada, FBM 3D, luz do sol + borda
// prateada). Roda so na atualizacao da LUT, nao por pixel da tela.
float CloudNoise(const Math::Vector3& p) {
    const int ix = static_cast<int>(std::floor(p.x));
    const int iy = static_cast<int>(std::floor(p.y));
    const int iz = static_cast<int>(std::floor(p.z));
    float fx = p.x - std::floor(p.x);
    float fy = p.y - std::floor(p.y);
    float fz = p.z - std::floor(p.z);
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    fz = fz * fz * (3.0f - 2.0f * fz);
    auto n = [&](int dx, int dy, int dz) {
        return RandomCell(ix + dx, iy + dy, iz + dz);
    };
    return Mix(Mix(Mix(n(0,0,0), n(1,0,0), fx), Mix(n(0,1,0), n(1,1,0), fx), fy),
               Mix(Mix(n(0,0,1), n(1,0,1), fx), Mix(n(0,1,1), n(1,1,1), fx), fy), fz);
}
float CloudFbm(Math::Vector3 p, int octaves = 2) {
    float v = 0.0f, amp = 0.55f, ampSum = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        v += amp * CloudNoise(p);
        ampSum += amp;
        p = p * 2.13f + Math::Vector3(11.7f, 5.3f, 7.9f);
        amp *= 0.5f;
    }
    // Normalizado: qualidade = detalhe, nunca cobertura/densidade.
    return v / std::max(ampSum, 0.001f) * 0.82f;
}
Color CloudLayer(const Math::Vector3& dir, const Math::Vector3& sun,
                 const SkySettings& settings, float& outAlpha) {
    outAlpha = 0.0f;
    if (!settings.enableClouds || dir.y < 0.01f) return Color(0, 0, 0, 0);
    const float windRad = settings.cloudWindDirection * Pi / 180.0f;
    const Math::Vector3 wind(std::cos(windRad), 0.0f, std::sin(windRad));
    // Vento acumulado na CPU: integra velocidade no tempo, entao mudar
    // a velocidade nao teleporta as nuvens (igual ao precompute da GPU).
    static float s_LastTime = -1.0f;
    static Math::Vector3 s_Offset{0.0f, 0.0f, 0.0f};
    if (s_LastTime < 0.0f || settings.time < s_LastTime ||
        settings.time - s_LastTime > 2.0f) {
        s_Offset = wind * (settings.time * 2.2f *
            std::clamp(settings.cloudWindSpeed, 0.0f, 5.0f));
    } else {
        s_Offset = s_Offset + wind * ((settings.time - s_LastTime) * 2.2f *
            std::clamp(settings.cloudWindSpeed, 0.0f, 5.0f));
    }
    s_LastTime = settings.time;
    const Math::Vector3 offset = s_Offset;
    const float evolve = settings.time * 0.015f;
    const Math::Vector3 clusterP = dir * 1.9f +
        Math::Vector3(offset.x * 0.0016f, 0.0f, offset.z * 0.0016f);
    const float islandLo = 0.68f - std::clamp(settings.cloudCoverage, 0.0f, 1.0f) * 0.42f;
    const float clusterMask = Smoothstep(islandLo, islandLo + 0.20f,
        CloudFbm(clusterP) * 0.72f + CloudFbm(clusterP * 2.7f + Math::Vector3(4.3f, 4.3f, 4.3f)) * 0.28f);
    if (clusterMask <= 0.01f) return Color(0, 0, 0, 0);
    // Casca esferica 360 (cupula por direcao), igual ao shader GPU.
    const float t0 = std::max(settings.cloudHeight, 40.0f) * 5.0f;
    const float t1 = t0 + std::max(settings.cloudThickness, 10.0f) * 5.0f;
    const int steps = settings.cloudQuality <= 0 ? 8 : settings.cloudQuality == 1 ? 16 : 28;
    const int octaves = settings.cloudQuality <= 0 ? 2 : settings.cloudQuality == 1 ? 3 : 4;
    const float stepLen = (t1 - t0) / static_cast<float>(steps);
    const float day = Smoothstep(-0.12f, 0.12f, sun.y);
    const float sunset = (1.0f - Smoothstep(0.0f, 0.45f, std::abs(sun.y))) * day;
    const float cosT = std::max(dir.Dot(sun), 0.0f);
    const float silver = std::pow(cosT, 8.0f) * 0.16f + std::pow(cosT, 64.0f) * 0.38f; // rim sutil
    // Densidade numa direcao/altura da cupula. coarse=true: 1 oitava,
    // sem detalhe, limiar conservador (Media/Alta) para pular vazio e
    // amostrar rumo ao sol; na Leve a sonda e a densidade final.
    auto densityAt = [&](const Math::Vector3& sampleDir, float hFrac, bool coarse) {
        Math::Vector3 p = sampleDir * 4.2f;
        p.x += offset.x * 0.004f; p.z += offset.z * 0.004f;
        p.y += evolve * 0.35f;
        const float w = CloudNoise(p * 0.9f + Math::Vector3(0.0f, evolve, 3.7f)) - 0.5f;
        const Math::Vector3 warp(w, w * 0.6f, -w);
        const float warpAmt = 0.65f; // warp baixo: blobs redondos, sem ameba
        const float shape = coarse ? CloudFbm(p * 1.18f + warp * warpAmt, 1)
                                   : CloudFbm(p * 1.18f + warp * warpAmt, octaves);
        float detail = 0.0f;
        if (!coarse && settings.cloudQuality == 1)
            detail = (CloudNoise(p * 4.4f - warp * 2.0f - Math::Vector3(0.0f, evolve * 0.6f, 0.0f)) - 0.5f) * 0.30f;
        else if (!coarse && settings.cloudQuality >= 2)
            detail = (CloudNoise(p * 7.5f - warp * 3.0f - Math::Vector3(0.0f, evolve * 0.6f, 0.0f)) - 0.5f) * 0.42f;
        // Interior opaco: FBM normalizado satura no meio do blob.
        const float puff = Smoothstep(0.32f, 0.82f, Clamp01(shape / 0.82f));
        const float threshold = 0.60f - std::clamp(settings.cloudCoverage, 0.0f, 1.0f) * 0.36f
                              + Smoothstep(0.25f, 1.0f, hFrac) * 0.30f
                              - ((coarse && settings.cloudQuality > 0) ? 0.14f : 0.0f);
        float density = Smoothstep(threshold, threshold + 0.20f, puff + detail * 0.55f);
        density *= clusterMask * Smoothstep(0.0f, 0.07f, hFrac) *
                   (0.35f + 0.65f * (1.0f - Smoothstep(0.42f, 1.0f, hFrac)));
        density = std::pow(density, 0.72f); // interior cheio, nao oco
        return density * std::clamp(settings.cloudDensity, 0.2f, 2.0f);
    };
    // Luz do sol que atravessa a propria nuvem: Media 2 amostras
    // grossas rumo ao sol, Alta 3; Leve aproximacao local barata.
    auto sunReach = [&](float hFrac, float localDensity) {
        if (settings.cloudQuality <= 0)
            return std::exp(-localDensity * 0.85f);
        const int taps = settings.cloudQuality == 1 ? 2 : 3;
        float optical = localDensity * 0.35f;
        float lift = 0.10f;
        for (int k = 0; k < taps; ++k) {
            Math::Vector3 probeDir = dir + sun * lift;
            probeDir = probeDir.Normalized();
            const float probeH = Clamp01(hFrac + lift * 0.55f);
            optical += densityAt(probeDir, probeH, true) * (0.55f + 0.30f * k);
            lift *= 1.9f;
        }
        return std::exp(-optical * 1.15f);
    };
    float transmittance = 1.0f;
    Color scattered(0, 0, 0, 0);
    float weightedDist = 0.0f;
    float marchDist = t0 + 0.5f * stepLen;
    for (int i = 0; i < steps && transmittance > 0.02f && marchDist <= t1; ++i) {
        const float dist = marchDist;
        const float hFrac = Clamp01((dist - t0) / std::max(t1 - t0, 1.0f));
        const float coarseDensity = densityAt(dir, hFrac, true);
        if (coarseDensity <= 0.001f) { // espaco vazio: avanca o dobro
            marchDist += stepLen * 2.0f;
            continue;
        }
        marchDist += stepLen;
        const float density = settings.cloudQuality <= 0 ? coarseDensity
                                                         : densityAt(dir, hFrac, false);
        if (density <= 0.001f) continue;
        const float selfShadow = sunReach(hFrac, density);
        const float heightLight = 0.42f + 0.58f * Smoothstep(0.02f, 0.85f, hFrac);
        Color lit = ColorLerp(ColorLerp(Color(0.16f, 0.19f, 0.28f, 1.0f),
                                        Color(0.52f, 0.60f, 0.74f, 1.0f), day),
                              ColorLerp(Color(0.55f, 0.62f, 0.78f, 1.0f),
                                        Color(1.08f, 1.06f, 1.02f, 1.0f), day),
                              heightLight * (0.45f + 0.55f * selfShadow));
        const Color sunCol = ColorLerp(Color(1.0f, 0.55f, 0.30f, 1.0f),
                                       Color(1.0f, 0.95f, 0.88f, 1.0f),
                                       Smoothstep(-0.05f, 0.35f, sun.y));
        const float core = Smoothstep(0.35f, 1.30f, density);
        lit = ColorLerp(lit, ColorLerp(ColorLerp(Color(0.16f, 0.19f, 0.28f, 1.0f),
            Color(0.52f, 0.60f, 0.74f, 1.0f), day),
            ColorLerp(Color(0.55f, 0.62f, 0.78f, 1.0f), Color(1.08f, 1.06f, 1.02f, 1.0f), day),
            heightLight * 0.72f), core * 0.55f);
        const float thinEdge = Smoothstep(0.03f, 0.12f, density) *
                               (1.0f - Smoothstep(0.22f, 0.50f, density));
        lit = ColorAdd(lit, ColorScale(sunCol, (0.22f * heightLight + thinEdge * silver * 0.55f) * day));
        lit = ColorLerp(lit, ColorScale(ColorLerp(Color(0.38f, 0.30f, 0.48f, 1.0f),
            Color(1.20f, 0.62f, 0.42f, 1.0f), heightLight), 0.45f + 0.55f * selfShadow), sunset * 0.75f);
        const float a = 1.0f - std::exp(-density * stepLen * 0.024f);
        scattered = ColorAdd(scattered, ColorScale(lit, transmittance * a));
        weightedDist += transmittance * a * dist;
        transmittance *= 1.0f - a;
    }
    const float rawAlpha = 1.0f - transmittance;
    outAlpha = rawAlpha * Smoothstep(-0.02f, 0.055f, dir.y);
    if (outAlpha <= 0.001f) return Color(0, 0, 0, 0);
    Color color = ColorScale(scattered, 1.0f / std::max(rawAlpha, 0.001f));
    // Perspectiva aerea: distancia media + horizonte ganham cor do ar.
    const float meanDist = weightedDist / std::max(rawAlpha, 0.001f);
    const float aerial = Clamp01((1.0f - Smoothstep(0.02f, 0.38f, dir.y)) * 0.75f +
                                 Smoothstep(t0 * 0.9f, t1 * 1.6f, meanDist) * 0.35f);
    Color airCol = ColorLerp(Color(0.72f, 0.80f, 0.92f, 1.0f),
                             Color(1.05f, 0.68f, 0.50f, 1.0f), sunset);
    airCol = ColorScale(airCol, Mix(0.12f, 1.0f, day));
    return ColorLerp(color, airCol, aerial * 0.60f);
}

Color SampleSkyAt(const Math::Vector3& direction, const SkySettings& settings) {
    Math::Vector3 dir = direction.Normalized();
    if (dir.LengthSquared() < 0.5f) {
        dir = Math::Vector3(0.0f, 1.0f, 0.0f);
    }

    Math::Vector3 sun = settings.sunDirection.Normalized();
    if (sun.LengthSquared() < 0.5f) {
        sun = Math::Vector3(0.35f, 0.62f, 0.42f).Normalized();
    }

    Color color = Atmosphere(dir, sun, settings);
    color = ColorAdd(color, StarLayer(dir, settings));
    float cloudAlpha = 0.0f;
    const Color cloudColor = CloudLayer(dir, sun, settings, cloudAlpha);
    if (cloudAlpha > 0.001f) {
        color = ColorLerp(color, cloudColor, cloudAlpha);
    }
    const float cloudOcclusion = 1.0f - cloudAlpha * 0.92f;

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
        const float drift = settings.time * 0.0015f;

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
            (a + settings.time * 0.004f) * 2.0f * Pi * 23.0f)), 8.0f) * 0.18f;

        // Trava de seguranca: o feixe nunca soma mais que 0.45, nao
        // importa o valor do slider — sem whiteout.
        const float rayMask = cloudOcclusion * std::min(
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
                                             limbDarkening * cloudOcclusion);
        const Color halo = ColorScale(Color(1.0f, 0.55f, 0.28f, 1.0f),
                                      corona * settings.sunGlare * 0.22f * cloudOcclusion);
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
    return SampleSkyAt(direction, settings);
}

bool SkyRenderer::LutNeedsUpdate(const SkySettings& settings) const {
    if (!m_LutValid || m_Lut.empty()) {
        return true;
    }
    const bool animatedStars = settings.enableStars && settings.starIntensity > 0.001f;
    const bool animatedGodRays =
        settings.enableGodRays && settings.godRaysIntensity > 0.001f;
    const bool animatedClouds = settings.enableClouds && settings.cloudCoverage > 0.001f;
    if (animatedClouds && std::abs(settings.time - m_LutTime) > 0.5f) {
        return true;
    }
    if ((animatedStars || animatedGodRays) &&
        std::abs(settings.time - m_LutTime) > 1.0f) {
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
           settings.enableStars != old.enableStars ||
           !NearlyEqual(settings.starIntensity, old.starIntensity) ||
           !SameColor(settings.zenithColor, old.zenithColor) ||
           !SameColor(settings.horizonColor, old.horizonColor) ||
           !SameColor(settings.groundColor, old.groundColor) ||
           settings.enableClouds != old.enableClouds ||
           !NearlyEqual(settings.cloudCoverage, old.cloudCoverage) ||
           !NearlyEqual(settings.cloudDensity, old.cloudDensity) ||
           !NearlyEqual(settings.cloudWindDirection, old.cloudWindDirection) ||
           !NearlyEqual(settings.cloudWindSpeed, old.cloudWindSpeed) ||
           !NearlyEqual(settings.cloudHeight, old.cloudHeight) ||
           !NearlyEqual(settings.cloudThickness, old.cloudThickness) ||
           settings.cloudQuality != old.cloudQuality;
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
                SampleSkyAt(direction, settings);
        }
    }

    m_LutValid = true;
    m_LutTime = settings.time;
    m_LutSunDirection = settings.sunDirection.Normalized();
    m_LutSettings = settings;
}

Color SkyRenderer::Sample(const Math::Vector3& direction, const SkySettings& settings) const {
    return SampleAt(direction, settings);
}

Color SkyRenderer::SampleAt(const Math::Vector3& direction,
                            const SkySettings& settings) const {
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
            Color color = SampleAt(direction, settings);


            color = TonemapColor(color, settings.exposure, true);
            framebuffer.SetPixelUnchecked(x, y, color.ToRGBA8());
        }
    }
}

} // namespace Sharp::Renderer