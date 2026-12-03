#include "Engine/3D/Renderer/GPURenderer3D.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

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
void main() {
    gl_Position = uVP * vec4(aPosition, 1.0);
}
)GLSL";

// ── Grid / line fragment shader ──────────────────────────────
static const char* kGridFrag = R"GLSL(#version 300 es
precision mediump float;
uniform vec4 uColor;
out vec4 fragColor;
void main() {
    fragColor = uColor;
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
uniform vec3 uCameraPos;
uniform vec3 uSkyTop;
uniform vec3 uSkyHorizon;
uniform vec3 uSkyBottom;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform float uSunSize;
uniform int uSunEnabled;
uniform float uSunIntensity;
uniform float uSunDiscIntensity;
uniform float uTurbidity;
uniform float uRayleigh;
uniform float uMie;
uniform float uMieG;
uniform float uExposure;
uniform float uAmbient;
uniform int uCloudsEnabled;
uniform float uCloudCoverage;
uniform float uCloudSharpness;
uniform float uCloudScale;
uniform float uCloudSpeed;
uniform float uCloudOpacity;
uniform float uCloudAltitude;
uniform float uCloudTime;
uniform int uCloudQuality;
uniform vec2 uCloudWind;
uniform float uCloudThickness;
uniform float uCloudAbsorption;
uniform float uCloudIntensity;
uniform int uCirrusEnabled;
uniform float uCirrusCoverage;
uniform float uCirrusThickness;
uniform float uCirrusAbsorption;
uniform float uCirrusIntensity;
uniform float uCirrusScale;
uniform float uCirrusSpeed;
uniform int uStarsEnabled;
uniform float uStarIntensity;

out vec4 fragColor;

// Hash rápido e sem ramificações para GPUs móveis
float hash31(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

// Ruído 3D suave de baixo custo
float noise3D(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);

    float n000 = hash31(i + vec3(0.0, 0.0, 0.0));
    float n100 = hash31(i + vec3(1.0, 0.0, 0.0));
    float n010 = hash31(i + vec3(0.0, 1.0, 0.0));
    float n110 = hash31(i + vec3(1.0, 1.0, 0.0));
    float n001 = hash31(i + vec3(0.0, 0.0, 1.0));
    float n101 = hash31(i + vec3(1.0, 0.0, 1.0));
    float n011 = hash31(i + vec3(0.0, 1.0, 1.0));
    float n111 = hash31(i + vec3(1.0, 1.0, 1.0));

    float x0 = mix(n000, n100, f.x);
    float x1 = mix(n010, n110, f.x);
    float x2 = mix(n001, n101, f.x);
    float x3 = mix(n011, n111, f.x);

    float y0 = mix(x0, x1, f.y);
    float y1 = mix(x2, x3, f.y);

    return mix(y0, y1, f.z);
}

// Celular/Worley 3D otimizado (busca em 8 células em vez de 27)
float fastWorley(vec3 p) {
    vec3 id = floor(p);
    vec3 fd = fract(p);
    float minDist = 1.0;
    for (int z = 0; z <= 1; ++z) {
        for (int y = 0; y <= 1; ++y) {
            for (int x = 0; x <= 1; ++x) {
                vec3 g = vec3(float(x), float(y), float(z));
                vec3 point = g + vec3(hash31(id + g), hash31(id + g + 13.7), hash31(id + g + 37.1)) * 0.8;
                minDist = min(minDist, length(fd - point));
            }
        }
    }
    return minDist;
}

// FBM leve de 2 oitavas
float fbmLow(vec3 p) {
    return noise3D(p) * 0.65 + noise3D(p * 2.02 + 3.4) * 0.35;
}

// Perfil vertical de nuvem Cumulus (base plana densa, topo fofo)
float cumulusHeightGradient(float h) {
    float baseGrad = smoothstep(0.0, 0.15, h);
    float topGrad  = 1.0 - smoothstep(0.55, 1.0, h);
    return baseGrad * topGrad;
}

// Função de fase Henyey-Greenstein com duplo lobo
float phaseHG(float cosAngle, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * 3.14159265 * pow(max(1.0 + g2 - 2.0 * g * cosAngle, 0.01), 1.5));
}

