#include "Engine/3D/Renderer/GPURenderer3D.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

#if defined(ANDROID) || defined(__ANDROID__) || defined(SHARP_HAS_GLES3)
#define SHARP_GPU_RENDERER_AVAILABLE 1
#include <GLES3/gl3.h>
#include <android/log.h>
#include <cstddef>
#include <unordered_map>
#else
#define SHARP_GPU_RENDERER_AVAILABLE 0
#endif

#if SHARP_GPU_RENDERER_AVAILABLE
#define LOG_TAG "GPURenderer3D"
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN,  LOG_TAG, __VA_ARGS__)
#endif

namespace Sharp::Renderer {

#if !SHARP_GPU_RENDERER_AVAILABLE

GPURenderer3D::GPURenderer3D() = default;
GPURenderer3D::~GPURenderer3D() = default;
bool GPURenderer3D::Begin(int, int) { return false; }
void GPURenderer3D::End() {}
void GPURenderer3D::Clear(const Color&) {}
void GPURenderer3D::SetLightDirection(const Math::Vector3& direction) noexcept {
    const float length = direction.Length();
    m_LightDirection = length > 1e-6f ? direction / length : Math::Vector3(0.0f, -1.0f, 0.0f);
}
void GPURenderer3D::SetAmbientIntensity(float value) noexcept {
    if (std::isfinite(value)) m_AmbientIntensity = std::clamp(value, 0.0f, 1.0f);
}
void GPURenderer3D::SetDiffuseStrength(float value) noexcept {
    if (std::isfinite(value)) m_DiffuseStrength = std::clamp(value, 0.0f, 1.0f);
}
void GPURenderer3D::SetSpecularStrength(float value) noexcept {
    if (std::isfinite(value)) m_SpecularStrength = std::clamp(value, 0.0f, 1.0f);
}
void GPURenderer3D::SetShininess(float value) noexcept {
    if (std::isfinite(value)) m_Shininess = std::clamp(value, 1.0f, 256.0f);
}
void GPURenderer3D::SetFogRange(float start, float end) noexcept {
    if (std::isfinite(start)) m_Fog.start = std::max(0.0f, start);
    if (std::isfinite(end)) m_Fog.end = std::max(m_Fog.start + 0.01f, end);
}
void GPURenderer3D::SetExposure(float value) noexcept {
    if (std::isfinite(value)) m_Exposure = std::clamp(value, 0.01f, 16.0f);
}
void GPURenderer3D::SetGamma(float value) noexcept {
    if (std::isfinite(value)) m_Gamma = std::clamp(value, 1.0f, 3.0f);
}
void GPURenderer3D::SetSky(const SkySettings& settings) {
    m_SkySettings = settings;
    m_SkyEnabled = true;
}
void GPURenderer3D::DrawSky(const Camera3D&) {}
void GPURenderer3D::DrawMesh(const Geometry::Mesh3D&, const Math::Matrix4x4&,
                             const Camera3D&, const Color&) {}
void GPURenderer3D::DrawMesh(const Geometry::Mesh3D&, const Math::Transform3D&,
                             const Camera3D&, const Color&) {}
void GPURenderer3D::DrawMesh(const Geometry::Mesh3D&, const Math::Matrix4x4&,
                             const Camera3D&, const Material3D&) {}
void GPURenderer3D::DrawMesh(const Geometry::Mesh3D&, const Math::Transform3D&,
                             const Camera3D&, const Material3D&) {}
void GPURenderer3D::DrawWater(const Math::Vector3&, float, float, const Color&,
                              float, float, float, const Camera3D&) {}
void GPURenderer3D::DrawWater(const Math::Vector3&, float, float, const Color&, const Color&,
                              float, float, float, float, float, float, const Camera3D&) {}
void GPURenderer3D::DrawWater(const Math::Vector3&, float, float, const Color&, const Color&,
                              float, float, float, float, float,
                              const Math::Vector3&, float, float, const Camera3D&) {}
void GPURenderer3D::AddWaterRipple(const Math::Vector3&, float, float) noexcept {}
void GPURenderer3D::ClearWaterRipples() noexcept {}
void GPURenderer3D::DrawShadow(const Geometry::Mesh3D&, const Math::Matrix4x4&,
                               const Camera3D&, float, float) {}
void GPURenderer3D::DrawGrid(const Camera3D&, float, const Color&) {}
void GPURenderer3D::DrawLine3D(const Math::Vector3&, const Math::Vector3&,
                               const Camera3D&, const Color&) {}

#else

// ============================================================
//  GLSL Shaders (OpenGL ES 3.0)
// ============================================================

// ── Mesh vertex shader ───────────────────────────────────────
static const char* kMeshVert = R"GLSL(#version 300 es
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;
layout(location = 3) in vec4 aColor;

uniform mat4 uMVP;
uniform mat4 uVP;
uniform mat4 uModel;
uniform mat4 uNormalMat;
uniform vec3 uLightDir;
uniform highp int uShadowPass;
uniform float uShadowPlane;

out vec3 vWorldPos;
out vec3 vNormal;
out vec4 vColor;

void main() {
    vec4 worldPos = uModel * vec4(aPosition, 1.0);
    vNormal   = normalize(mat3(uNormalMat) * aNormal);
    vColor    = aColor;
    if (uShadowPass != 0 && abs(uLightDir.y) > 0.0001) {
        float distanceToPlane = (uShadowPlane - worldPos.y) / uLightDir.y;
        if (distanceToPlane > 0.0) {
            worldPos.xyz += uLightDir * distanceToPlane;
        }
        worldPos.y = uShadowPlane + 0.003;
        vWorldPos = worldPos.xyz;
        gl_Position = uVP * worldPos;
    } else {
        vWorldPos = worldPos.xyz;
        gl_Position = uMVP * vec4(aPosition, 1.0);
    }
}
)GLSL";

// ── Mesh fragment shader (Blinn-Phong + PBR lite) ────────────
static const char* kMeshFrag = R"GLSL(#version 300 es
precision highp float;

in vec3 vWorldPos;
in vec3 vNormal;
in vec4 vColor;

uniform vec4  uAlbedo;
uniform float uMetallic;
uniform float uRoughness;
uniform float uSpecular;
uniform float uEmissive;

uniform vec3  uLightDir;
uniform vec3  uLightColor;
uniform vec3  uCameraPos;
uniform float uAmbient;
uniform float uDiffuse;
uniform float uSpecStr;
uniform float uShininess;

uniform int   uFogEnabled;
uniform vec3  uFogColor;
uniform float uFogStart;
uniform float uFogEnd;
uniform float uFogDensity;

uniform int   uToneMapping;
uniform float uExposure;
uniform int   uGammaEnabled;
uniform float uGamma;
uniform highp int uShadowPass;
uniform float uShadowOpacity;
uniform vec2 uShadowCenter;
uniform float uShadowExtent;

out vec4 fragColor;

// ACES filmic tone map
float aces(float x) {
    x = max(0.0, x);
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main() {
    if (uShadowPass != 0) {
        float distanceToCenter = uShadowExtent > 0.001
            ? length((vWorldPos.xz - uShadowCenter) / uShadowExtent)
            : 0.0;
        float penumbra = 1.0 - smoothstep(0.18, 1.0, distanceToCenter);
        float contact = 1.0 - smoothstep(0.0, 0.34, abs(distanceToCenter - 0.18));
        float shadowAlpha = uShadowOpacity *
            clamp(penumbra * 0.82 + contact * 0.18, 0.0, 1.0);
        fragColor = vec4(vec3(0.035, 0.045, 0.055), shadowAlpha);
        return;
    }

    vec3 N = normalize(vNormal);
    vec3 L = normalize(-uLightDir);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 H = normalize(L + V);

    vec4 base = vColor * uAlbedo;

    float nDotL = max(dot(N, L), 0.0);
    float nDotV = max(dot(N, V), 0.001);
    float nDotH = max(dot(N, H), 0.0);
    float vDotH = max(dot(V, H), 0.0);
    float roughness = clamp(uRoughness, 0.04, 1.0);
    float metallic = clamp(uMetallic, 0.0, 1.0);

    // GGX normal distribution with Schlick-Smith visibility.
    float alpha = roughness * roughness;
    float alphaSquared = alpha * alpha;
    float distributionDenominator = nDotH * nDotH * (alphaSquared - 1.0) + 1.0;
    float distribution = alphaSquared /
        max(3.14159265 * distributionDenominator * distributionDenominator, 0.001);
    float geometryK = (roughness + 1.0) * (roughness + 1.0) * 0.125;
    float geometryV = nDotV / (nDotV * (1.0 - geometryK) + geometryK);
    float geometryL = nDotL / (nDotL * (1.0 - geometryK) + geometryK);
    float geometry = geometryV * geometryL;

    vec3 f0 = mix(vec3(0.04 * clamp(uSpecular, 0.0, 1.0)), base.rgb, metallic);
    vec3 fresnel = f0 + (1.0 - f0) * pow(1.0 - vDotH, 5.0);
    vec3 specular = distribution * geometry * fresnel /
        max(4.0 * nDotV * max(nDotL, 0.001), 0.001);
    vec3 diffuse = (1.0 - fresnel) * (1.0 - metallic) * base.rgb / 3.14159265;

    float hemiWeight = smoothstep(-1.0, 1.0, N.y);
    vec3 skyAmbient = vec3(0.72, 0.82, 1.0);
    vec3 groundAmbient = vec3(0.10, 0.09, 0.07);
    vec3 hemisphere = mix(groundAmbient, skyAmbient, hemiWeight);
    vec3 ambient = base.rgb * uAmbient * hemisphere * 1.22;
    vec3 direct = (diffuse + specular * uSpecStr) *
                  nDotL * uDiffuse * uLightColor;
    vec3 rim = base.rgb * pow(1.0 - nDotV, 3.0) *
               hemisphere * uAmbient * 0.18;
    vec3 lit = ambient + direct + rim + base.rgb * uEmissive;

    // Fog
    if (uFogEnabled != 0) {
        float dist = length(uCameraPos - vWorldPos);
        float fog = 1.0 - exp(-uFogDensity * max(0.0, dist - uFogStart));
        fog = clamp(fog, 0.0, 1.0);
        lit = mix(lit, uFogColor, fog);
    }

    // Tone mapping / gamma
    if (uToneMapping != 0) {
        lit = vec3(aces(lit.r * uExposure),
                   aces(lit.g * uExposure),
                   aces(lit.b * uExposure));
    } else if (uGammaEnabled != 0) {
        float inv = 1.0 / uGamma;
        lit = pow(max(lit, vec3(0.0)), vec3(inv));
    }

    fragColor = vec4(clamp(lit, 0.0, 1.0), base.a);
}
)GLSL";

// ── Grid / line vertex shader ────────────────────────────────
static const char* kGridVert = R"GLSL(#version 300 es
layout(location = 0) in vec3 aPosition;
uniform mat4 uVP;
out vec3 vWorldPos;
void main() {
    vWorldPos = aPosition;
    gl_Position = uVP * vec4(aPosition, 1.0);
}
)GLSL";

// ── Grid / line fragment shader ──────────────────────────────
static const char* kGridFrag = R"GLSL(#version 300 es
precision highp float;
in vec3 vWorldPos;
uniform vec4 uColor;
uniform vec3 uCameraPos;
uniform float uFadeStart;
uniform float uFadeEnd;
out vec4 fragColor;
void main() {
    float alpha = uColor.a;
    if (uFadeEnd > uFadeStart) {
        float horizontalDistance = length(vWorldPos.xz - uCameraPos.xz);
        if (horizontalDistance >= uFadeEnd) discard;
        alpha *= 1.0 - smoothstep(uFadeStart, uFadeEnd, horizontalDistance);
    }
    fragColor = vec4(uColor.rgb, alpha);
}
)GLSL";

// ── Sky vertex shader (fullscreen triangle trick) ────────────
static const char* kSkyVert = R"GLSL(#version 300 es
layout(location = 0) in vec2 aPos;
out vec2 vUV;
void main() {
    vUV = aPos * 0.5 + 0.5;
    gl_Position = vec4(aPos, 0.999, 1.0);
}
)GLSL";

// ── Sky fragment shader ──────────────────────────────────────
static const char* kSkyFrag = R"GLSL(#version 300 es
precision highp float;
in vec2 vUV;

uniform mat4 uInvVP;
uniform vec3 uSkyTop;
uniform vec3 uSkyHorizon;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform float uSunSize;
uniform int uSunEnabled;
uniform float uSunIntensity;
uniform float uSunDiscIntensity;
uniform float uSunGlare;
uniform int uGodRaysEnabled;
uniform float uGodRaysIntensity;
uniform float uRayleigh;
uniform float uExposure;
uniform int uStarsEnabled;
uniform float uStarIntensity;

out vec4 fragColor;

float hash31(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

void main() {
    vec4 ndcNear = vec4(vUV * 2.0 - 1.0, -1.0, 1.0);
    vec4 ndcFar  = vec4(vUV * 2.0 - 1.0,  1.0, 1.0);
    vec4 worldNear = uInvVP * ndcNear;
    vec4 worldFar  = uInvVP * ndcFar;
    worldNear /= worldNear.w;
    worldFar  /= worldFar.w;
    vec3 rayDir = normalize(worldFar.xyz - worldNear.xyz);

    float t = clamp(rayDir.y, -1.0, 1.0);
    vec3 sky;
    if (t >= 0.0) {
        sky = mix(uSkyHorizon, uSkyTop, sqrt(t));
    } else {
        sky = mix(uSkyHorizon, uSkyHorizon * 0.70, smoothstep(0.0, 0.85, -t));
    }

    vec3 sunDirection = length(uSunDir) > 0.0001 ? normalize(uSunDir) : vec3(0.35, 0.62, 0.42);
    float sunDot = max(dot(rayDir, sunDirection), 0.0);
    float rayleighPhase = 0.75 * (1.0 + sunDot * sunDot);
    sky += vec3(0.35, 0.60, 1.0) * rayleighPhase * uRayleigh * uSunIntensity * 0.04;

    if (uStarsEnabled != 0 && uStarIntensity > 0.001 && rayDir.y > 0.0) {
        vec3 starCell = floor(rayDir * 550.0);
        float starVal = hash31(starCell);
        float starLight = smoothstep(0.9985, 0.9998, starVal) * uStarIntensity * smoothstep(0.0, 0.25, rayDir.y);
        sky += vec3(0.8, 0.9, 1.0) * starLight;
    }

    float sunAngleDot = clamp(dot(rayDir, sunDirection), -1.0, 1.0);
    float angle = acos(sunAngleDot);
    float edge = max(fwidth(angle), 0.0006);
    float sun = 1.0 - smoothstep(uSunSize - edge, uSunSize + edge, angle);
    float limb = clamp(1.0 - angle / max(uSunSize, 0.001), 0.0, 1.0);
    float limbDarkening = 0.72 + 0.28 * pow(limb, 0.36);
    float corona = exp(-pow(angle / max(uSunSize * 2.8, 0.001), 2.0));
    float glow = corona * uSunGlare * 0.16;
    sky += uSunColor * glow;

    if (uGodRaysEnabled != 0 && rayDir.y >= -0.05 && sunDirection.y >= -0.05) {
        float radialEnvelope = exp(-angle / max(uSunSize * 8.0, 0.001));
        float radialFade = smoothstep(uSunSize * 1.05, uSunSize * 4.5, angle);
        float sectorPattern = pow(max(
            0.5 + 0.5 * sin((rayDir.x - rayDir.z * 0.37) * 21.0 + angle * 13.0),
            0.0), 8.0);
        float rays = radialEnvelope * radialFade * sectorPattern *
                     uGodRaysIntensity * smoothstep(-0.05, 0.25, sunDirection.y);
        sky += vec3(1.0, 0.72, 0.42) * rays * 0.22;
    }

    vec3 discColor = vec3(1.0, 0.78, 0.48) * max(uSunDiscIntensity, 0.0) * limbDarkening;
    sky = mix(sky, discColor, sun * float(uSunEnabled));

    sky = max(sky * max(uExposure, 0.0), vec3(0.0));
    sky = clamp((sky * (2.51 * sky + 0.03)) / (sky * (2.43 * sky + 0.59) + 0.14), vec3(0.0), vec3(1.0));
    sky = pow(sky, vec3(1.0 / 2.2));

    fragColor = vec4(sky, 1.0);
}
)GLSL";