// Densidade volumétrica calibrada para céu aberto
float sampleCloudDensity(vec3 p, float height, float coverage, float sharpness) {
    if (height <= 0.0 || height >= 1.0 || coverage <= 0.01) return 0.0;

    float hGrad = cumulusHeightGradient(height);
    if (hGrad <= 0.01) return 0.0;

    // Macro-distribuição de nuvens (ilhas de nuvens)
    float weather = noise3D(p * 0.22);
    float localCoverage = clamp(coverage * 1.3 + (weather - 0.5) * 0.7, 0.0, 1.0);
    if (localCoverage < 0.25) return 0.0;

    // Forma base
    float shape = fbmLow(p);
    float worley = 1.0 - fastWorley(p * 1.5);
    float combined = mix(shape, worley, 0.35);

    // Corte estrito de cobertura
    float threshold = 1.0 - localCoverage;
    float edge = mix(0.20, 0.05, clamp(sharpness * 0.25, 0.0, 1.0));
    float density = smoothstep(threshold, threshold + edge, combined) * hGrad;

    // Erosão fina no topo
    if (density > 0.02 && height > 0.2) {
        float detail = 1.0 - fastWorley(p * 3.5);
        density = max(density - detail * 0.22 * height, 0.0);
    }

    return density;
}

// Interseção com camada esférica
bool intersectCloudShell(vec3 origin, vec3 dir, float rInner, float rOuter,
                         out float tEnter, out float tExit) {
    const vec3 earthCenter = vec3(0.0, -6360000.0, 0.0);
    vec3 oc = origin - earthCenter;
    float b = dot(oc, dir);
    float c = dot(oc, oc);

    float discInner = b * b - (c - rInner * rInner);
    float discOuter = b * b - (c - rOuter * rOuter);

    if (discOuter < 0.0) return false;

    float tOuter = -b + sqrt(discOuter);
    float tInner = discInner > 0.0 ? (-b + sqrt(discInner)) : -1.0;

    if (tInner > 0.0) {
        tEnter = max(tInner, 0.0);
        tExit  = tOuter;
    } else {
        tEnter = max(-b - sqrt(discOuter), 0.0);
        tExit  = tOuter;
    }

    return (tExit > tEnter && tEnter >= 0.0);
}