static const char* kWaterVert = R"GLSL(#version 300 es
precision highp float;
layout(location = 0) in vec2 aPosition;
uniform mat4 uVP;
uniform vec3 uPosition;
uniform vec2 uSize;
uniform float uWaveSpeed;
uniform float uWaveHeight;
uniform float uWaveScale;
uniform float uChoppiness;
uniform float uTime;
uniform vec2 uFlow;
out vec3 vWorldPos;
out vec2 vPlaneUv;
out float vCrest;
void main() {
    const vec2 d1 = vec2(0.9724, 0.2334);
    const vec2 d2 = vec2(-0.3560, 0.9345);
    const vec2 d3 = vec2(0.7220, 0.6919);
    vec2 p = aPosition * uSize;
    p += uFlow * uTime * 0.018;
    float k1 = 0.72 * uWaveScale;
    float k2 = 1.13 * uWaveScale;
    float k3 = 1.74 * uWaveScale;
    float a1 = uWaveHeight * 0.52;
    float a2 = uWaveHeight * 0.30;
    float a3 = uWaveHeight * 0.18;
    float phase1 = dot(p, d1) * k1 + uTime * uWaveSpeed;
    float phase2 = dot(p, d2) * k2 - uTime * uWaveSpeed * 0.73;
    float phase3 = dot(p, d3) * k3 + uTime * uWaveSpeed * 0.46;
    float s1 = sin(phase1), c1 = cos(phase1);
    float s2 = sin(phase2), c2 = cos(phase2);
    float s3 = sin(phase3), c3 = cos(phase3);
    float y = a1 * s1 + a2 * s2 + a3 * s3;
    float horizontal = clamp(uChoppiness, 0.0, 1.0) * uWaveHeight;
    vec2 displacement = horizontal * (0.13 * c1 * d1 + 0.08 * c2 * d2 + 0.04 * c3 * d3);
    vec3 worldPos = uPosition + vec3(p.x + displacement.x, y, p.y + displacement.y);
    vWorldPos = worldPos;
    vPlaneUv = aPosition + 0.5;
    vCrest = clamp((y / max(uWaveHeight, 0.0001) - 0.48) * 2.0, 0.0, 1.0);
    gl_Position = uVP * vec4(worldPos, 1.0);
}
)GLSL";

static const char* kWaterFrag = R"GLSL(#version 300 es
precision highp float;
uniform vec4 uShallowColor;
uniform vec4 uDeepColor;
uniform vec4 uSkyHorizonColor;
uniform vec4 uSkyZenithColor;
uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uCameraPos;
uniform float uSpecularIntensity;
uniform vec2 uSize;
uniform vec3 uPosition;
uniform float uWaveSpeed;
uniform float uWaveHeight;
uniform float uWaveScale;
uniform float uTime;
uniform vec2 uFlow;
uniform float uFoamIntensity;
uniform vec4 uRipples[4];
uniform int uRippleCount;
in vec3 vWorldPos;
in vec2 vPlaneUv;
in float vCrest;
out vec4 fragColor;

// Soma de ondas direcionais em varias frequencias (estilo FFT barato):
// cada octava gira a direcao e dobra a frequencia, quebrando a repeticao.
vec2 waveSlope(vec2 p, float t, float distanceToCamera) {
    vec2 slope = vec2(0.0);
    float freq = 0.55 * uWaveScale;
    float amp = 1.0;
    float speed = uWaveSpeed;
    float angle = 0.37;
    float detail = clamp(1.0 - distanceToCamera / 140.0, 0.0, 1.0);
    for (int i = 0; i < 4; ++i) {
        vec2 d = vec2(cos(angle), sin(angle));
        float ph = dot(d, p) * freq + t * speed * (1.0 + float(i) * 0.17);
        // onda "pontuda" (exp(sin)) da cristas finas como mar real
        float w = exp(sin(ph) - 1.0);
        float octaveFade = mix(1.0, detail, float(i) / 3.0);
        slope += d * (w * cos(ph)) * amp * freq * octaveFade;
        freq *= 1.83;
        amp *= 0.56;
        speed *= 1.12;
        angle += 2.399;
    }
    return slope;
}

vec3 skyColor(vec3 dir) {
    float h = clamp(dir.y, 0.0, 1.0);
    return mix(uSkyHorizonColor.rgb, uSkyZenithColor.rgb, pow(h, 0.45));
}

void main() {
    vec2 p = vWorldPos.xz;
    vec3 toCam = uCameraPos - vWorldPos;
    float dist = length(toCam);
    vec3 V = toCam / max(dist, 0.0001);

    // Atenua detalhe com a distancia para evitar aliasing/serrilhado.
    float detail = clamp(1.0 - dist / 140.0, 0.15, 1.0);
    vec2 currentP = p - uFlow * uTime * 0.025;
    vec2 slope = waveSlope(currentP, uTime, dist) * max(uWaveHeight, 0.05) * 0.9;
    vec3 N = normalize(vec3(-slope.x, 1.0, -slope.y));

    vec3 L = length(uLightDir) > 0.0001 ? normalize(uLightDir) : vec3(0.35, 0.62, 0.42);
    vec3 R = reflect(-V, N);
    R.y = abs(R.y);

    float nDotV = clamp(dot(N, V), 0.0, 1.0);
    float fresnel = 0.02 + 0.98 * pow(1.0 - nDotV, 5.0);

    // Corpo da agua: mais escuro olhando para baixo, turquesa no espalhamento.
    float sss = pow(clamp(1.0 - V.y, 0.0, 1.0), 2.0) * 0.5 * vCrest;
    vec3 body = mix(uDeepColor.rgb, uShallowColor.rgb, clamp(0.15 + sss + 0.25 * nDotV * (1.0 - nDotV), 0.0, 1.0));
    float diffuse = clamp(dot(N, L), 0.0, 1.0) * 0.35 + 0.65;
    body *= diffuse;

    vec3 refl = skyColor(R);

    // Reflexo do sol: um nucleo suave e um lobo amplo para o rastro das marolas.
    float rl = max(dot(R, L), 0.0);
    float sunAbove = smoothstep(-0.05, 0.08, L.y);
    float glint = pow(rl, 56.0) * 2.4 + pow(rl, 15.0) * 0.35;
    vec3 sun = uLightColor * glint * max(uSpecularIntensity, 0.0) * sunAbove;

    vec3 color = mix(body, refl, fresnel) + sun;

    // Espuma fina so nas cristas mais altas.
    float rippleEffect = 0.0;
    for (int i = 0; i < 4; ++i) {
        if (i >= uRippleCount) break;
        vec4 ripple = uRipples[i];
        float age = uTime - ripple.z;
        float radius = length(p - ripple.xy);
        float ring = sin(radius * 10.0 - age * 7.5);
        float envelope = exp(-radius * 0.28) * exp(-age * 0.52);
        rippleEffect += smoothstep(0.72, 1.0, ring) * envelope *
                        ripple.w * smoothstep(0.0, 0.12, age) *
                        (1.0 - smoothstep(3.2, 4.5, age));
    }

    float currentBand = pow(max(0.0, 1.0 - abs(sin(dot(currentP, normalize(uFlow + vec2(0.001))) * 0.42))),
                            18.0) * min(length(uFlow) * 0.08, 0.25);
    float crestFoam = smoothstep(0.82, 1.0, vCrest) * 0.25 * detail;
    float foam = clamp((crestFoam + rippleEffect + currentBand) * uFoamIntensity, 0.0, 0.75);
    color = mix(color, vec3(0.9, 0.96, 1.0), foam);

    // Neblina leve com o horizonte para a agua se fundir no ceu.
    float fog = smoothstep(60.0, 260.0, dist);
    color = mix(color, uSkyHorizonColor.rgb, fog * 0.85);

    float edgeDistance = min(min(vPlaneUv.x, 1.0 - vPlaneUv.x),
                             min(vPlaneUv.y, 1.0 - vPlaneUv.y));
    float edgeFade = smoothstep(0.0, 0.03, edgeDistance);
    float baseAlpha = max(uShallowColor.a, uDeepColor.a);
    float alpha = clamp(mix(baseAlpha, 1.0, fresnel) + foam + min(glint, 1.0), 0.0, 1.0) * edgeFade;
    fragColor = vec4(color, alpha);
}
)GLSL";

// ============================================================
//  Helpers
// ============================================================

GLuint GPURenderer3D::CompileShader(GLenum type, const char* src) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        LOGE("Shader compile error: %s", log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint GPURenderer3D::LinkProgram(GLuint vert, GLuint frag) {
    if (!vert || !frag) return 0;
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vert);
    glAttachShader(prog, frag);
    glLinkProgram(prog);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        LOGE("Program link error: %s", log);
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

// ============================================================
//  Constructor / Destructor
// ============================================================

GPURenderer3D::GPURenderer3D() = default;

GPURenderer3D::~GPURenderer3D() {
    DestroyFBO();
    DestroyShaders();
    for (auto& [key, m] : m_MeshCache) {
        if (m.vao) glDeleteVertexArrays(1, &m.vao);
        if (m.vbo) glDeleteBuffers(1, &m.vbo);
        if (m.ebo) glDeleteBuffers(1, &m.ebo);
    }
    if (m_QuadVAO) glDeleteVertexArrays(1, &m_QuadVAO);
    if (m_QuadVBO) glDeleteBuffers(1, &m_QuadVBO);
    if (m_WaterVAO) glDeleteVertexArrays(1, &m_WaterVAO);
    if (m_WaterVBO) glDeleteBuffers(1, &m_WaterVBO);
    if (m_WaterEBO) glDeleteBuffers(1, &m_WaterEBO);
}

// ============================================================
//  FBO management
// ============================================================

bool GPURenderer3D::EnsureFBO(int width, int height) {
    if (m_FBO && m_FBOWidth == width && m_FBOHeight == height) return true;
    DestroyFBO();

    // Colour texture
    glGenTextures(1, &m_ColorTex);
    glBindTexture(GL_TEXTURE_2D, m_ColorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    // Depth renderbuffer
    glGenRenderbuffers(1, &m_DepthRBO);
    glBindRenderbuffer(GL_RENDERBUFFER, m_DepthRBO);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);

    // FBO
    glGenFramebuffers(1, &m_FBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_FBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_ColorTex, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_DepthRBO);

    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (status != GL_FRAMEBUFFER_COMPLETE) {
        LOGE("FBO incomplete: 0x%x", status);
        DestroyFBO();
        return false;
    }

    m_FBOWidth  = width;
    m_FBOHeight = height;
    return true;
}

void GPURenderer3D::DestroyFBO() {
    if (m_FBO)      { glDeleteFramebuffers(1, &m_FBO);     m_FBO = 0; }
    if (m_ColorTex) { glDeleteTextures(1, &m_ColorTex);    m_ColorTex = 0; }
    if (m_DepthRBO) { glDeleteRenderbuffers(1, &m_DepthRBO); m_DepthRBO = 0; }
    m_FBOWidth = m_FBOHeight = 0;
}

// ============================================================
//  Shader compilation
// ============================================================

bool GPURenderer3D::CompileShaders() {
    if (m_ShadersReady) return true;

    // ── Mesh program ──────────────────────────────────────────
    {
        GLuint v = CompileShader(GL_VERTEX_SHADER,   kMeshVert);
        GLuint f = CompileShader(GL_FRAGMENT_SHADER, kMeshFrag);
        m_MeshProg = LinkProgram(v, f);
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        if (!m_MeshProg) return false;

        m_uMVP          = glGetUniformLocation(m_MeshProg, "uMVP");
        m_uVP           = glGetUniformLocation(m_MeshProg, "uVP");
        m_uModel        = glGetUniformLocation(m_MeshProg, "uModel");
        m_uNormalMat    = glGetUniformLocation(m_MeshProg, "uNormalMat");
        m_uAlbedo       = glGetUniformLocation(m_MeshProg, "uAlbedo");
        m_uMetallic     = glGetUniformLocation(m_MeshProg, "uMetallic");
        m_uRoughness    = glGetUniformLocation(m_MeshProg, "uRoughness");
        m_uSpecular     = glGetUniformLocation(m_MeshProg, "uSpecular");
        m_uEmissive     = glGetUniformLocation(m_MeshProg, "uEmissive");
        m_uLightDir     = glGetUniformLocation(m_MeshProg, "uLightDir");
        m_uLightColor   = glGetUniformLocation(m_MeshProg, "uLightColor");
        m_uCameraPos    = glGetUniformLocation(m_MeshProg, "uCameraPos");
        m_uAmbient      = glGetUniformLocation(m_MeshProg, "uAmbient");
        m_uDiffuse      = glGetUniformLocation(m_MeshProg, "uDiffuse");
        m_uSpecStr      = glGetUniformLocation(m_MeshProg, "uSpecStr");
        m_uShininess    = glGetUniformLocation(m_MeshProg, "uShininess");
        m_uFogEnabled   = glGetUniformLocation(m_MeshProg, "uFogEnabled");
        m_uFogColor     = glGetUniformLocation(m_MeshProg, "uFogColor");
        m_uFogStart     = glGetUniformLocation(m_MeshProg, "uFogStart");
        m_uFogEnd       = glGetUniformLocation(m_MeshProg, "uFogEnd");
        m_uFogDensity   = glGetUniformLocation(m_MeshProg, "uFogDensity");
        m_uToneMapping  = glGetUniformLocation(m_MeshProg, "uToneMapping");
        m_uExposure     = glGetUniformLocation(m_MeshProg, "uExposure");
        m_uGammaEnabled = glGetUniformLocation(m_MeshProg, "uGammaEnabled");
        m_uGamma        = glGetUniformLocation(m_MeshProg, "uGamma");
        m_uShadowPass   = glGetUniformLocation(m_MeshProg, "uShadowPass");
        m_uShadowPlane  = glGetUniformLocation(m_MeshProg, "uShadowPlane");
        m_uShadowOpacity = glGetUniformLocation(m_MeshProg, "uShadowOpacity");
        m_uShadowCenter = glGetUniformLocation(m_MeshProg, "uShadowCenter");
        m_uShadowExtent = glGetUniformLocation(m_MeshProg, "uShadowExtent");
    }

    // ── Grid program ──────────────────────────────────────────
    {
        GLuint v = CompileShader(GL_VERTEX_SHADER,   kGridVert);
        GLuint f = CompileShader(GL_FRAGMENT_SHADER, kGridFrag);
        m_GridProg = LinkProgram(v, f);
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        if (!m_GridProg) return false;

        m_gVP    = glGetUniformLocation(m_GridProg, "uVP");
        m_gColor = glGetUniformLocation(m_GridProg, "uColor");
        m_gCameraPos = glGetUniformLocation(m_GridProg, "uCameraPos");
        m_gFadeStart = glGetUniformLocation(m_GridProg, "uFadeStart");
        m_gFadeEnd = glGetUniformLocation(m_GridProg, "uFadeEnd");
    }

    // ── Sky program ───────────────────────────────────────────
    {
        GLuint v = CompileShader(GL_VERTEX_SHADER,   kSkyVert);
        GLuint f = CompileShader(GL_FRAGMENT_SHADER, kSkyFrag);
        m_SkyProg = LinkProgram(v, f);
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        if (!m_SkyProg) return false;

        m_sInvVP      = glGetUniformLocation(m_SkyProg, "uInvVP");
        m_sSkyTop     = glGetUniformLocation(m_SkyProg, "uSkyTop");
        m_sSkyHorizon = glGetUniformLocation(m_SkyProg, "uSkyHorizon");
        m_sSunDir     = glGetUniformLocation(m_SkyProg, "uSunDir");
        m_sSunColor   = glGetUniformLocation(m_SkyProg, "uSunColor");
        m_sSunSize    = glGetUniformLocation(m_SkyProg, "uSunSize");
        m_sSunEnabled = glGetUniformLocation(m_SkyProg, "uSunEnabled");
        m_sSunIntensity = glGetUniformLocation(m_SkyProg, "uSunIntensity");
        m_sSunDiscIntensity = glGetUniformLocation(m_SkyProg, "uSunDiscIntensity");
        m_sSunGlare = glGetUniformLocation(m_SkyProg, "uSunGlare");
        m_sGodRaysEnabled = glGetUniformLocation(m_SkyProg, "uGodRaysEnabled");
        m_sGodRaysIntensity = glGetUniformLocation(m_SkyProg, "uGodRaysIntensity");
        m_sRayleigh = glGetUniformLocation(m_SkyProg, "uRayleigh");
        m_sExposure = glGetUniformLocation(m_SkyProg, "uExposure");
        m_sStarsEnabled = glGetUniformLocation(m_SkyProg, "uStarsEnabled");
        m_sStarIntensity = glGetUniformLocation(m_SkyProg, "uStarIntensity");
    }

    {
        GLuint v = CompileShader(GL_VERTEX_SHADER, kWaterVert);
        GLuint f = CompileShader(GL_FRAGMENT_SHADER, kWaterFrag);
        m_WaterProg = LinkProgram(v, f);
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        if (!m_WaterProg) return false;
        m_wVP = glGetUniformLocation(m_WaterProg, "uVP");
        m_wPosition = glGetUniformLocation(m_WaterProg, "uPosition");
        m_wSize = glGetUniformLocation(m_WaterProg, "uSize");
        m_wShallowColor = glGetUniformLocation(m_WaterProg, "uShallowColor");
        m_wDeepColor = glGetUniformLocation(m_WaterProg, "uDeepColor");
        m_wSkyHorizonColor = glGetUniformLocation(m_WaterProg, "uSkyHorizonColor");
        m_wSkyZenithColor = glGetUniformLocation(m_WaterProg, "uSkyZenithColor");
        m_wWaveSpeed = glGetUniformLocation(m_WaterProg, "uWaveSpeed");
        m_wWaveHeight = glGetUniformLocation(m_WaterProg, "uWaveHeight");
        m_wWaveScale = glGetUniformLocation(m_WaterProg, "uWaveScale");
        m_wChoppiness = glGetUniformLocation(m_WaterProg, "uChoppiness");
        m_wSpecular = glGetUniformLocation(m_WaterProg, "uSpecularIntensity");
        m_wTime = glGetUniformLocation(m_WaterProg, "uTime");
        m_wCameraPos = glGetUniformLocation(m_WaterProg, "uCameraPos");
        m_wLightDir = glGetUniformLocation(m_WaterProg, "uLightDir");
        m_wLightColor = glGetUniformLocation(m_WaterProg, "uLightColor");
        m_wFlow = glGetUniformLocation(m_WaterProg, "uFlow");
        m_wFoam = glGetUniformLocation(m_WaterProg, "uFoamIntensity");
        m_wRippleCount = glGetUniformLocation(m_WaterProg, "uRippleCount");
        for (int i = 0; i < 4; ++i) {
            const std::string name = "uRipples[" + std::to_string(i) + "]";
            m_wRipples[i] = glGetUniformLocation(m_WaterProg, name.c_str());
        }
    }

    m_ShadersReady = true;
    return true;
}

void GPURenderer3D::DestroyShaders() {
    if (m_MeshProg) { glDeleteProgram(m_MeshProg); m_MeshProg = 0; }
    if (m_GridProg) { glDeleteProgram(m_GridProg); m_GridProg = 0; }
    if (m_SkyProg)  { glDeleteProgram(m_SkyProg);  m_SkyProg  = 0; }
    if (m_WaterProg) { glDeleteProgram(m_WaterProg); m_WaterProg = 0; }
    m_ShadersReady = false;
}

// ============================================================
//  Fullscreen quad (for sky)
// ============================================================

void GPURenderer3D::EnsureQuad() {
    if (m_QuadReady) return;
    static const float kQuadVerts[] = {
        -1.0f, -1.0f,
         3.0f, -1.0f,
        -1.0f,  3.0f
    };
    glGenVertexArrays(1, &m_QuadVAO);
    glGenBuffers(1, &m_QuadVBO);
    glBindVertexArray(m_QuadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_QuadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuadVerts), kQuadVerts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    m_QuadReady = true;
}

// ============================================================
//  Begin / End
// ============================================================

bool GPURenderer3D::Begin(int width, int height) {
    m_Width  = width;
    m_Height = height;

    if (!CompileShaders())     return false;
    if (!EnsureFBO(width, height)) return false;

    glBindFramebuffer(GL_FRAMEBUFFER, m_FBO);
    glViewport(0, 0, width, height);

    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glEnable(GL_BLEND);
    // Keep the FBO alpha opaque: blending alpha with SRC_ALPHA made grid/shadow
    // pixels translucent, so the viewport image looked washed out and showed
    // ghosts of the UI behind it when ImGui composited the texture.
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    return true;
}

void GPURenderer3D::End() {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

// ============================================================
//  Clear
// ============================================================

void GPURenderer3D::Clear(const Color& color) {
    glClearColor(color.r, color.g, color.b, color.a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

// ============================================================
//  Lighting setters
// ============================================================

void GPURenderer3D::SetLightDirection(const Math::Vector3& dir) noexcept {
    float len = dir.Length();
    m_LightDirection = len > 1e-6f ? dir * (1.0f / len) : Math::Vector3(0, -1, 0);
}
void GPURenderer3D::SetAmbientIntensity(float v) noexcept {
    m_AmbientIntensity = std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : m_AmbientIntensity;
}
void GPURenderer3D::SetDiffuseStrength(float v) noexcept {
    m_DiffuseStrength = std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : m_DiffuseStrength;
}
void GPURenderer3D::SetSpecularStrength(float v) noexcept {
    m_SpecularStrength = std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : m_SpecularStrength;
}
void GPURenderer3D::SetShininess(float v) noexcept {
    m_Shininess = std::isfinite(v) ? std::clamp(v, 1.0f, 256.0f) : m_Shininess;
}
void GPURenderer3D::SetFogRange(float start, float end) noexcept {
    if (std::isfinite(start)) m_Fog.start = std::max(0.0f, start);
    if (std::isfinite(end))   m_Fog.end   = std::max(m_Fog.start + 0.01f, end);
}
void GPURenderer3D::SetExposure(float v) noexcept {
    m_Exposure = std::isfinite(v) ? std::clamp(v, 0.01f, 16.0f) : m_Exposure;
}
void GPURenderer3D::SetGamma(float v) noexcept {
    m_Gamma = std::isfinite(v) ? std::clamp(v, 1.0f, 3.0f) : m_Gamma;
}

// ============================================================
//  Sky
// ============================================================

void GPURenderer3D::SetSky(const SkySettings& settings) {
    m_SkySettings = settings;
    m_SkyEnabled  = true;
}

void GPURenderer3D::DrawSky(const Camera3D& camera) {
    if (!m_SkyEnabled || !m_SkyProg) return;

    EnsureQuad();

    const Math::Matrix4x4 vp = camera.GetViewProjectionMatrix();
    const Math::Matrix4x4 invVP = vp.Inversed();

    const Color& top = m_SkySettings.zenithColor;
    const Color& horizon = m_SkySettings.horizonColor;
    Math::Vector3 sunDir = m_SkySettings.sunDirection;
    const float sunLength = sunDir.Length();
    if (sunLength > 1e-6f) sunDir = sunDir * (1.0f / sunLength);
    else sunDir = Math::Vector3(0.0f, -1.0f, 0.0f);

    const float sunBrightness = std::max(0.0f, m_SkySettings.sunIntensity);
    const Color sunColor{sunBrightness, sunBrightness * 0.92f, sunBrightness * 0.78f, 1.0f};

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    glUseProgram(m_SkyProg);

    float invVPf[16];
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            invVPf[c * 4 + r] = invVP(r, c);
    glUniformMatrix4fv(m_sInvVP, 1, GL_FALSE, invVPf);

    glUniform3f(m_sSkyTop, top.r, top.g, top.b);
    glUniform3f(m_sSkyHorizon, horizon.r, horizon.g, horizon.b);
    glUniform3f(m_sSunDir, sunDir.x, sunDir.y, sunDir.z);
    glUniform3f(m_sSunColor, sunColor.r, sunColor.g, sunColor.b);
    glUniform1f(m_sSunSize, std::clamp(m_SkySettings.sunDiscSize, 0.01f, 0.12f));
    glUniform1i(m_sSunEnabled, m_SkySettings.enableSunDisc ? 1 : 0);
    glUniform1f(m_sSunIntensity, m_SkySettings.sunIntensity);
    glUniform1f(m_sSunDiscIntensity, m_SkySettings.sunDiscIntensity);
    glUniform1f(m_sSunGlare, std::clamp(m_SkySettings.sunGlare, 0.0f, 2.0f));
    glUniform1i(m_sGodRaysEnabled, m_SkySettings.enableGodRays ? 1 : 0);
    glUniform1f(m_sGodRaysIntensity,
                std::clamp(m_SkySettings.godRaysIntensity, 0.0f, 2.0f));
    glUniform1f(m_sRayleigh, m_SkySettings.rayleigh);
    glUniform1f(m_sExposure, m_SkySettings.exposure);
    glUniform1i(m_sStarsEnabled, m_SkySettings.enableStars ? 1 : 0);
    glUniform1f(m_sStarIntensity, m_SkySettings.starIntensity);

    glBindVertexArray(m_QuadVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

// ============================================================
//  Mesh GPU upload / cache
// ============================================================

void GPURenderer3D::UploadMeshIfNeeded(const Geometry::Mesh3D& mesh) {
    const void* key = static_cast<const void*>(&mesh);
    if (m_MeshCache.count(key)) return;

    MeshGPU m{};
    glGenVertexArrays(1, &m.vao);
    glGenBuffers(1, &m.vbo);
    glGenBuffers(1, &m.ebo);

    glBindVertexArray(m.vao);

    // Upload vertex data —
    // Vertex3D layout: position(vec3), normal(vec3), texcoord(vec2), color(uint32)
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(Geometry::Vertex3D)),
                 mesh.vertices.data(),
                 GL_STATIC_DRAW);

    // position (location 0)
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Geometry::Vertex3D),
                          reinterpret_cast<void*>(offsetof(Geometry::Vertex3D, position)));
    // normal (location 1)
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Geometry::Vertex3D),
                          reinterpret_cast<void*>(offsetof(Geometry::Vertex3D, normal)));
    // texcoord (location 2)
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Geometry::Vertex3D),
                          reinterpret_cast<void*>(offsetof(Geometry::Vertex3D, uv)));
    // color (location 3) — packed uint32 → normalised RGBA byte
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Geometry::Vertex3D),
                          reinterpret_cast<void*>(offsetof(Geometry::Vertex3D, color)));

    // Index buffer
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(uint32_t)),
                 mesh.indices.data(),
                 GL_STATIC_DRAW);

    m.indexCount = static_cast<GLsizei>(mesh.indices.size());

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    m_MeshCache[key] = m;
}