void main() {
    // Reconstrução da direção do raio da câmera
    vec4 ndcNear = vec4(vUV * 2.0 - 1.0, -1.0, 1.0);
    vec4 ndcFar  = vec4(vUV * 2.0 - 1.0,  1.0, 1.0);
    vec4 worldNear = uInvVP * ndcNear;
    vec4 worldFar  = uInvVP * ndcFar;
    worldNear /= worldNear.w;
    worldFar  /= worldFar.w;
    vec3 rayDir = normalize(worldFar.xyz - worldNear.xyz);

    // Gradiente do Céu (Horizonte -> Topo)
    float t = clamp(rayDir.y, -1.0, 1.0);
    vec3 sky;
    if (t >= 0.0) {
        sky = mix(uSkyHorizon, uSkyTop, sqrt(t));
    } else {
        sky = mix(uSkyHorizon, uSkyBottom, smoothstep(0.0, 0.035, -t));
    }

    vec3 sunDirection = length(uSunDir) > 0.0001 ? normalize(uSunDir) : vec3(0.35, 0.62, 0.42);
    float sunDot = max(dot(rayDir, sunDirection), 0.0);
    float daylight = smoothstep(-0.10, 0.30, sunDirection.y);

    // Espalhamento atmosférico suave
    float rayleighPhase = 0.75 * (1.0 + sunDot * sunDot);
    sky += vec3(0.35, 0.60, 1.0) * rayleighPhase * uRayleigh * uSunIntensity * 0.04;

    float cloudAmount = 0.0;

    // ── CAMADA VOLUMÉTRICA DE CUMULUS (Mobile-Optimized) ───────────────────
    if (uCloudsEnabled != 0 && rayDir.y > 0.02 && uCloudCoverage > 0.01) {
        float altitude = max(uCloudAltitude, 1000.0);
        float thickness = 1800.0 * max(uCloudThickness, 0.2);
        float rInner = 6360000.0 + altitude;
        float rOuter = rInner + thickness;

        float tEnter, tExit;
        if (intersectCloudShell(uCameraPos, rayDir, rInner, rOuter, tEnter, tExit)) {
            tExit = min(tExit, 45000.0); // Capped para evitar banding no horizonte

            if (tExit > tEnter) {
                // Passos escalonados para mobile
                int steps = (uCloudQuality == 0) ? 6 : ((uCloudQuality == 2) ? 14 : 10);
                float stepSize = (tExit - tEnter) / float(steps);

                // Dither para eliminar degraus de amostragem
                float jitter = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);

                vec3 earthCenter = vec3(0.0, -6360000.0, 0.0);
                vec2 wind = uCloudWind * (uCloudTime * uCloudSpeed * 0.0005);
                float uvScale = max(uCloudScale, 0.00001) * 0.0008;

                float transmittance = 1.0;
                vec3 cloudAccum = vec3(0.0);

                // Fase da luz solar: forward scattering brilhante (silver lining)
                float forward = phaseHG(sunDot, 0.75);
                float backward = phaseHG(sunDot, -0.20);
                float dualPhase = mix(backward, forward, 0.7) * (4.0 * 3.14159265);

                vec3 sunLightCol = uSunColor * max(uSunIntensity, 0.0) * daylight;
                vec3 ambientCol = mix(uSkyHorizon, uSkyTop, 0.5) * (0.35 + max(uAmbient, 0.0) * 0.5);

                for (int i = 0; i < 14; ++i) {
                    if (i >= steps || transmittance < 0.03) break;

                    float dist = tEnter + (float(i) + jitter) * stepSize;
                    vec3 pos = uCameraPos + rayDir * dist;

                    float curAlt = length(pos - earthCenter) - 6360000.0;
                    float h = (curAlt - altitude) / thickness;
                    if (h <= 0.0 || h >= 1.0) continue;

                    vec3 samplePos = vec3(pos.x * uvScale + wind.x,
                                          h * 2.0,
                                          pos.z * uvScale + wind.y);

                    float d = sampleCloudDensity(samplePos, h, uCloudCoverage, uCloudSharpness);
                    if (d <= 0.005) continue;

                    // ILUMINAÇÃO ANALÍTICA (Zero loops extras na GPU):
                    // 1. Beer-Lambert interno + Powder Effect (luz atravessando a nuvem)
                    float powder = 1.0 - exp(-d * 3.5);
                    float directAtten = exp(-d * 2.5) * powder;

                    // 2. Auto-sombreamento vertical: base mais escura, topo iluminado
                    float heightShading = smoothstep(0.05, 0.85, h);

                    // 3. Efeito de borda prateada contra o sol
                    float silver = 1.0 + 2.0 * pow(sunDot, 4.0) * (1.0 - d);

                    // Luz direta do sol vs luz ambiente difusa
                    vec3 direct = sunLightCol * dualPhase * (directAtten * 0.7 + heightShading * 0.3) * silver;
                    vec3 ambient = ambientCol * (0.35 + 0.65 * heightShading);

                    vec3 stepRadiance = direct + ambient;

                    // Acumulação volumétrica
                    float sampleExtinction = d * uCloudAbsorption * 0.005;
                    float stepAlpha = clamp(1.0 - exp(-sampleExtinction * stepSize), 0.0, 1.0);

                    cloudAccum += transmittance * stepRadiance * stepAlpha;
                    transmittance *= (1.0 - stepAlpha);
                }

                float alpha = (1.0 - transmittance) * clamp(uCloudOpacity, 0.0, 1.0);
                // Suavização no horizonte para evitar corte seco
                alpha *= smoothstep(0.02, 0.12, rayDir.y);

                // Blend suave com a cor do horizonte na distância (Aerial Perspective)
                float distFade = exp(-tEnter * 0.000035);
                vec3 finalCloud = mix(uSkyHorizon, cloudAccum * max(uCloudIntensity, 0.8), distFade);

                sky = mix(sky, finalCloud, alpha);
                cloudAmount = alpha;
            }
        }
    }

    // ── NUVENS CIRRUS ALTAS (Sky3D) ─────────────────────────────────────────
    if (uCirrusEnabled != 0 && rayDir.y > 0.03) {
        float invH = min(1.0 / rayDir.y, 7.0);
        vec2 proj = vec2(rayDir.x, rayDir.z) * invH * uCirrusScale * 0.3;
        vec2 drift = uCloudWind * (uCloudTime * uCloudSpeed * uCirrusSpeed * 0.0002);

        float n1 = noise3D(vec3(proj.x + drift.x, 0.5, proj.y + drift.y));
        float n2 = noise3D(vec3(proj.x * 2.2 + drift.x * 1.5, 1.2, proj.y * 2.2 - drift.y * 1.5));
        float cirrusDensity = clamp((n1 * 0.65 + n2 * 0.35) - (1.0 - uCirrusCoverage), 0.0, 1.0);

        if (cirrusDensity > 0.01) {
            float cAlpha = clamp(cirrusDensity * uCirrusThickness * smoothstep(0.03, 0.18, rayDir.y), 0.0, 1.0);
            vec3 cColor = mix(vec3(0.5, 0.55, 0.65), vec3(1.0, 0.98, 0.95), daylight) * uCirrusIntensity;
            sky = mix(sky, cColor, cAlpha * 0.65);
            cloudAmount = max(cloudAmount, cAlpha * 0.5);
        }
    }

    // ── ESTRELAS NOTURNAS ───────────────────────────────────────────────────
    if (uStarsEnabled != 0 && uStarIntensity > 0.001 && rayDir.y > 0.0) {
        vec3 starCell = floor(rayDir * 550.0);
        float starVal = hash31(starCell);
        float starLight = smoothstep(0.9985, 0.9998, starVal) * uStarIntensity * smoothstep(0.0, 0.25, rayDir.y);
        sky += vec3(0.8, 0.9, 1.0) * starLight * (1.0 - cloudAmount);
    }

    // ── DISCO DO SOL E GLOW ─────────────────────────────────────────────────
    float sunAngleDot = clamp(dot(rayDir, sunDirection), -1.0, 1.0);
    float angle = acos(sunAngleDot);
    float edge = max(fwidth(angle), 0.0006);
    float sun = 1.0 - smoothstep(uSunSize - edge, uSunSize + edge, angle);
    float glow = exp(-pow(angle / (uSunSize * 2.2), 2.0)) * 0.15;
    sky += uSunColor * glow * (1.0 - cloudAmount);
    vec3 discColor = vec3(1.0, 0.95, 0.80) * max(uSunDiscIntensity, 0.0);
    sky = mix(sky, discColor, sun * float(uSunEnabled) * (1.0 - cloudAmount));

    // Exposure e Tone-mapping ACES
    sky = max(sky * max(uExposure, 0.0), vec3(0.0));
    sky = clamp((sky * (2.51 * sky + 0.03)) / (sky * (2.43 * sky + 0.59) + 0.14), vec3(0.0), vec3(1.0));
    sky = pow(sky, vec3(1.0 / 2.2));

    // Cor do chão abaixo do horizonte
    float groundMix = t < 0.0 ? smoothstep(0.0, 0.035, -t) : 0.0;
    sky = mix(sky, uSkyBottom, groundMix);

    fragColor = vec4(sky, 1.0);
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
        m_sCameraPos  = glGetUniformLocation(m_SkyProg, "uCameraPos");
        m_sSkyTop     = glGetUniformLocation(m_SkyProg, "uSkyTop");
        m_sSkyHorizon = glGetUniformLocation(m_SkyProg, "uSkyHorizon");
        m_sSkyBottom  = glGetUniformLocation(m_SkyProg, "uSkyBottom");
        m_sSunDir     = glGetUniformLocation(m_SkyProg, "uSunDir");
        m_sSunColor   = glGetUniformLocation(m_SkyProg, "uSunColor");
        m_sSunSize    = glGetUniformLocation(m_SkyProg, "uSunSize");
        m_sSunEnabled = glGetUniformLocation(m_SkyProg, "uSunEnabled");
        m_sSunIntensity = glGetUniformLocation(m_SkyProg, "uSunIntensity");
        m_sSunDiscIntensity = glGetUniformLocation(m_SkyProg, "uSunDiscIntensity");
        m_sTurbidity = glGetUniformLocation(m_SkyProg, "uTurbidity");
        m_sRayleigh = glGetUniformLocation(m_SkyProg, "uRayleigh");
        m_sMie = glGetUniformLocation(m_SkyProg, "uMie");
        m_sMieG = glGetUniformLocation(m_SkyProg, "uMieG");
        m_sExposure = glGetUniformLocation(m_SkyProg, "uExposure");
        m_sAmbient = glGetUniformLocation(m_SkyProg, "uAmbient");
        m_sCloudsEnabled = glGetUniformLocation(m_SkyProg, "uCloudsEnabled");
        m_sCloudCoverage = glGetUniformLocation(m_SkyProg, "uCloudCoverage");
        m_sCloudSharpness = glGetUniformLocation(m_SkyProg, "uCloudSharpness");
        m_sCloudScale = glGetUniformLocation(m_SkyProg, "uCloudScale");
        m_sCloudSpeed = glGetUniformLocation(m_SkyProg, "uCloudSpeed");
        m_sCloudOpacity = glGetUniformLocation(m_SkyProg, "uCloudOpacity");
        m_sCloudAltitude = glGetUniformLocation(m_SkyProg, "uCloudAltitude");
        m_sCloudTime = glGetUniformLocation(m_SkyProg, "uCloudTime");
        m_sCloudQuality = glGetUniformLocation(m_SkyProg, "uCloudQuality");
    m_sCloudWind = glGetUniformLocation(m_SkyProg, "uCloudWind");
    m_sCloudThickness = glGetUniformLocation(m_SkyProg, "uCloudThickness");
    m_sCloudAbsorption = glGetUniformLocation(m_SkyProg, "uCloudAbsorption");
    m_sCloudIntensity = glGetUniformLocation(m_SkyProg, "uCloudIntensity");
    m_sCirrusEnabled = glGetUniformLocation(m_SkyProg, "uCirrusEnabled");
    m_sCirrusCoverage = glGetUniformLocation(m_SkyProg, "uCirrusCoverage");
    m_sCirrusThickness = glGetUniformLocation(m_SkyProg, "uCirrusThickness");
    m_sCirrusAbsorption = glGetUniformLocation(m_SkyProg, "uCirrusAbsorption");
    m_sCirrusIntensity = glGetUniformLocation(m_SkyProg, "uCirrusIntensity");
    m_sCirrusScale = glGetUniformLocation(m_SkyProg, "uCirrusScale");
    m_sCirrusSpeed = glGetUniformLocation(m_SkyProg, "uCirrusSpeed");
        m_sStarsEnabled = glGetUniformLocation(m_SkyProg, "uStarsEnabled");
        m_sStarIntensity = glGetUniformLocation(m_SkyProg, "uStarIntensity");
    }

    m_ShadersReady = true;
    return true;
}