// ============================================================
//  DrawMesh
// ============================================================

static void MatToFloat(const Math::Matrix4x4& mat, float out[16]) {
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            out[c * 4 + r] = mat(r, c);
}

void GPURenderer3D::DrawMesh(const Geometry::Mesh3D& mesh,
                              const Math::Transform3D& transform,
                              const Camera3D& camera,
                              const Color& tint) {
    DrawMesh(mesh, transform.GetWorldMatrix(), camera, tint);
}

void GPURenderer3D::DrawMesh(const Geometry::Mesh3D& mesh,
                              const Math::Transform3D& transform,
                              const Camera3D& camera,
                              const Material3D& material) {
    DrawMesh(mesh, transform.GetWorldMatrix(), camera, material);
}

void GPURenderer3D::DrawMesh(const Geometry::Mesh3D& mesh,
                              const Math::Matrix4x4& modelMatrix,
                              const Camera3D& camera,
                              const Color& tint) {
    Material3D mat;
    mat.albedo = tint;
    DrawMesh(mesh, modelMatrix, camera, mat);
}

void GPURenderer3D::DrawMesh(const Geometry::Mesh3D& mesh,
                              const Math::Matrix4x4& modelMatrix,
                              const Camera3D& camera,
                              const Material3D& material) {
    DrawMeshInternal(mesh, modelMatrix, camera, material, false, 0.0f, 0.0f);
}

void GPURenderer3D::DrawWater(const Math::Vector3& position,
                              float width,
                              float length,
                              const Color& color,
                              float waveSpeed,
                              float waveHeight,
                              float time,
                              const Camera3D& camera) {
    DrawWater(position, width, length,
              Color(color.r, color.g, color.b, color.a),
              Color(color.r * 0.18f, color.g * 0.36f, color.b * 0.72f, color.a),
              waveSpeed, waveHeight, 1.0f, 0.35f, 0.8f,
              Math::Vector3::Zero, 1.0f, time, camera);
}

void GPURenderer3D::DrawWater(const Math::Vector3& position,
                              float width,
                              float length,
                              const Color& shallowColor,
                              const Color& deepColor,
                              float waveSpeed,
                              float waveHeight,
                              float waveScale,
                              float choppiness,
                              float specularIntensity,
                              float time,
                              const Camera3D& camera) {
    DrawWater(position, width, length, shallowColor, deepColor,
              waveSpeed, waveHeight, waveScale, choppiness, specularIntensity,
              Math::Vector3::Zero, 1.0f, time, camera);
}

void GPURenderer3D::AddWaterRipple(const Math::Vector3& position,
                                   float strength,
                                   float time) noexcept {
    if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
        !std::isfinite(position.z) || !std::isfinite(strength) ||
        !std::isfinite(time)) {
        return;
    }
    int slot = 0;
    float oldest = m_WaterRipples[0].birthTime;
    for (int i = 1; i < 4; ++i) {
        if (m_WaterRipples[i].birthTime < oldest) {
            oldest = m_WaterRipples[i].birthTime;
            slot = i;
        }
    }
    m_WaterRipples[slot] = {position, std::clamp(strength, 0.0f, 2.0f), time};
}

void GPURenderer3D::ClearWaterRipples() noexcept {
    for (auto& ripple : m_WaterRipples) ripple = {};
}