void GPURenderer3D::DestroyShaders() {
    if (m_MeshProg) { glDeleteProgram(m_MeshProg); m_MeshProg = 0; }
    if (m_GridProg) { glDeleteProgram(m_GridProg); m_GridProg = 0; }
    if (m_SkyProg)  { glDeleteProgram(m_SkyProg);  m_SkyProg  = 0; }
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
    const Color& bottom = m_SkySettings.groundColor;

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

    glUniform3f(m_sCameraPos, camera.position.x, camera.position.y, camera.position.z);
    glUniform3f(m_sSkyTop, top.r, top.g, top.b);
    glUniform3f(m_sSkyHorizon, horizon.r, horizon.g, horizon.b);
    glUniform3f(m_sSkyBottom, bottom.r, bottom.g, bottom.b);
    glUniform3f(m_sSunDir, sunDir.x, sunDir.y, sunDir.z);
    glUniform3f(m_sSunColor, sunColor.r, sunColor.g, sunColor.b);
    glUniform1f(m_sSunSize, SunDiscAngularRadius);
    glUniform1i(m_sSunEnabled, m_SkySettings.enableSunDisc ? 1 : 0);
    glUniform1f(m_sSunIntensity, m_SkySettings.sunIntensity);
    glUniform1f(m_sSunDiscIntensity, m_SkySettings.sunDiscIntensity);
    glUniform1f(m_sTurbidity, m_SkySettings.turbidity);
    glUniform1f(m_sRayleigh, m_SkySettings.rayleigh);
    glUniform1f(m_sMie, m_SkySettings.mie);
    glUniform1f(m_sMieG, m_SkySettings.mieDirectionalG);
    glUniform1f(m_sExposure, m_SkySettings.exposure);
    glUniform1f(m_sAmbient, m_SkySettings.ambientIntensity);
    glUniform1i(m_sCloudsEnabled, m_SkySettings.enableClouds ? 1 : 0);
    glUniform1f(m_sCloudCoverage, m_SkySettings.cloudCoverage);
    glUniform1f(m_sCloudSharpness, m_SkySettings.cloudSharpness);
    glUniform1f(m_sCloudScale, m_SkySettings.cloudScale);
    glUniform1f(m_sCloudSpeed, m_SkySettings.cloudSpeed);
    glUniform1f(m_sCloudOpacity, m_SkySettings.cloudOpacity);
    glUniform1f(m_sCloudAltitude, m_SkySettings.cloudAltitude);
    glUniform1f(m_sCloudTime, m_SkySettings.cloudTime);
    glUniform1i(m_sCloudQuality, static_cast<int>(m_SkySettings.cloudQuality));
    const float windAngle = m_SkySettings.cloudWindDirection;
    glUniform2f(m_sCloudWind, std::sin(windAngle), -std::cos(windAngle));
    glUniform1f(m_sCloudThickness, m_SkySettings.cloudThickness);
    glUniform1f(m_sCloudAbsorption, m_SkySettings.cloudAbsorption);
    glUniform1f(m_sCloudIntensity, m_SkySettings.cloudIntensity);
    glUniform1i(m_sCirrusEnabled, m_SkySettings.enableCirrus ? 1 : 0);
    glUniform1f(m_sCirrusCoverage, m_SkySettings.cirrusCoverage);
    glUniform1f(m_sCirrusThickness, m_SkySettings.cirrusThickness);
    glUniform1f(m_sCirrusAbsorption, m_SkySettings.cirrusAbsorption);
    glUniform1f(m_sCirrusIntensity, m_SkySettings.cirrusIntensity);
    glUniform1f(m_sCirrusScale, m_SkySettings.cirrusScale);
    glUniform1f(m_sCirrusSpeed, m_SkySettings.cirrusSpeed);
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

    // Build line vertex buffer on CPU (cheap — just 2 floats per endpoint)
    std::vector<float> lines;
    lines.reserve(512 * 6);

    const auto addLine = [&](float x0, float z0, float x1, float z1) {
        lines.push_back(x0); lines.push_back(0.0f); lines.push_back(z0);
        lines.push_back(x1); lines.push_back(0.0f); lines.push_back(z1);
    };

    for (float x = minX; x <= maxX; x += spacing) {
        const float distFade = 1.0f / (1.0f + std::abs(x - camX) * 0.035f);
        if (distFade < 0.01f) continue;
        addLine(x, minZ, x, maxZ);
    }
    for (float z = minZ; z <= maxZ; z += spacing) {
        const float distFade = 1.0f / (1.0f + std::abs(z - camZ) * 0.035f);
        if (distFade < 0.01f) continue;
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

    glUseProgram(m_GridProg);
    glUniformMatrix4fv(m_gVP, 1, GL_FALSE, vpF);
    glUniform4f(m_gColor, color.r, color.g, color.b, color.a);

    glDisable(GL_CULL_FACE);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lines.size() / 3));
    glEnable(GL_CULL_FACE);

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
        glDisable(GL_CULL_FACE);
        glDrawArrays(GL_LINES, 0, 2);
        glEnable(GL_CULL_FACE);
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
        glDisable(GL_CULL_FACE);
        glDrawArrays(GL_LINES, 0, 2);
        glEnable(GL_CULL_FACE);
        glBindVertexArray(0);
        glDeleteVertexArrays(1, &av);
        glDeleteBuffers(1, &ab);
    }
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