void GPURenderer3D::DrawWater(const Math::Vector3& position,
                              float width,
                              float length,
                              const Color& shallowColor,
                              const Color& deepColor,
                              float waveSpeed,
                              float waveHeight,
                              float waveScale,
                              float choppiness,
                              float specularIntensity,
                              const Math::Vector3& flow,
                              float foamIntensity,
                              float time,
                              const Camera3D& camera) {
    const auto isFiniteColor = [](const Color& value) {
        return std::isfinite(value.r) && std::isfinite(value.g) &&
               std::isfinite(value.b) && std::isfinite(value.a);
    };
    if (!m_WaterProg || !std::isfinite(position.x) || !std::isfinite(position.y) ||
        !std::isfinite(position.z) || !std::isfinite(width) || !std::isfinite(length) ||
        !std::isfinite(waveSpeed) || !std::isfinite(waveHeight) || !std::isfinite(waveScale) ||
        !std::isfinite(choppiness) || !std::isfinite(specularIntensity) || !std::isfinite(time) ||
        !std::isfinite(flow.x) || !std::isfinite(flow.z) || !std::isfinite(foamIntensity) ||
        !isFiniteColor(shallowColor) || !isFiniteColor(deepColor) ||
        width <= 0.0f || length <= 0.0f) {
        return;
    }

    if (!m_WaterVAO) {
        constexpr int segments = 32;
        std::vector<float> vertices;
        std::vector<uint32_t> indices;
        vertices.reserve((segments + 1) * (segments + 1) * 2);
        indices.reserve(segments * segments * 6);
        for (int z = 0; z <= segments; ++z) {
            for (int x = 0; x <= segments; ++x) {
                vertices.push_back(static_cast<float>(x) / segments - 0.5f);
                vertices.push_back(static_cast<float>(z) / segments - 0.5f);
            }
        }
        for (int z = 0; z < segments; ++z) {
            for (int x = 0; x < segments; ++x) {
                const uint32_t topLeft = static_cast<uint32_t>(z * (segments + 1) + x);
                const uint32_t topRight = topLeft + 1;
                const uint32_t bottomLeft = topLeft + segments + 1;
                const uint32_t bottomRight = bottomLeft + 1;
                indices.insert(indices.end(), {
                    topLeft, bottomRight, topRight,
                    topLeft, bottomLeft, bottomRight
                });
            }
        }
        m_WaterIndexCount = static_cast<GLsizei>(indices.size());
        glGenVertexArrays(1, &m_WaterVAO);
        glGenBuffers(1, &m_WaterVBO);
        glGenBuffers(1, &m_WaterEBO);
        glBindVertexArray(m_WaterVAO);
        glBindBuffer(GL_ARRAY_BUFFER, m_WaterVBO);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                     vertices.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_WaterEBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(indices.size() * sizeof(uint32_t)),
                     indices.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    const Math::Matrix4x4 vp = camera.GetViewProjectionMatrix();
    float vpF[16];
    MatToFloat(vp, vpF);
    glUseProgram(m_WaterProg);
    glUniformMatrix4fv(m_wVP, 1, GL_FALSE, vpF);
    glUniform3f(m_wPosition, position.x, position.y, position.z);
    glUniform2f(m_wSize, width, length);
    glUniform4f(m_wShallowColor, shallowColor.r, shallowColor.g,
                shallowColor.b, shallowColor.a);
    glUniform4f(m_wDeepColor, deepColor.r, deepColor.g,
                deepColor.b, deepColor.a);
    glUniform4f(m_wSkyHorizonColor, m_SkySettings.horizonColor.r,
                m_SkySettings.horizonColor.g, m_SkySettings.horizonColor.b,
                m_SkySettings.horizonColor.a);
    glUniform4f(m_wSkyZenithColor, m_SkySettings.zenithColor.r,
                m_SkySettings.zenithColor.g, m_SkySettings.zenithColor.b,
                m_SkySettings.zenithColor.a);
    glUniform1f(m_wWaveSpeed, std::clamp(waveSpeed, 0.0f, 8.0f));
    glUniform1f(m_wWaveHeight, std::clamp(waveHeight, 0.0f, 2.0f));
    glUniform1f(m_wWaveScale, std::clamp(waveScale, 0.05f, 8.0f));
    glUniform1f(m_wChoppiness, std::clamp(choppiness, 0.0f, 1.0f));
    glUniform1f(m_wSpecular, std::clamp(specularIntensity, 0.0f, 8.0f));
    glUniform1f(m_wTime, time);
    glUniform3f(m_wCameraPos, camera.position.x, camera.position.y, camera.position.z);
    {
        // Usa a mesma direcao do sol desenhado no ceu (aponta para o sol),
        // para o reflexo aparecer exatamente embaixo do sol visivel.
        Math::Vector3 sunDir = m_SkySettings.sunDirection;
        const float sunLen = sunDir.Length();
        if (sunLen > 1e-6f) sunDir = sunDir * (1.0f / sunLen);
        else sunDir = Math::Vector3(0.35f, 0.62f, 0.42f);
        glUniform3f(m_wLightDir, sunDir.x, sunDir.y, sunDir.z);
    }
    glUniform3f(m_wLightColor, m_LightColor.r, m_LightColor.g, m_LightColor.b);
    glUniform2f(m_wFlow, std::clamp(flow.x, -20.0f, 20.0f),
                std::clamp(flow.z, -20.0f, 20.0f));
    glUniform1f(m_wFoam, std::clamp(foamIntensity, 0.0f, 2.0f));
    int rippleCount = 0;
    for (int i = 0; i < 4; ++i) {
        const auto& ripple = m_WaterRipples[i];
        const float age = time - ripple.birthTime;
        if (!std::isfinite(ripple.birthTime) || age < 0.0f || age > 4.5f ||
            ripple.strength <= 0.001f) {
            continue;
        }
        glUniform4f(m_wRipples[rippleCount],
                    ripple.position.x, ripple.position.z, ripple.birthTime, ripple.strength);
        ++rippleCount;
    }
    glUniform1i(m_wRippleCount, rippleCount);

    const GLboolean blendWasEnabled = glIsEnabled(GL_BLEND);
    GLboolean depthMaskWasEnabled = GL_TRUE;
    GLint blendSrcRgb = GL_ONE;
    GLint blendDstRgb = GL_ZERO;
    GLint blendSrcAlpha = GL_ONE;
    GLint blendDstAlpha = GL_ZERO;
    GLint depthFunc = GL_LESS;
    const GLboolean depthTestWasEnabled = glIsEnabled(GL_DEPTH_TEST);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMaskWasEnabled);
    glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
    glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrcRgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &blendDstRgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrcAlpha);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDstAlpha);
    glEnable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glBindVertexArray(m_WaterVAO);
    glDrawElements(GL_TRIANGLES, m_WaterIndexCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
    glDepthMask(depthMaskWasEnabled);
    glDepthFunc(static_cast<GLenum>(depthFunc));
    if (depthTestWasEnabled == GL_FALSE) glDisable(GL_DEPTH_TEST);
    glBlendFuncSeparate(blendSrcRgb, blendDstRgb, blendSrcAlpha, blendDstAlpha);
    if (blendWasEnabled == GL_FALSE) glDisable(GL_BLEND);
}

void GPURenderer3D::DrawShadow(const Geometry::Mesh3D& mesh,
                                const Math::Matrix4x4& modelMatrix,
                                const Camera3D& camera,
                                float receiverHeight,
                                float opacity) {
    if (!std::isfinite(m_LightDirection.y) || m_LightDirection.y >= -1e-4f ||
        !std::isfinite(receiverHeight) || !std::isfinite(opacity)) {
        return;
    }

    Material3D shadowMaterial;
    DrawMeshInternal(mesh, modelMatrix, camera, shadowMaterial, true,
                     receiverHeight, std::clamp(opacity, 0.0f, 1.0f));
}

void GPURenderer3D::DrawMeshInternal(const Geometry::Mesh3D& mesh,
                                      const Math::Matrix4x4& modelMatrix,
                                      const Camera3D& camera,
                                      const Material3D& material,
                                      bool shadowPass,
                                      float receiverHeight,
                                      float shadowOpacity) {
    if (!m_MeshProg || mesh.vertices.empty() || mesh.indices.empty()) return;

    UploadMeshIfNeeded(mesh);
    const void* key = static_cast<const void*>(&mesh);
    const MeshGPU& gpu = m_MeshCache.at(key);

    const Math::Matrix4x4 vp  = camera.GetViewProjectionMatrix();
    const Math::Matrix4x4 mvp = vp * modelMatrix;
    const Math::Matrix4x4 nm  = modelMatrix.Inversed().Transposed();

    float mvpF[16], vpF[16], modelF[16], nmF[16];
    MatToFloat(mvp,        mvpF);
    MatToFloat(vp,         vpF);
    MatToFloat(modelMatrix, modelF);
    MatToFloat(nm,          nmF);

    glUseProgram(m_MeshProg);

    glUniformMatrix4fv(m_uMVP,       1, GL_FALSE, mvpF);
    glUniformMatrix4fv(m_uVP,        1, GL_FALSE, vpF);
    glUniformMatrix4fv(m_uModel,     1, GL_FALSE, modelF);
    glUniformMatrix4fv(m_uNormalMat, 1, GL_FALSE, nmF);
    glUniform1i(m_uShadowPass, shadowPass ? 1 : 0);
    glUniform1f(m_uShadowPlane, receiverHeight);
    glUniform1f(m_uShadowOpacity, shadowOpacity);
    if (shadowPass) {
        Math::Vector3 center{0.0f, 0.0f, 0.0f};
        for (const auto& vertex : mesh.vertices) {
            center = center + modelMatrix.MultiplyPoint(vertex.position);
        }
        if (!mesh.vertices.empty()) {
            center = center * (1.0f / static_cast<float>(mesh.vertices.size()));
        }
        if (std::abs(m_LightDirection.y) > 1e-4f) {
            const float distanceToPlane =
                (receiverHeight - center.y) / m_LightDirection.y;
            if (distanceToPlane > 0.0f) {
                center = center + m_LightDirection * distanceToPlane;
            }
        }
        float extent = 0.01f;
        for (const auto& vertex : mesh.vertices) {
            Math::Vector3 projected = modelMatrix.MultiplyPoint(vertex.position);
            if (std::abs(m_LightDirection.y) > 1e-4f) {
                const float distanceToPlane =
                    (receiverHeight - projected.y) / m_LightDirection.y;
                if (distanceToPlane > 0.0f) {
                    projected = projected + m_LightDirection * distanceToPlane;
                }
            }
            const float dx = projected.x - center.x;
            const float dz = projected.z - center.z;
            extent = std::max(extent, std::sqrt(dx * dx + dz * dz));
        }
        glUniform2f(m_uShadowCenter, center.x, center.z);
        glUniform1f(m_uShadowExtent, std::max(0.05f, extent));
    }

    glUniform4f(m_uAlbedo,    material.albedo.r, material.albedo.g,
                               material.albedo.b, material.albedo.a);
    glUniform1f(m_uMetallic,  material.metallic);
    glUniform1f(m_uRoughness, material.roughness);
    glUniform1f(m_uSpecular,  material.specular);
    glUniform1f(m_uEmissive,  material.emissive);

    glUniform3f(m_uLightDir,   m_LightDirection.x, m_LightDirection.y, m_LightDirection.z);
    glUniform3f(m_uLightColor, m_LightColor.r, m_LightColor.g, m_LightColor.b);
    glUniform3f(m_uCameraPos,  camera.position.x, camera.position.y, camera.position.z);
    glUniform1f(m_uAmbient,    m_AmbientIntensity);
    glUniform1f(m_uDiffuse,    m_DiffuseStrength);
    glUniform1f(m_uSpecStr,    m_SpecularStrength);
    glUniform1f(m_uShininess,  m_Shininess);

    glUniform1i(m_uFogEnabled, m_Fog.enabled ? 1 : 0);
    glUniform3f(m_uFogColor,   m_Fog.color.r, m_Fog.color.g, m_Fog.color.b);
    glUniform1f(m_uFogStart,   m_Fog.start);
    glUniform1f(m_uFogEnd,     m_Fog.end);
    glUniform1f(m_uFogDensity, m_Fog.density);

    glUniform1i(m_uToneMapping,  m_ToneMappingEnabled ? 1 : 0);
    glUniform1f(m_uExposure,     m_Exposure);
    glUniform1i(m_uGammaEnabled, m_GammaCorrectionEnabled ? 1 : 0);
    glUniform1f(m_uGamma,        m_Gamma);

    GLboolean blendWasEnabled = GL_FALSE;
    GLboolean depthMaskWasEnabled = GL_TRUE;
    GLint blendSrcRgb = GL_ONE;
    GLint blendDstRgb = GL_ZERO;
    GLint blendSrcAlpha = GL_ONE;
    GLint blendDstAlpha = GL_ZERO;
    if (shadowPass) {
        blendWasEnabled = glIsEnabled(GL_BLEND);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMaskWasEnabled);
        glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrcRgb);
        glGetIntegerv(GL_BLEND_DST_RGB, &blendDstRgb);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrcAlpha);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDstAlpha);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
    }

    glBindVertexArray(gpu.vao);
    glDrawElements(GL_TRIANGLES, gpu.indexCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);

    if (shadowPass) {
        glDepthMask(depthMaskWasEnabled);
        glBlendFuncSeparate(blendSrcRgb, blendDstRgb, blendSrcAlpha, blendDstAlpha);
        if (blendWasEnabled == GL_FALSE) glDisable(GL_BLEND);
        glUniform1i(m_uShadowPass, 0);
    }
}

// ============================================================
//  DrawGrid
// ============================================================

void GPURenderer3D::DrawGrid(const Camera3D& camera, float spacing, const Color& color) {
    if (!m_GridProg || !std::isfinite(spacing) || spacing <= 0.0f) return;

    const Math::Matrix4x4 vp = camera.GetViewProjectionMatrix();
    float vpF[16];
    MatToFloat(vp, vpF);

    // Determine visible range from camera position
    const float range = 50.0f + std::abs(camera.position.y) * 2.0f;
    const float camX  = camera.position.x;
    const float camZ  = camera.position.z;
    const float minX  = std::floor((camX - range) / spacing) * spacing;
    const float maxX  = std::ceil((camX  + range) / spacing) * spacing;
    const float minZ  = std::floor((camZ - range) / spacing) * spacing;
    const float maxZ  = std::ceil((camZ  + range) / spacing) * spacing;

    // The fragment shader handles radial fading consistently across every line.
    std::vector<float> lines;
    lines.reserve(512 * 6);

    const auto addLine = [&](float x0, float z0, float x1, float z1) {
        lines.push_back(x0); lines.push_back(0.0f); lines.push_back(z0);
        lines.push_back(x1); lines.push_back(0.0f); lines.push_back(z1);
    };

    for (float x = minX; x <= maxX; x += spacing) {
        addLine(x, minZ, x, maxZ);
    }
    for (float z = minZ; z <= maxZ; z += spacing) {
        addLine(minX, z, maxX, z);
    }

    if (lines.empty()) return;

    GLuint vbo, vao;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(lines.size() * sizeof(float)),
                 lines.data(), GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);

    const GLboolean blendWasEnabled = glIsEnabled(GL_BLEND);
    const GLboolean depthWasEnabled = glIsEnabled(GL_DEPTH_TEST);
    const GLboolean cullWasEnabled = glIsEnabled(GL_CULL_FACE);
    GLboolean depthMaskWasEnabled = GL_TRUE;
    GLint blendSrcRgb = GL_ONE;
    GLint blendDstRgb = GL_ZERO;
    GLint blendSrcAlpha = GL_ONE;
    GLint blendDstAlpha = GL_ZERO;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMaskWasEnabled);
    glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrcRgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &blendDstRgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrcAlpha);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDstAlpha);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    glUseProgram(m_GridProg);
    glUniformMatrix4fv(m_gVP, 1, GL_FALSE, vpF);
    glUniform3f(m_gCameraPos, camX, camera.position.y, camZ);
    glUniform1f(m_gFadeStart, range * 0.65f);
    glUniform1f(m_gFadeEnd, range);
    glUniform4f(m_gColor, color.r, color.g, color.b, color.a);

    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lines.size() / 3));

    glBindVertexArray(0);
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);

    // Red X axis
    {
        float axisLines[] = { 0.0f,0.0f,minZ, 0.0f,0.0f,maxZ };
        GLuint av, ab;
        glGenVertexArrays(1, &av);
        glGenBuffers(1, &ab);
        glBindVertexArray(av);
        glBindBuffer(GL_ARRAY_BUFFER, ab);
        glBufferData(GL_ARRAY_BUFFER, sizeof(axisLines), axisLines, GL_STREAM_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3*sizeof(float), nullptr);
        glUniform4f(m_gColor, 1.0f, 0.28f, 0.22f, std::clamp(color.a * 3.0f, 0.0f, 0.9f));
        glDrawArrays(GL_LINES, 0, 2);
        glBindVertexArray(0);
        glDeleteVertexArrays(1, &av);
        glDeleteBuffers(1, &ab);
    }

    // Blue Z axis
    {
        float axisLines[] = { minX,0.0f,0.0f, maxX,0.0f,0.0f };
        GLuint av, ab;
        glGenVertexArrays(1, &av);
        glGenBuffers(1, &ab);
        glBindVertexArray(av);
        glBindBuffer(GL_ARRAY_BUFFER, ab);
        glBufferData(GL_ARRAY_BUFFER, sizeof(axisLines), axisLines, GL_STREAM_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3*sizeof(float), nullptr);
        glUniform4f(m_gColor, 0.20f, 0.68f, 1.0f, std::clamp(color.a * 3.0f, 0.0f, 0.9f));
        glDrawArrays(GL_LINES, 0, 2);
        glBindVertexArray(0);
        glDeleteVertexArrays(1, &av);
        glDeleteBuffers(1, &ab);
    }

    glDepthMask(depthMaskWasEnabled);
    glBlendFuncSeparate(blendSrcRgb, blendDstRgb, blendSrcAlpha, blendDstAlpha);
    if (blendWasEnabled == GL_FALSE) glDisable(GL_BLEND);
    if (depthWasEnabled == GL_FALSE) glDisable(GL_DEPTH_TEST);
    if (cullWasEnabled == GL_TRUE) glEnable(GL_CULL_FACE);
    else glDisable(GL_CULL_FACE);
}

// ============================================================
//  DrawLine3D
// ============================================================

void GPURenderer3D::DrawLine3D(const Math::Vector3& start,
                                const Math::Vector3& end,
                                const Camera3D& camera,
                                const Color& color) {
    if (!m_GridProg) return;

    const Math::Matrix4x4 vp = camera.GetViewProjectionMatrix();
    float vpF[16];
    MatToFloat(vp, vpF);

    float pts[] = { start.x, start.y, start.z, end.x, end.y, end.z };
    GLuint vbo, vao;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(pts), pts, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);

    glUseProgram(m_GridProg);
    glUniformMatrix4fv(m_gVP, 1, GL_FALSE, vpF);
    glUniform1f(m_gFadeEnd, 0.0f);
    glUniform4f(m_gColor, color.r, color.g, color.b, color.a);
    glDisable(GL_CULL_FACE);
    glDrawArrays(GL_LINES, 0, 2);
    glEnable(GL_CULL_FACE);

    glBindVertexArray(0);
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
}

#endif

} // namespace Sharp::Renderer
