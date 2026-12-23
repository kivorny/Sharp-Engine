#include "Engine/3D/Renderer/GPURenderer3D.hpp"

// Nota de atribuicao (agua): o modelo de sombreamento da agua
// (L = Fr * (Ls + La) + Ft * Lu, Fresnel completo, luz subaquatica com
// absorcao) foi adaptado de kentril0/WaterSurfaceRendering
// (https://github.com/kentril0/WaterSurfaceRendering, Copyright (c) 2022
// Martin Smutny, licenca MIT). O FFT em CPU (FFTW + AVX + OpenMP) e o
// Vulkan da referencia foram descartados: a Sharp Engine e OpenGL ES 3.0
// e Android primeiro, sem libs externas novas — as ondas continuam sendo
// Gerstner analitico multi-escala, e a espuma e propria da engine.

#include <algorithm>
#include <utility>
#include <cmath>
#include <string>
#include <vector>

#if defined(ANDROID) || defined(__ANDROID__) || defined(SHARP_HAS_GLES3)
#define SHARP_GPU_RENDERER_AVAILABLE 1
#include <GLES3/gl3.h>
#include <android/log.h>
#include <cstddef>
#else
#define SHARP_GPU_RENDERER_AVAILABLE 0
#endif

#if SHARP_GPU_RENDERER_AVAILABLE
#define LOG_TAG "GPURenderer3D"
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {
// Filtro linear + wrap: mesmo bloco repetido em toda textura criada aqui.
void SetLinearTextureParams(GLint wrap) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
}
} // namespace
#endif

namespace Sharp::Renderer {

#if !SHARP_GPU_RENDERER_AVAILABLE

GPURenderer3D::GPURenderer3D() = default;
GPURenderer3D::~GPURenderer3D() = default;
bool GPURenderer3D::Begin(int, int) { return false; }
void GPURenderer3D::End() {}
void GPURenderer3D::QueueMeshRelease(const Geometry::Mesh3D&) {}
void GPURenderer3D::QueueMaterialTextureRelease(
    const std::shared_ptr<Texture2D>&) {}
std::size_t GPURenderer3D::GetMeshMemoryUsage(const Geometry::Mesh3D&) const noexcept {
    return 0;
}
void GPURenderer3D::Clear(const Color&) {}
void GPURenderer3D::SetLightDirection(const Math::Vector3& direction) noexcept {
    const float length = direction.Length();
    m_LightDirection = length > 1e-6f ? direction / length : Math::Vector3(0.0f, -1.0f, 0.0f);
}
void GPURenderer3D::SetShadowStrength(float strength) noexcept {
    if (std::isfinite(strength)) m_ShadowStrength = std::clamp(strength, 0.0f, 2.0f);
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
void GPURenderer3D::DrawMeshPart(const Geometry::Mesh3D&, const Math::Matrix4x4&,
                                 const Camera3D&, const Material3D&, size_t, size_t) {}
void GPURenderer3D::DrawWater(const Math::Vector3&, float, float, const Color&,
                              float, float, float, const Camera3D&) {}
void GPURenderer3D::DrawWater(const Math::Vector3&, float, float, const Color&, const Color&,
                              float, float, float, float, float, float, const Camera3D&) {}
void GPURenderer3D::DrawWater(const Math::Vector3&, float, float, const Color&, const Color&,
                              float, float, float, float, float,
                              const Math::Vector3&, float, float, const Camera3D&) {}
void GPURenderer3D::AddWaterRipple(const Math::Vector3&, float, float, float, float, float, float) noexcept {}
void GPURenderer3D::ClearWaterRipples() noexcept {}
void GPURenderer3D::SetWaterBodies(const float*, int) noexcept {}
void GPURenderer3D::SetWaterBodyFoam(const float*, int) noexcept {}
void GPURenderer3D::SetWaterBodyMotion(const float*, int) noexcept {}
void GPURenderer3D::SetWaterDepth(float) noexcept {}
void GPURenderer3D::SetWaterEffects(int, bool, bool) noexcept {}
bool GPURenderer3D::BeginPlanarReflection(float, const Camera3D&, Camera3D&, float) { return false; }
void GPURenderer3D::EndPlanarReflection() {}
int GPURenderer3D::GetWaterRippleCount(float) const noexcept { return 0; }
int GPURenderer3D::GetWaterDropCount(float) const noexcept { return 0; }
void GPURenderer3D::DrawShadow(const Geometry::Mesh3D&, const Math::Matrix4x4&,
                               const Camera3D&, float, float) {}
void GPURenderer3D::RenderShadowMaps(const std::vector<ShadowCaster3D>&,
                                    const Camera3D&) {}
void GPURenderer3D::DrawGrid(const Camera3D&, float, const Color&) {}
void GPURenderer3D::DrawLine3D(const Math::Vector3&, const Math::Vector3&,
                               const Camera3D&, const Color&) {}
void GPURenderer3D::SetPointLights(const std::vector<PointLight3D>& lights) {
    m_PointLights.clear();
    for (const auto& light : lights) {
        if (static_cast<int>(m_PointLights.size()) >= kMaxPointLights) break;
        m_PointLights.push_back(light);
    }
}
void GPURenderer3D::DrawBillboard(const Texture2D&, const Math::Vector3&, float,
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
layout(location = 4) in vec3 aTangent;
layout(location = 5) in vec3 aBitangent;

uniform mat4 uMVP;
uniform mat4 uVP;
uniform mat4 uModel;
uniform mat4 uNormalMat;
uniform vec3 uLightDir;
uniform mat4 uLightVP;
uniform mat4 uSpotLightVP;

out vec3 vWorldPos;
out vec4 vSunShadowCoord;
out vec4 vSpotShadowCoord;
out vec3 vNormal;
out vec3 vTangent;
out vec3 vBitangent;
out vec4 vColor;
out vec2 vUV;

void main() {
    vec4 worldPos = uModel * vec4(aPosition, 1.0);
    vNormal   = normalize(mat3(uNormalMat) * aNormal);
    vTangent  = normalize(mat3(uModel) * aTangent);
    vBitangent = normalize(mat3(uModel) * aBitangent);
    vColor    = aColor;
    vUV       = aTexCoord;
    vWorldPos = worldPos.xyz;
    vSunShadowCoord = uLightVP * worldPos;
    vSpotShadowCoord = uSpotLightVP * worldPos;
    gl_Position = uMVP * vec4(aPosition, 1.0);
}
)GLSL";

static const char* kShadowVert = R"GLSL(#version 300 es
layout(location = 0) in vec3 aPosition;
uniform mat4 uModel;
uniform mat4 uLightVP;
void main() {
    gl_Position = uLightVP * uModel * vec4(aPosition, 1.0);
}
)GLSL";

static const char* kShadowFrag = R"GLSL(#version 300 es
precision highp float;
void main() {}
)GLSL";

// ── Mesh fragment shader (Blinn-Phong + PBR lite) ────────────
static const char* kMeshFrag = R"GLSL(#version 300 es
precision highp float;

in vec3 vWorldPos;
in vec4 vSunShadowCoord;
in vec4 vSpotShadowCoord;
in vec3 vNormal;
in vec3 vTangent;
in vec3 vBitangent;
in vec4 vColor;
in vec2 vUV;

uniform vec4  uAlbedo;
uniform float uMetallic;
uniform float uRoughness;
uniform float uSpecular;
uniform float uEmissive;
uniform sampler2D uAlbedoMap;
uniform sampler2D uMetallicMap;
uniform sampler2D uRoughnessMap;
uniform sampler2D uNormalMap;
uniform sampler2D uAOMap;
uniform sampler2D uEmissiveMap;
uniform int uHasAlbedoMap;
uniform int uHasMetallicMap;
uniform int uHasRoughnessMap;
uniform int uHasNormalMap;
uniform int uHasAOMap;
uniform int uHasEmissiveMap;
uniform vec2 uUVTiling;
uniform vec2 uUVOffset;
uniform float uNormalScale;
uniform float uAO;

uniform vec3  uLightDir;
uniform vec3  uLightColor;
uniform vec3  uCameraPos;
uniform float uAmbient;
uniform float uDiffuse;
uniform float uSpecStr;
uniform float uShininess;

// Luzes de ponto/cone dos nodes Light3D (poste, lâmpada): até 8.
// uPointLightColor já carrega a intensidade (cor * intensidade).
// uPointLightCosAngle <= -1.5 = ponto (sem cone); senão é o cosseno
// do meio-ângulo do cone do spot.
uniform int   uPointLightCount;
uniform vec3  uPointLightPos[8];
uniform vec3  uPointLightColor[8];
uniform float uPointLightRange[8];
uniform vec3  uPointLightDir[8];
uniform float uPointLightCosAngle[8];

uniform int   uFogEnabled;
uniform vec3  uFogColor;
uniform float uFogStart;
uniform float uFogEnd;
uniform float uFogDensity;

uniform int   uToneMapping;
uniform float uExposure;
uniform int   uGammaEnabled;
uniform float uGamma;
uniform sampler2D uShadowMap;
uniform sampler2D uSpotShadowMap;
uniform int uSunShadowEnabled;
uniform int uSpotShadowEnabled;
uniform float uShadowStrength;
uniform float uShadowTexelWorld;
uniform int uShadowedPointLightIndex;
uniform mat4 uLightVP;
// Reflexo planar: corta o que esta abaixo do plano da agua.
uniform int uClipBelowPlane;
uniform float uClipPlaneY;

out vec4 fragColor;

// ACES filmic tone map
float aces(float x) {
    x = max(0.0, x);
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

uniform highp int uWaterFx;
uniform float uWaterCaustics;
uniform float uWaterTime;
uniform vec3 uWaterBoxMin;
uniform vec3 uWaterBoxMax;
uniform vec3 uWaterWave;
uniform vec3 uWaterDeep;
uniform vec3 uWaterShallow;
// Luz focada pelas ondas (mesmo bloco no shader dos objetos e no da agua).
// wave = velocidade, escala, altura das ondas do no de agua.
float wlHash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float wlNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(wlHash(i), wlHash(i + vec2(1.0, 0.0)), f.x),
               mix(wlHash(i + vec2(0.0, 1.0)), wlHash(i + vec2(1.0)), f.x), f.y);
}
float waterLight(vec2 xz, float t, vec3 wave, float sharp) {
    // Inclinacao das ondas reais entorta o padrao: a luz anda com a agua.
    vec2 slope = vec2(0.0);
    vec4 w[3] = vec4[3](vec4(0.95, -0.55, 4.1, 1.15), vec4(-0.80, 0.35, 2.7, 1.21),
                        vec4(0.20, -1.00, 1.8, 1.33));
    for (int i = 0; i < 3; ++i) {
        float k = 6.2831853 * max(wave.y, 0.05) / w[i].z;
        vec2 d = normalize(w[i].xy);
        float c = sqrt(9.8 / k) * wave.x * 0.85 * w[i].w;
        slope += d * cos(k * (dot(d, xz) - c * t));
    }
    vec2 q = xz + slope * (0.08 + 0.35 * clamp(wave.z, 0.0, 1.0));
    float a = wlNoise(q * 1.5 + vec2(t * 0.45, t * 0.2) * wave.x);
    float b = wlNoise(q * 2.3 - vec2(t * 0.25, t * 0.5) * wave.x);
    return pow(clamp(1.0 - abs(a + b - 1.0), 0.0, 1.0), sharp);
}
// Absorcao por canal (Beer-Lambert): o vermelho some primeiro.
vec3 waterAbsorb(vec3 deep) {
    vec3 hue = deep / max(max(deep.r, max(deep.g, deep.b)), 0.05);
    return vec3(0.045) + (vec3(1.0) - hue) * 0.22;
}


float shadowVisibility(vec4 shadowCoord, sampler2D shadowMap,
                      vec3 normal, vec3 lightDirection) {
    if (shadowCoord.w <= 0.0) return 1.0;
    vec3 projected = shadowCoord.xyz / shadowCoord.w;
    projected = projected * 0.5 + 0.5;
    if (projected.z <= 0.0 || projected.z >= 1.0 ||
        projected.x <= 0.0 || projected.x >= 1.0 ||
        projected.y <= 0.0 || projected.y >= 1.0) return 1.0;

    float bias = max(0.00035 * (1.0 - max(dot(normal, lightDirection), 0.0)),
                     0.00010);
    vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0));
    // Penumbra cresce com a distancia ao bloqueador: contato nitido,
    // sombra distante mais suave, sem custo alem dos mesmos 9 taps.
    // Taps em disco de Poisson (nao grade 3x3 alinhada): a grade com
    // NEAREST desenhava quadrados visiveis na sombra; disco + filtro
    // LINEAR na textura de profundidade dissolve a borda.
    float centerDepth = texture(shadowMap, projected.xy).r;
    float blockerGap = max(projected.z - bias - centerDepth, 0.0);
    float radius = clamp(0.75 + blockerGap * 45.0, 0.75, 2.2);
    const vec2 kPoisson[9] = vec2[9](
        vec2(0.0, 0.0), vec2(0.94, 0.34), vec2(-0.94, -0.34),
        vec2(0.34, -0.94), vec2(-0.34, 0.94), vec2(0.71, 0.71),
        vec2(-0.71, 0.71), vec2(0.71, -0.71), vec2(-0.71, -0.71));
    float visibility = 0.0;
    for (int i = 0; i < 9; ++i) {
        float closestDepth = texture(shadowMap,
            projected.xy + kPoisson[i] * texel * radius).r;
        visibility += projected.z - bias <= closestDepth ? 1.0 : 0.0;
    }
    visibility /= 9.0;
    // Some na borda do mapa em vez de cortar a sombra numa linha reta.
    vec2 border = smoothstep(vec2(0.0), vec2(0.035), projected.xy) *
                  smoothstep(vec2(0.0), vec2(0.035), 1.0 - projected.xy);
    return mix(1.0, visibility, border.x * border.y);
}

void main() {
    if (uClipBelowPlane == 1 && vWorldPos.y < uClipPlaneY - 0.02) discard;
    vec3 N = normalize(vNormal);
    vec3 L = normalize(-uLightDir);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 H = normalize(L + V + vec3(0.00001));

    vec2 texUV = vUV * uUVTiling + uUVOffset;
    vec4 base = vColor * uAlbedo;
    if (uHasAlbedoMap != 0) base *= texture(uAlbedoMap, texUV);
    if (uHasNormalMap != 0) {
        vec3 T = vTangent - N * dot(N, vTangent);
        if (dot(T, T) < 0.000001) {
            T = abs(N.y) < 0.999
                ? cross(vec3(0.0, 1.0, 0.0), N)
                : cross(vec3(1.0, 0.0, 0.0), N);
        }
        T = normalize(T);
        float handedness = sign(dot(cross(N, T), vBitangent));
        if (abs(handedness) < 0.5) handedness = 1.0;
        vec3 B = normalize(cross(N, T)) * handedness;
        vec3 tangentNormal = texture(uNormalMap, texUV).xyz * 2.0 - 1.0;
        tangentNormal.xy *= uNormalScale;
        N = normalize(mat3(T, B, N) * tangentNormal);
    }

    float nDotL = max(dot(N, L), 0.0);
    float nDotV = max(dot(N, V), 0.001);
    float nDotH = max(dot(N, H), 0.0);
    float vDotH = max(dot(V, H), 0.0);
    float roughnessSample = uHasRoughnessMap != 0
        ? texture(uRoughnessMap, texUV).r : 1.0;
    float metallicSample = uHasMetallicMap != 0
        ? texture(uMetallicMap, texUV).r : 1.0;
    float roughness = clamp(uRoughness * roughnessSample, 0.04, 1.0);
    float metallic = clamp(uMetallic * metallicSample, 0.0, 1.0);
    float aoSample = uHasAOMap != 0 ? texture(uAOMap, texUV).r : 1.0;
    float ao = pow(mix(1.0, aoSample, clamp(uAO, 0.0, 1.0)), 1.4);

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

    // Iluminacao adaptada da cena de referencia do Theo (sol quente
    // forte + preenchimento frio oposto + ambiente hemisferico):
    // ceu azul frio em cima, chao azul-escuro embaixo, AO com curva.
    float hemiWeight = smoothstep(-1.0, 1.0, N.y);
    vec3 skyAmbient = vec3(0.42, 0.60, 1.05);
    vec3 groundAmbient = vec3(0.05, 0.06, 0.11);
    vec3 hemisphere = mix(groundAmbient, skyAmbient, hemiWeight);
    vec3 ambient = base.rgb * uAmbient * hemisphere * 0.85 * ao;
    vec3 sunTint = vec3(1.06, 0.90, 0.72);
    vec3 fillDir = normalize(vec3(-L.x, 0.45, -L.z) + vec3(0.00001));
    vec3 fillColor = vec3(0.25, 0.45, 0.95);
    float nDotFill = max(dot(N, fillDir), 0.0);
    // Normal offset em texels do mapa (antes fixo 0.045 m: com o
    // frustum antigo era < meio texel, acne/bloco; agora acompanha
    // o tamanho real do texel sem descolar a sombra do contato).
    vec4 sunCoordOffset = uLightVP * vec4(
        vWorldPos + N * (uShadowTexelWorld * 1.5), 1.0);
    float sunVisibility = uSunShadowEnabled != 0
        ? shadowVisibility(sunCoordOffset, uShadowMap, N, L) : 1.0;
    sunVisibility = mix(1.0, sunVisibility,
                        clamp(uShadowStrength, 0.0, 1.0));
    // Sol some suave no horizonte.
    float sunHeightFade = smoothstep(-0.03, 0.10, L.y);
    vec3 direct = (diffuse + specular * uSpecStr) *
                  nDotL * uDiffuse * uLightColor * sunTint * 1.15 *
                  sunVisibility * sunHeightFade;
    // Reflexo nitido do sol (pico estreito) por cima do GGX.
    direct += uLightColor * sunTint * pow(nDotH, 420.0) * 1.2 *
              (1.0 - roughness) * uSpecStr * sunVisibility *
              sunHeightFade;
    // Bounce frio do lado oposto ao sol: levanta a sombra sem lavar,
    // sem sombra propria (e luz rebatida do ambiente).
    vec3 fill = base.rgb / 3.14159265 * nDotFill * fillColor * 0.55 *
                ao * mix(0.10, 0.65, sunHeightFade);
    // Contato: dentro da sombra o ambiente tambem cai um pouco,
    // assentando o objeto no chao em vez de flutuar iluminado.
    ambient *= mix(0.52, 1.0, sunVisibility);
    // Rim duplo: quente do lado do sol, frio do lado do fill.
    float rimBase = 1.0 - nDotV;
    vec3 rim = (uLightColor * sunTint * pow(rimBase, 2.0) * nDotL *
                    sunVisibility * sunHeightFade * 0.30 +
                fillColor * pow(rimBase, 5.0) * nDotFill * 0.45) *
               (0.35 + 0.65 * (1.0 - roughness)) * 0.35;
    // Luzes de ponto/cone dos Light3D: difusa + brilho de Blinn, com
    // atenuação por distância (1 na lâmpada, 0 no alcance) e cone
    // suave no spot. Mesma matemática do SoftwareRenderer3D.
    vec3 pointLight = vec3(0.0);
    for (int i = 0; i < 8; ++i) {
        if (i >= uPointLightCount) break;
        vec3 toLight = uPointLightPos[i] - vWorldPos;
        float dist = length(toLight);
        if (dist < 0.001 || dist >= uPointLightRange[i]) continue;
        vec3 Lp = toLight / dist;
        float t = dist / uPointLightRange[i];
        float atten = 1.0 - t * t * (3.0 - 2.0 * t);
        atten *= atten;
        if (uPointLightCosAngle[i] > -1.5) {
            float cosA = dot(-Lp, uPointLightDir[i]);
            float cosInner = uPointLightCosAngle[i] +
                (1.0 - uPointLightCosAngle[i]) * 0.35;
            atten *= smoothstep(uPointLightCosAngle[i], cosInner, cosA);
        }
        float nDotLp = max(dot(N, Lp), 0.0);
        vec3 Hp = normalize(Lp + V + vec3(0.00001));
        float nDotHp = max(dot(N, Hp), 0.0);
        vec3 diffP = (1.0 - fresnel) * (1.0 - metallic) * base.rgb / 3.14159265 * nDotLp;
        vec3 specP = vec3(pow(nDotHp, uShininess)) * uSpecStr * nDotLp;
        float pointVisibility = uSpotShadowEnabled != 0 &&
            i == uShadowedPointLightIndex
            ? shadowVisibility(vSpotShadowCoord, uSpotShadowMap, N, Lp) : 1.0;
        pointVisibility = mix(1.0, pointVisibility,
                              clamp(uShadowStrength, 0.0, 1.0));
        pointLight += (diffP + specP) * atten * uPointLightColor[i] *
                      uDiffuse * pointVisibility;
    }
    vec3 emissive = base.rgb * uEmissive;
    if (uHasEmissiveMap != 0) {
        emissive += texture(uEmissiveMap, texUV).rgb * uEmissive;
    }
    vec3 lit = ambient + direct + fill + rim + pointLight + emissive;

    // Dentro do bloco de agua: caustics, escurecimento com a profundidade
    // e, com a camera mergulhada, a agua entre o olho e o objeto.
    if (uWaterFx > 0 && all(greaterThan(vWorldPos, uWaterBoxMin)) &&
        all(lessThan(vWorldPos, uWaterBoxMax))) {
        float below = uWaterBoxMax.y - vWorldPos.y;
        vec3 sun = L; // L aponta para o sol neste shader
        vec3 k = waterAbsorb(uWaterDeep);
        float day = smoothstep(-0.05, 0.25, sun.y);
        lit *= exp(-k * below * 0.5);
        if (uWaterCaustics > 0.5) {
            vec2 top = vWorldPos.xz + sun.xz / max(sun.y, 0.35) * below;
            float c = waterLight(top, uWaterTime, uWaterWave, max(8.0 - below, 3.0));
            lit += (base.rgb * 0.7 + 0.08) * uLightColor * c * day * exp(-below * 0.22) *
                   smoothstep(0.0, 0.25, below) * (0.35 + 0.65 * max(N.y, 0.0));
        }
        if (all(greaterThan(uCameraPos, uWaterBoxMin)) && all(lessThan(uCameraPos, uWaterBoxMax))) {
            vec3 t = exp(-k * length(uCameraPos - vWorldPos));
            vec3 fogColor = mix(uWaterDeep, uWaterShallow, 0.35) * mix(0.25, 0.9, day) *
                            exp(-k * (uWaterBoxMax.y - uCameraPos.y) * 0.4);
            lit = lit * t + fogColor * (vec3(1.0) - t);
        }
    }

    // Fog
    if (uFogEnabled != 0) {
        float dist = length(uCameraPos - vWorldPos);
        // Neblina de altura: mais densa embaixo, rala no alto, com
        // espalhamento para frente (brilho quente olhando pro sol,
        // o efeito dos feixes na referencia, sem marchar volume).
        float heightDens = mix(0.55, 1.35,
                               exp(-max(vWorldPos.y, 0.0) * 0.03));
        float fog = 1.0 - exp(-uFogDensity * heightDens *
                              max(0.0, dist - uFogStart));
        fog = clamp(fog, 0.0, 1.0);
        // Scattering do Claude: pow(sd,20)*1.8 na neblina.
        float forward = pow(max(dot(-V, L), 0.0), 20.0) * 1.8;
        vec3 fogColor = uFogColor + uLightColor * vec3(1.0, 0.78, 0.48) *
                        sunTint * forward * 0.30 * sunHeightFade;
        lit = mix(lit, fogColor, fog);
    }
    // Bloom aproximado sem passe extra: so o que passa do limiar
    // ganha um halo proporcional antes do ACES.
    float lum = dot(lit, vec3(0.299, 0.587, 0.114));
    lit += lit * smoothstep(1.1, 1.9, lum) * 0.18;

    // Tone mapping / gamma: o tonemap so comprime o HDR para 0..1 em
    // espaco linear, ainda precisa do gamma por cima para virar sRGB.
    // Antes o "else if" fazia os dois se excluirem, entao com os dois
    // ligados a imagem saia sem correção de gamma nenhuma (escura/errada).
    if (uToneMapping != 0) {
        lit = vec3(aces(lit.r * uExposure),
                   aces(lit.g * uExposure),
                   aces(lit.b * uExposure));
    }
    if (uGammaEnabled != 0) {
        float inv = 1.0 / uGamma;
        lit = pow(max(lit, vec3(0.0)), vec3(inv));
    }

    fragColor = vec4(clamp(lit, 0.0, 1.0), base.a);
}
)GLSL";

// ── Billboard (ícone 3D da lâmpada no viewport, frente e verso) ──
// Um quad com a textura do SVG da lâmpada, sempre de frente para a
// câmera e visível dos dois lados (o desenho desliga o culling).
// Pixels quase transparentes são descartados, então a lâmpada não
// fica com um quadrado branco ao redor.
static const char* kBillboardVert = R"GLSL(#version 300 es
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec2 aTexCoord;
uniform mat4 uMVP;
out vec2 vUV;
void main() {
    vUV = aTexCoord;
    gl_Position = uMVP * vec4(aPosition, 1.0);
}
)GLSL";

static const char* kBillboardFrag = R"GLSL(#version 300 es
precision highp float;
in vec2 vUV;
uniform sampler2D uTexture;
uniform vec4 uTint;
out vec4 fragColor;
void main() {
    vec4 tex = texture(uTexture, vUV);
    if (tex.a < 0.05) discard;
    fragColor = tex * uTint;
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
uniform float uTime;
out vec4 fragColor;

const float PI = 3.14159265;

float hash31(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float hash11(float p) {
    p = fract(p * 0.1031);
    p *= p + 33.33;
    p *= p + p;
    return fract(p);
}

// Ruido 1D suave e periodico usado para os feixes de luz em volta do sol.
float rayNoise(float x, float period) {
    float i = floor(x);
    float f = fract(x);
    float a = hash11(mod(i, period));
    float b = hash11(mod(i + 1.0, period));
    f = f * f * (3.0 - 2.0 * f);
    return mix(a, b, f);
}

// Henyey-Greenstein: espalhamento Mie (halo quente em volta do sol).
float phaseMie(float c, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * PI * pow(max(1.0 + g2 - 2.0 * g * c, 1e-4), 1.5));
}

void main() {
    vec4 ndcNear = vec4(vUV * 2.0 - 1.0, -1.0, 1.0);
    vec4 ndcFar  = vec4(vUV * 2.0 - 1.0,  1.0, 1.0);
    vec4 worldNear = uInvVP * ndcNear;
    vec4 worldFar  = uInvVP * ndcFar;
    worldNear /= worldNear.w;
    worldFar  /= worldFar.w;
    vec3 rayDir = normalize(worldFar.xyz - worldNear.xyz);

    vec3 sunDirection = length(uSunDir) > 0.0001 ? normalize(uSunDir) : vec3(0.35, 0.62, 0.42);
    float sunHeight = sunDirection.y;
    float dayFactor = smoothstep(-0.12, 0.12, sunHeight);
    float sunsetFactor = (1.0 - smoothstep(0.0, 0.45, abs(sunHeight))) * dayFactor;

    // Massa de ar: mais atmosfera perto do horizonte (horizonte claro e leitoso).
    float h = max(rayDir.y, 0.0);
    float airMass = 1.0 / (h + 0.15 * pow(h + 0.02, 0.35) + 0.02);
    airMass = min(airMass, 14.0);

    float t = clamp(rayDir.y, -1.0, 1.0);
    vec3 sky;
    if (t >= 0.0) {
        sky = mix(uSkyHorizon, uSkyTop, pow(t, 0.42));
        // brilho atmosferico no horizonte
        sky += uSkyHorizon * 0.035 * exp(-t * 12.0);
    } else {
        sky = mix(uSkyHorizon * 0.88, uSkyHorizon * 0.62, smoothstep(0.0, 0.35, -t));
    }

    float cosTheta = dot(rayDir, sunDirection);
    float sunDot = max(cosTheta, 0.0);

    // Rayleigh: azul profundo no alto, extincao avermelhada perto do sol no por do sol.
    float rayleighPhase = 0.75 * (1.0 + cosTheta * cosTheta);
    vec3 betaR = vec3(0.18, 0.42, 1.0);
    sky += betaR * rayleighPhase * uRayleigh * uSunIntensity * 0.035 * dayFactor;
    vec3 extinction = exp(-vec3(0.25, 0.55, 1.15) * airMass * 0.09 * (0.4 + sunsetFactor));
    vec3 sunsetTint = mix(vec3(1.0), vec3(1.25, 0.62, 0.32), sunsetFactor);
    sky = mix(sky, sky * extinction * sunsetTint * 1.9, sunsetFactor * exp(-max(t, 0.0) * 3.0));

    // Mie: halo quente e amplo em volta do sol.
    vec3 sunTint = mix(vec3(1.0, 0.93, 0.82), vec3(1.0, 0.55, 0.25), sunsetFactor);
    float mie = phaseMie(cosTheta, 0.76) * 0.07 + phaseMie(cosTheta, 0.93) * 0.025;
    sky += uSunColor * sunTint * mie * (0.6 + uSunGlare) * dayFactor;

    // Sol do Claude (scene_3.cpp, feito do zero por ele): cor quente
    // (1.0, 0.78, 0.48), halo largo pow(sd,6)*0.55 lavando o ceu de
    // quente em volta do sol e nucleo apertado pow(sd,900)*5.0.
    // Adaptado: mesmos expoentes, ganho ajustado para o ACES/exposicao
    // da Sharp e respeitando intensidade/glare do usuario.
    if (uSunEnabled != 0) {
        vec3 claudeSun = vec3(1.0, 0.78, 0.48) * uSunColor;
        claudeSun = mix(claudeSun, claudeSun * vec3(1.0, 0.62, 0.34), sunsetFactor);
        float sunGain = clamp(uSunIntensity * 0.2, 0.0, 1.6) * (0.45 + uSunGlare);
        float haloLargo = pow(sunDot, 6.0) * 0.55;
        // Espalhamento da neblina dele: pow(sd,20)*1.8, mais denso
        // perto do horizonte (densidade cai com a altura).
        float scattering = pow(sunDot, 20.0) * 1.8 *
                           (0.35 + 0.65 * exp(-max(t, 0.0) * 2.5));
        float nucleo = pow(sunDot, 900.0) * 5.0;
        sky += claudeSun * (haloLargo + scattering * 0.22 + nucleo * 0.35) *
               sunGain * dayFactor;
    }

    // Noite: escurece e mostra estrelas.
    sky *= mix(0.08, 1.0, dayFactor);
    if (uStarsEnabled != 0 && uStarIntensity > 0.001 && rayDir.y > 0.0) {
        vec3 starCell = floor(rayDir * 550.0);
        float starVal = hash31(starCell);
        float twinkle = 0.6 + 0.4 * hash31(starCell + 17.0);
        float starLight = smoothstep(0.9985, 0.9998, starVal) * uStarIntensity *
                          smoothstep(0.0, 0.25, rayDir.y) * twinkle;
        sky += vec3(0.8, 0.9, 1.0) * starLight * (1.0 - dayFactor * 0.85);
    }

    float angle = acos(clamp(cosTheta, -1.0, 1.0));
    float sunR = max(uSunSize, 0.001);


    // Feixe volumetrico LOCALIZADO (referencia do Theo: luz do sol
    // entrando pela abertura de uma caverna). Nao e um glow radial na
    // tela toda: e um cone estreito em volta da direcao do sol, com
    // faixas claras e escuras dentro dele, para dar para diferenciar
    // onde a luz entra e onde fica a sombra. Fora do cone, zero luz.
    // Antes os feixes cobriam o ceu todo: alcance exp(-angle / ~1.0)
    // ainda valia ~0.6 a 30 graus do sol, ganho 1.5 + halo 0.5 com
    // intensidade 0.85 — a tela inteira virava branco em ~2 s e a
    // agua sumia. Agora a contribuicao total tem teto fixo e o feixe
    // some por completo fora do cone, nao importa o valor do slider.
    if (uGodRaysEnabled != 0 && sunHeight > -0.1) {
        vec3 up = abs(sunDirection.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
        vec3 axisX = normalize(cross(up, sunDirection));
        vec3 axisY = cross(sunDirection, axisX);
        vec3 local = rayDir - sunDirection * cosTheta;
        float azimuth = atan(dot(local, axisY), dot(local, axisX)); // -PI..PI
        float a = azimuth / (2.0 * PI) + 0.5;

        // Cone do feixe: raio angular de ~0.37 rad (~21 graus). A borda
        // e suave, mas a transicao luz -> sombra acontece numa faixa
        // curta, nao num degrade que cobre o ceu todo.
        float shaftRadius = sunR * 6.0 + 0.10;
        float inShaft = 1.0 - smoothstep(shaftRadius * 0.55, shaftRadius, angle);
        // O feixe comeca na borda do disco solar, nao por cima dele.
        float startFade = smoothstep(sunR * 0.9, sunR * 2.2, angle);
        float horizonFade = smoothstep(-0.08, 0.06, rayDir.y);
        float sunFade = smoothstep(-0.1, 0.15, sunHeight);

        // Faixas de luz e sombra dentro do feixe: poucas faixas largas,
        // alongadas na direcao radial (o padrao varia com o azimute e
        // quase nada com o angulo), com contraste forte — faixas escuras
        // chegam perto de zero e as claras perto de um, como na caverna.
        // Giram bem devagar com o tempo para o ceu parecer vivo.
        float streaks = rayNoise(a * 7.0 + uTime * 0.012, 7.0) * 0.50 +
                        rayNoise(a * 13.0 - uTime * 0.008 + 5.0, 13.0) * 0.30 +
                        rayNoise(a * 29.0 + uTime * 0.02 + 3.0, 29.0) * 0.20;
        streaks = smoothstep(0.30, 0.75, streaks);
        // O feixe se dispersa devagar ao se afastar do sol.
        float alongFade = exp(-angle / (shaftRadius * 1.4));
        // Raios crepusculares: no fim de tarde os feixes ficam mais longos
        // e mais quentes.
        alongFade = mix(alongFade, exp(-angle / (shaftRadius * 2.2)), sunsetFactor);

        // Poeira no ar dentro do feixe: brilho fino, animado devagar,
        // que so existe onde o feixe existe — fora dele, zero.
        float dust = rayNoise(a * 47.0 + uTime * 0.004, 47.0) * 0.6 +
                     rayNoise(a * 91.0 + uTime * 0.006 + 11.0, 91.0) * 0.4;
        dust = smoothstep(0.55, 0.95, dust) * 0.18;

        float shaftLight = (streaks * 0.85 + dust) * inShaft * startFade *
                           horizonFade * sunFade * alongFade;
        // Trava de seguranca: o feixe nunca soma mais que 0.45 em espaco
        // linear, antes da exposicao e do ACES — sem whiteout, e a agua
        // e a cena continuam visiveis fora do feixe.
        shaftLight = min(shaftLight * uGodRaysIntensity, 0.45);
        sky += uSunColor * sunTint * shaftLight;
    }

    // Disco solar com escurecimento de borda real e bloom.
    // O pico do disco fica abaixo do ponto em que o ACES achata tudo
    // para branco, para o gradiente centro -> borda continuar visivel;
    // antes o fator 1.6 * (0.55 + 0.45 * limb) saturava e o disco
    // parecia um circulo chapado.
    if (uSunEnabled != 0) {
        float edge = max(fwidth(angle), 0.0005);
        float disc = 1.0 - smoothstep(sunR - edge, sunR + edge, angle);
        float r = clamp(angle / sunR, 0.0, 1.0);
        float mu = sqrt(max(1.0 - r * r, 0.0));
        // Leve tremulacao do ar sobre o disco (cintilacao atmosferica).
        mu *= 0.97 + 0.03 * rayNoise(r * 40.0 + uTime * 0.6, 40.0);
        vec3 limb = pow(vec3(mu), vec3(0.40, 0.50, 0.65)); // borda mais avermelhada
        // Extincao atmosferica real: perto do horizonte o disco atravessa
        // muito mais ar, perde o azul e o verde e fica laranja/vermelho.
        float sunH = max(sunHeight, 0.0);
        float sunAirMass = min(1.0 / (sunH + 0.15 * pow(sunH + 0.02, 0.35) + 0.02), 14.0);
        vec3 discExt = exp(-vec3(0.02, 0.06, 0.14) * sunAirMass);
        vec3 discColor = mix(vec3(1.0, 0.97, 0.92), vec3(1.0, 0.62, 0.32), sunsetFactor) * discExt *
                         max(uSunDiscIntensity, 0.0) * 1.05 * (0.30 + 0.70 * limb);
        // Corona do disco: so o termo proximo e forte; os termos largos
        // foram cortados (0.32 -> 0.16 e 0.10 -> 0.04) porque, somados
        // aos raios, eles lavavam o ceu em volta do sol ate virar branco.
        float bloom = exp(-pow(angle / (sunR * 2.2), 2.0)) * 0.9 +
                      exp(-angle / (sunR * 8.0)) * 0.16 +
                      exp(-angle / (sunR * 18.0)) * 0.04;
        sky += uSunColor * sunTint * bloom * (0.35 + uSunGlare * 0.5) * dayFactor;
        sky = mix(sky, discColor, disc * smoothstep(-0.03, 0.01, rayDir.y));
    }

    sky = max(sky * max(uExposure, 0.0), vec3(0.0));
    // ACES filmico
    sky = clamp((sky * (2.51 * sky + 0.03)) / (sky * (2.43 * sky + 0.59) + 0.14), vec3(0.0), vec3(1.0));
    sky = pow(sky, vec3(1.0 / 2.2));
    // dithering para evitar faixas no degrade
    sky += (hash31(vec3(gl_FragCoord.xy, 1.0)) - 0.5) / 255.0;

    fragColor = vec4(sky, 1.0);
}
)GLSL";

static const char* kWaterVert = R"GLSL(#version 300 es
precision highp float;
layout(location = 0) in vec2 aPosition;
uniform mat4 uVP;
uniform vec3 uPosition;
uniform vec2 uSize;
uniform float uDepth;
uniform float uWaveSpeed;
uniform float uWaveHeight;
uniform float uWaveScale;
uniform float uChoppiness;
uniform float uTime;
uniform vec2 uFlow;
// Mesmos uniforms do fragment shader (um unico uniform do programa):
// ate 8 impactos recentes (x, z, instante de nascimento, forca).
uniform vec4 uRipples[8];
uniform vec4 uRippleShapes[8]; // x=raio, y=amplitude (m), zw=vel. de entrada XZ
uniform highp int uRippleCount;
// Corpos na superficie (mesmos uniforms do fragment): xyz=centro,
// w=raio; motion = velXZ, fracao submersa, churn. Geram bow wave,
// esteira e churn deformando a propria malha, de forma continua.
uniform vec4 uBodies[4];
uniform vec4 uBodyMotion[4];
uniform highp int uBodyCount;
// Patch denso local (ver GPURenderer3D.hpp): xz=centro no mundo,
// z=span (m), w=+1 este desenho e o patch / -1 principal com furo
// circular / 0 sem patch. uGridCell = celula da grade principal,
// p/ o LOD das ondas casar entre os dois desenhos na borda.
uniform vec4 uPatch;
uniform float uGridCell;
out vec3 vWorldPos;
out vec2 vPlaneUv;
out float vCrest;
out vec3 vNormal;
out float vSide;

float hash12v(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float vnoisev(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash12v(i), b = hash12v(i + vec2(1.0, 0.0));
    float c = hash12v(i + vec2(0.0, 1.0)), d = hash12v(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// Impacto: a superficie abre onde o corpo entra (cavidade), sobe
// uma coroa ao redor do corpo inteiro, a cavidade fecha com rebote
// central e ondas secundarias expandem com decaimento. Corpo grande
// e veloz (carro caindo do pier) abre cavidade maior, coroa mais
// alta e mais lenta, e a velocidade de entrada alonga a reacao na
// direcao do avanco. Tudo na propria malha: nenhum sprite/folha.
float rippleDisp(vec2 p, vec4 ripple, vec4 shape, inout vec2 horizPush, inout vec2 radialSlope) {
    float age = uTime - ripple.z;
    if (age < 0.0 || age > 3.2 || ripple.w <= 0.001) return 0.0;
    vec2 d = p - ripple.xy;
    float r = length(d);
    float radius = clamp(shape.x, 0.08, 3.0);
    float amp = shape.y > 0.001 ? clamp(shape.y, 0.0, 1.6) : ripple.w * 0.35;
    float big = clamp(amp / 1.2, 0.0, 1.0);
    // Frente das ondas: corpo maior empurra ondas mais rapidas.
    float frontR = radius + age * (1.7 + 0.9 * sqrt(radius));
    // Early-out: longe da frente nao ha deformacao (nem ruido).
    if (r > frontR + 1.6) return 0.0;
    float ang = atan(d.y, d.x);
    float n = 0.85 + 0.30 * vnoisev(vec2(ang * 1.7 + ripple.x * 0.31, age * 0.7));
    vec2 radial = r > 1e-4 ? d / r : vec2(0.0);
    // Direcao do avanco: coroa mais alta na frente, rastro atras.
    vec2 entryVel = shape.zw;
    float entrySpeed = length(entryVel);
    vec2 dir = entrySpeed > 0.5 ? entryVel / entrySpeed : vec2(0.0);
    float spdF = clamp(entrySpeed / 10.0, 0.0, 1.0);
    float ahead = dot(radial, dir);
    float along = dot(d, dir);
    float across = dot(d, vec2(-dir.y, dir.x));
    // 1) Cavidade: a superficie afunda onde o corpo entra e fica
    //    aberta enquanto ele afunda (corpo grande fecha mais devagar).
    float cavityR = radius * (1.0 + 0.30 * spdF);
    float depression = -amp * 0.45 * exp(-pow(r / cavityR, 2.0)) *
                       exp(-age * (2.6 - 1.3 * big));
    // 2) Coroa ao redor do corpo inteiro: anel largo levantado que
    //    abre devagar (acompanha o corpo afundando), mais alto na
    //    frente e nas laterais do avanco.
    // Coroa ALTA e continua: a versao anterior (0,68x amp, ruido
    // angular forte) lia no celular como mancha achatada, sem anel
    // subindo ao redor do corpo. Ruido agora so varia a altura.
    float rimR = radius * (0.92 + age * (0.50 + 0.25 * big));
    float rimW = radius * (0.40 + age * 0.20);
    float rimEnv = smoothstep(0.0, 0.05, age) * exp(-age * (1.55 - 0.55 * big));
    // Variacao angular em tres escalas: quebra o donut perfeito em
    // jatos/dedos organicos de agua sem voltar aos quadradinhos.
    float rimNoise = 0.56 + 0.52 * vnoisev(vec2(ang * 2.1 + ripple.z * 0.7,
                                                age * 1.1)) +
                     0.32 * vnoisev(vec2(ang * 5.3 - ripple.z * 0.4,
                                         age * 1.7)) +
                     0.18 * pow(vnoisev(vec2(ang * 9.7 + ripple.x * 0.5,
                                             age * 2.3)), 2.0);
    float rim = amp * 1.15 * exp(-pow((r - rimR) / max(rimW, 0.03), 2.0)) *
                rimEnv * rimNoise * (1.0 + 0.48 * spdF * ahead);
    // 3) Rebote central: a cavidade fecha e a agua sobe no meio;
    //    corpo maior demora mais para fechar.
    float reboundT = 0.34 + 0.38 * clamp(radius / 2.5, 0.0, 1.0);
    float reboundPulse = exp(-pow((age - reboundT) / (0.19 + 0.13 * big), 2.0));
    float rebound = amp * 0.52 * exp(-pow(r / (radius * 0.64), 2.0)) * reboundPulse;
    // 4) Ondas expandindo + aneis secundarios e ondulacao capilar fina.
    float front = amp * 0.42 * exp(-pow((r - frontR) / (0.22 + age * 0.28), 2.0)) *
                  exp(-age * 1.18);
    float waveK = 6.2831853 / (0.72 + 0.52 * radius);
    float trail = amp * (0.17 * sin((r - frontR) * waveK) +
                         0.06 * sin((r - frontR) * waveK * 2.15 + 0.8)) *
                  exp(-max(frontR - r, 0.0) * 0.62) * step(r, frontR) *
                  exp(-age * 0.96);
    // 5) Rastro atras do avanco: calha alongada onde o corpo passou
    //    cortando a superficie.
    float wakeTrough = 0.0;
    if (spdF > 0.02) {
        wakeTrough = -amp * 0.38 * spdF *
            exp(-pow((along + radius * 1.35) / (radius * 1.9), 2.0)) *
            exp(-pow(across / (radius * 0.85), 2.0)) * exp(-age * 1.15);
    }
    // 6) Churn dentro da cavidade: a agua fervendo onde o corpo
    //    entrou, decaindo em ~1 s (a espuma dura mais, no fragment).
    float churn = amp * 0.16 * sin(ang * 5.0 + age * 9.0 + n * 6.0) *
                  exp(-r / (radius * 1.45)) * exp(-age * 1.45) *
                  smoothstep(0.0, 0.12, age);
    horizPush += radial * (rim * 0.24 + front * 0.18) * n;
    radialSlope += radial * ((rim + front) / max(radius, 0.12) * 0.60 -
                             depression / max(radius, 0.12) * 0.40) * n;
    return (depression + rim + rebound + front + trail + wakeTrough) * n + churn;
}

// Reacao continua de um corpo parcialmente submerso em movimento:
// bow wave levantada na frente, calha nas laterais, esteira em V
// (braços de Kelvin) com calha central de churn atras, e fervura ao
// redor enquanto o churn do impacto nao decai. Deforma a malha de
// verdade; a espuma correspondente entra no fragment shader.
float bodyWakeDisp(vec2 p, vec4 body, vec4 motion, inout vec2 slopeAcc) {
    float submerged = clamp(motion.z, 0.0, 1.0);
    float churn = clamp(motion.w, 0.0, 1.0);
    if (submerged < 0.03 || submerged > 0.985) return 0.0;
    // So corta a superficie quem esta parcialmente submerso: o
    // fator some nas pontas (tocando de leve / ja afundou inteiro).
    float cut = smoothstep(0.03, 0.22, submerged) *
                (1.0 - smoothstep(0.80, 0.985, submerged));
    if (cut <= 0.001) return 0.0;
    float radius = clamp(body.w, 0.08, 3.0);
    vec2 rel = p - body.xz;
    float dist = length(rel);
    float speed = length(motion.xy);
    float wakeLen = clamp(radius * 3.0 + speed * 1.15, 3.0, 18.0);
    if (dist > wakeLen + radius * 2.0) return 0.0;
    float h = 0.0;
    if (speed > 0.4) {
        vec2 dir = motion.xy / speed;
        float along = dot(rel, dir);
        float across = dot(rel, vec2(-dir.y, dir.x));
        float sizeF = clamp(0.45 + radius * 0.30, 0.45, 1.25);
        // Bow wave: a agua empilhada na frente do corpo.
        float bowAmp = clamp(speed * 0.028, 0.0, 0.22) * cut * sizeF;
        float bow = bowAmp *
            exp(-pow((along - radius * 0.88) / (radius * 0.58), 2.0)) *
            exp(-pow(across / (radius * 1.02), 2.0));
        // Calha nas laterais do casco/corpo.
        float side = -0.55 * bowAmp *
            exp(-pow(along / (radius * 1.15), 2.0)) *
            exp(-pow((abs(across) - radius * 1.02) / (radius * 0.48), 2.0));
        h += bow + side;
        float behind = -along;
        if (behind > 0.0) {
            float wakeAmp = clamp(speed * 0.024, 0.0, 0.19) * cut * sizeF;
            float decay = exp(-behind / wakeLen);
            // Bracos em V abrindo ~19,5 graus (Kelvin), com ondas
            // transversais paradas em relacao ao corpo.
            float armCenter = radius * 0.55 + behind * 0.36;
            float arm = wakeAmp * decay *
                exp(-pow((abs(across) - armCenter) / (0.30 + behind * 0.07), 2.0)) *
                (0.55 + 0.45 * sin(behind * 2.1 - radius));
            // Calha central atras: onde a agua foi rasgada.
            float trough = -0.70 * wakeAmp * exp(-behind / (wakeLen * 0.72)) *
                exp(-pow(across / (radius * 0.72 + behind * 0.13), 2.0));
            h += arm + trough;
        }
        slopeAcc += dir * (bow - side) / max(radius, 0.12) * 0.5;
    }
    if (churn > 0.02) {
        // Fervura ao redor do corpo apos o impacto, sem direcao.
        float boil = 0.08 * churn * cut * clamp(0.5 + radius * 0.25, 0.5, 1.2);
        h += boil * exp(-pow(dist / (radius * 1.55), 2.0)) *
             sin(rel.x * 3.1 + uTime * 7.0) * sin(rel.y * 2.7 - uTime * 6.0);
    }
    return h;
}

// Ondas de Gerstner: cristas pontudas e vales largos, como o mar de verdade.
void gerstner(vec2 dir, float wavelength, float steep, float amp, float speedMul,
              vec2 p, float cell, inout vec3 offset, inout vec3 tangent, inout vec3 binormal) {
    // Onda menor que ~4 vertices da malha nao pode ser desenhada pela
    // malha (vira serrilhado e normais viradas = tracos pretos). Ela some
    // suavemente aqui e o detalhe fica com as micro-ondas do fragment.
    float lod = smoothstep(cell * 3.0, cell * 6.0, wavelength);
    if (lod <= 0.0) return;
    float k = 6.2831853 / wavelength;
    float c = sqrt(9.8 / k) * uWaveSpeed * 0.85 * speedMul;
    vec2 d = normalize(dir);
    float f = k * (dot(d, p) - c * uTime);
    float q = steep / (k * max(amp, 1e-4) * 6.0);
    float s = sin(f), co = cos(f);
    q *= lod;
    amp *= lod;
    offset += vec3(d.x * q * amp * co, amp * s, d.y * q * amp * co);
    float wa = k * amp;
    tangent += vec3(-d.x * d.x * q * wa * s, d.x * wa * co, -d.x * d.y * q * wa * s);
    binormal += vec3(-d.x * d.y * q * wa * s, d.y * wa * co, -d.y * d.y * q * wa * s);
}

void main() {
    bool isBottom = aPosition.x > 2.0;
    bool isFloor = aPosition.x > 6.0;
    vec2 grid = isBottom ? aPosition - vec2(isFloor ? 8.0 : 4.0, 0.0) : aPosition;
    vec2 p = grid * uSize;
    if (uPatch.w > 0.5 && !isBottom) {
        // Grade fina so ao redor do impacto: mesma funcao de altura,
        // celula de ~0,12 m mesmo numa agua de 600 m.
        p = (uPatch.xy - uPosition.xz) + grid * uPatch.z;
    }
    float waterDepth = uDepth > 0.0 ? uDepth : 2.0;
    vec2 world = uPosition.xz + p + uFlow * uTime * 0.018;
    float scale = max(uWaveScale, 0.05);
    float H = uWaveHeight;
    float steep = clamp(uChoppiness, 0.0, 1.0) * 0.9 + 0.1;
    vec3 offset = vec3(0.0);
    vec3 tangent = vec3(1.0, 0.0, 0.0);
    vec3 binormal = vec3(0.0, 0.0, 1.0);
    float cell = uGridCell > 0.001 ? uGridCell : max(uSize.x, uSize.y) / 96.0;
    // Swell longo (camada de fundo): ondulacao larga tipo mar aberto,
    // por cima dela as camadas menores quebram o desenho.
    gerstner(vec2( 0.85,  0.52), 23.0 / scale, steep * 0.55, H * 0.16, 0.82, world, cell, offset, tangent, binormal);
    gerstner(vec2( 1.00,  0.25), 14.0 / scale, steep, H * 0.42, 1.00, world, cell, offset, tangent, binormal);
    gerstner(vec2( 0.70,  0.80), 9.0  / scale, steep, H * 0.26, 1.07, world, cell, offset, tangent, binormal);
    gerstner(vec2(-0.35,  1.00), 6.3  / scale, steep, H * 0.16, 0.93, world, cell, offset, tangent, binormal);
    gerstner(vec2( 0.95, -0.55), 4.1  / scale, steep, H * 0.10, 1.15, world, cell, offset, tangent, binormal);
    gerstner(vec2(-0.80,  0.35), 2.7  / scale, steep, H * 0.06, 1.21, world, cell, offset, tangent, binormal);
    gerstner(vec2( 0.20, -1.00), 1.8  / scale, steep, H * 0.035, 1.33, world, cell, offset, tangent, binormal);
    gerstner(vec2(-0.55, -0.83), 3.4  / scale, steep, H * 0.05, 1.09, world, cell, offset, tangent, binormal);
    vec2 realUv = p / uSize + 0.5;
    vec2 rim = 0.5 - abs(realUv - 0.5);
    offset *= smoothstep(0.0, 0.14, min(rim.x, rim.y));
    // Crista so das ondas: se o deslocamento do impacto contasse,
    // a area inteira da coroa/cavidade viraria "crista" saturada
    // (cor rasa + translucidez + espuma de crista num disco liso).
    float waveY = offset.y;
    // Ondulacoes de impacto: deslocam a malha de verdade (a grade tem
    // 96x96 segmentos, densa o bastante para o anel aparecer em 3D).
    vec2 horizPush = vec2(0.0);
    vec2 radialSlope = vec2(0.0);
    vec2 baseXZ = uPosition.xz + p;
    for (int i = 0; i < 8; ++i) {
        if (i >= uRippleCount) break;
        offset.y += rippleDisp(baseXZ, uRipples[i], uRippleShapes[i], horizPush, radialSlope);
    }
    // Corpos em movimento/boiando: bow wave + esteira + churn na
    // propria malha (no maximo 4 corpos, early-out por distancia).
    if (!isBottom) {
        for (int i = 0; i < 4; ++i) {
            if (i >= uBodyCount) break;
            offset.y += bodyWakeDisp(baseXZ, uBodies[i], uBodyMotion[i], radialSlope);
        }
    }
    offset.xz += horizPush;
    if (isBottom) offset = vec3(0.0, -waterDepth, 0.0);
    vSide = isFloor ? 2.0 : (isBottom ? 1.0 : 0.0);
    vec3 worldPos = uPosition + vec3(p.x + offset.x, offset.y, p.y + offset.z);
    vWorldPos = worldPos;
    vPlaneUv = realUv;
    vec3 nrm = cross(binormal, tangent) + vec3(-radialSlope.x, 0.0, -radialSlope.y);
    nrm.y = max(nrm.y, 0.25);
    vNormal = normalize(nrm);
    vCrest = clamp((waveY / max(H, 0.0001)) * 1.15 + 0.12, 0.0, 1.0);
    gl_Position = uVP * vec4(worldPos, 1.0);
}
)GLSL";

static const char* kWaterFrag = R"GLSL(#version 300 es
// highp igual ao vertex (uniforms/varyings compartilhados precisam da
// mesma precisao nos dois estagios). O qualificador de precisao vem
// depois do de armazenamento e antes do tipo; a ordem invertida e
// erro de sintaxe em driver estrito (Mali) e jogava a agua no fallback
// quadriculado. Como o padrao aqui ja e highp, ele e omitido.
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
uniform float uChoppiness;
uniform float uTime;
uniform vec2 uFlow;
uniform float uFoamIntensity;
uniform vec4 uRipples[8];
uniform vec4 uRippleShapes[8]; // x=raio, y=amplitude (m), zw=vel. de entrada XZ
uniform highp int uRippleCount;
uniform vec4 uPatch; // mesmo do vertex (patch denso local)
// Objetos na agua: xyz = centro, w = raio.
uniform vec4 uBodies[4];
uniform highp int uBodyCount;
uniform float uBodyFoam[4];
// Por corpo: velXZ, fracao submersa, churn (mesmo uniform do vertex).
uniform vec4 uBodyMotion[4];
in vec3 vWorldPos;
in vec2 vPlaneUv;
in float vCrest;
in vec3 vNormal;
in float vSide;
out vec4 fragColor;
uniform float uDepth;
// Reflexo planar dos objetos (textura da cena espelhada).
uniform mediump sampler2D uReflectionTex;
uniform mat4 uReflectionVP;
uniform int uReflectionEnabled;

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash12(i), b = hash12(i + vec2(1.0, 0.0));
    float c = hash12(i + vec2(0.0, 1.0)), d = hash12(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// Ruido celular (Worley): espuma de verdade e uma rede de bolhas e
// filamentos, nao manchas lisas. Devolve a distancia ate a borda da celula.


// Ruido com derivada analitica: relevo organico, sem grade nem listras.
vec3 noiseD(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f), du = 6.0 * f * (1.0 - f);
    float a = hash12(i), b = hash12(i + vec2(1.0, 0.0));
    float c = hash12(i + vec2(0.0, 1.0)), d = hash12(i + vec2(1.0, 1.0));
    float k = a - b - c + d;
    return vec3(a + (b - a) * u.x + (c - a) * u.y + k * u.x * u.y,
                du * (vec2(b - a, c - a) + k * u.yx));
}

// Ondinhas em 4 camadas correndo em direcoes diferentes. Cada camada
// some quando fica menor que o pixel (sem serrilhado ao longe).
vec2 detailSlope(vec2 p, float t, float detail) {
    vec2 slope = vec2(0.0);
    float footprint = max(length(fwidth(p)), 1e-4);
    float freq = 0.75 * uWaveScale;
    float amp = 0.34;
    float angle = 0.37;
    mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    mat2 m = mat2(1.0);
    for (int i = 0; i < 3; ++i) {
        // Octava menor que o pixel: nem calcula o ruido (era calculado
        // e depois multiplicado por fade ~0, custo puro no celular).
        if (footprint * freq > 0.7) break;
        if (i == 2 && detail < 0.45) break;
        vec2 d = vec2(cos(angle), sin(angle));
        vec3 n = noiseD(m * p * freq + d * t * uWaveSpeed * (1.4 + float(i) * 0.7));
        float fade = (1.0 - smoothstep(0.25, 0.7, footprint * freq)) * mix(0.55, 1.0, detail);
        // cristas mais finas que os vales, como agua com vento
        slope += (n.yz * m) * amp * fade * (0.45 + 1.1 * n.x * n.x);
        freq *= 2.17;
        amp *= 0.72;
        angle += 2.399;
        m = rot * m;
    }
    return slope;
}

vec3 skyColor(vec3 dir, vec3 L) {
    float h = clamp(dir.y, 0.0, 1.0);
    vec3 c = mix(uSkyHorizonColor.rgb, uSkyZenithColor.rgb, pow(h, 0.42));
    c += uSkyHorizonColor.rgb * 0.14 * exp(-h * 10.0);
    float s = max(dot(dir, L), 0.0);
    float day = smoothstep(-0.1, 0.1, L.y);
    float s2 = s * s; float s4 = s2 * s2; float s8 = s4 * s4;
    c += uLightColor * vec3(1.0, 0.85, 0.65) * (s8 * 0.30 + s8 * s8 * s8 * s8 * s8 * s8 * s8 * s8 * 0.5) * day;
    // Disco do sol no reflexo: nucleo pequeno e quente que as ondinhas
    // quebram em cintilas ao longo do caminho de brilho.
    c += uLightColor * vec3(1.0, 0.92, 0.78) * pow(s, 420.0) * 2.6 * day;
    // Halo Mie do sol refletido (mesmo modelo do ceu): o reflexo do sol
    // na agua ganha a aureola quente que o ceu mostra em volta dele.
    float g = 0.82;
    float mieDen = max(1.0 + g * g - 2.0 * g * s, 1e-4);
    float mie = (1.0 - g * g) / (12.566 * mieDen * sqrt(mieDen));
    float sunset = 1.0 - smoothstep(0.0, 0.45, abs(L.y));
    c += uLightColor * mix(vec3(1.0, 0.9, 0.78), vec3(1.0, 0.5, 0.22), sunset) * mie * 0.05 * day;
    return c;
}

// Sombreamento adaptado de kentril0/WaterSurfaceRendering
// (Copyright (c) 2022 Martin Smutny, licenca MIT — ver o cabecalho do
// arquivo): L = Fr * (Ls + La) + Ft * Lu, com Fresnel completo para luz
// nao polarizada, ceu de Preetham/Rayleigh ja existente na engine como
// La, e luz subaquatica Lu que atravessa um plano imaginario abaixo da
// superficie, atenuada por absorcao/espalhamento na agua. O FFT da
// referencia (FFTW + AVX + OpenMP + Vulkan) foi descartado: no celular
// nao cabe — as ondas continuam sendo Gerstner analitico multi-escala,
// que e o limite em forma fechada do espectro de Tessendorf.
// Indice de refracao da agua (kentril0).
#define WATER_IOR 1.33477

// Fresnel de Schlick: praticamente igual ao completo, sem acos/tan.
float fresnelFast(float cosTi) {
    float f0 = (WATER_IOR - 1.0) / (WATER_IOR + 1.0);
    f0 *= f0;
    float m = 1.0 - clamp(cosTi, 0.0, 1.0);
    float m2 = m * m;
    return f0 + (1.0 - f0) * m2 * m2 * m;
}

uniform highp int uFx;       // 0 desligado, 1 baixa, 2 media, 3 alta
uniform float uRays;
uniform float uCaustics;
// Luz focada pelas ondas (mesmo bloco no shader dos objetos e no da agua).
// wave = velocidade, escala, altura das ondas do no de agua.
float wlHash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float wlNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(wlHash(i), wlHash(i + vec2(1.0, 0.0)), f.x),
               mix(wlHash(i + vec2(0.0, 1.0)), wlHash(i + vec2(1.0)), f.x), f.y);
}
float waterLight(vec2 xz, float t, vec3 wave, float sharp) {
    // Inclinacao das ondas reais entorta o padrao: a luz anda com a agua.
    vec2 slope = vec2(0.0);
    vec4 w[3] = vec4[3](vec4(0.95, -0.55, 4.1, 1.15), vec4(-0.80, 0.35, 2.7, 1.21),
                        vec4(0.20, -1.00, 1.8, 1.33));
    for (int i = 0; i < 3; ++i) {
        float k = 6.2831853 * max(wave.y, 0.05) / w[i].z;
        vec2 d = normalize(w[i].xy);
        float c = sqrt(9.8 / k) * wave.x * 0.85 * w[i].w;
        slope += d * cos(k * (dot(d, xz) - c * t));
    }
    vec2 q = xz + slope * (0.08 + 0.35 * clamp(wave.z, 0.0, 1.0));
    float a = wlNoise(q * 1.5 + vec2(t * 0.45, t * 0.2) * wave.x);
    float b = wlNoise(q * 2.3 - vec2(t * 0.25, t * 0.5) * wave.x);
    return pow(clamp(1.0 - abs(a + b - 1.0), 0.0, 1.0), sharp);
}
// Absorcao por canal (Beer-Lambert): o vermelho some primeiro.
vec3 waterAbsorb(vec3 deep) {
    vec3 hue = deep / max(max(deep.r, max(deep.g, deep.b)), 0.05);
    return vec3(0.045) + (vec3(1.0) - hue) * 0.22;
}

// Raios de sol: caminha pelo trecho de olhar dentro d'agua e, em cada passo,
// sobe na direcao do sol ate a superficie para ver a luz que as ondas deixam
// passar ali. Os feixes se curvam e tremem junto com a agua.
float sunShafts(vec3 rd, float len) {
    vec3 sun = normalize(uLightDir);
    if (uRays < 0.5 || uFx <= 0 || sun.y <= 0.02) return 0.0;
    int steps = uFx == 1 ? 4 : (uFx == 2 ? 6 : 10);
    float reach = min(len, 14.0);
    float stepLen = reach / float(steps);
    float dither = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    vec3 wave = vec3(uWaveSpeed, uWaveScale, uWaveHeight);
    float sum = 0.0;
    for (int i = 0; i < 10; ++i) {
        if (i >= steps) break;
        float dist = (float(i) + dither) * stepLen;
        vec3 q = uCameraPos + rd * dist;
        float below = max(uPosition.y - q.y, 0.0);
        vec2 top = q.xz + sun.xz / max(sun.y, 0.35) * below;
        sum += waterLight(top * 0.6, uTime, wave, 5.0) * exp(-below * 0.22 - dist * 0.07);
    }
    // espalhamento para a frente: mais forte olhando contra o sol
    float g = 0.45;
    float mu = dot(rd, sun);
    float phase = (1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * mu, 1.5);
    // compressao suave: nunca estoura em branco, mesmo olhando para o sol
    float shafts = sum * stepLen * (0.05 + phase * 0.03);
    return (1.0 - exp(-shafts * 1.6)) * 0.7 * smoothstep(0.02, 0.3, sun.y);
}


void main() {
    // Patch denso: o desenho principal abre um furo circular e o
    // patch (grade fina) preenche; anel fino de sobreposicao na
    // borda esconde a costura. Laterais/fundo nao participam.
    if (vSide < 0.001 && abs(uPatch.w) > 0.5) {
        float patchDist = length(vWorldPos.xz - uPatch.xy);
        if (uPatch.w > 0.5 && patchDist > uPatch.z * 0.5) discard;
        if (uPatch.w < -0.5 && patchDist < uPatch.z * 0.46) discard;
    }
    // Quanto de agua o olhar atravessa dentro do bloco: e isso que faz o
    // bloco parecer cheio, e nao uma casca.
    vec3 boxMin = uPosition + vec3(-uSize.x * 0.5, -(uDepth > 0.0 ? uDepth : 2.0), -uSize.y * 0.5);
    vec3 boxMax = uPosition + vec3(uSize.x * 0.5, 0.0, uSize.y * 0.5);
    vec3 rd = normalize(vWorldPos - uCameraPos);
    bool inside = all(greaterThan(uCameraPos, boxMin)) && all(lessThan(uCameraPos, boxMax));
    vec3 inv = 1.0 / (sign(rd) * max(abs(rd), vec3(1e-4)));
    // Referencia no plano da agua: a espessura/cor de profundidade
    // nao pode depender da altura interpolada, senao o patch denso
    // (altura exata) e a malha principal (altura cortada entre
    // vertices) leem profundidades diferentes no mesmo ponto e a
    // fronteira do patch aparece como um disco.
    vec3 surfRef = vec3(vWorldPos.x, uPosition.y, vWorldPos.z);
    vec3 exits = max((boxMin - surfRef) * inv, (boxMax - surfRef) * inv);
    float thickness = inside ? length(vWorldPos - uCameraPos)
                             : max(min(exits.x, min(exits.y, exits.z)), 0.0);
    float fill = 1.0 - exp(-thickness * 0.3);
    float dayLight = mix(0.25, 1.0, smoothstep(-0.1, 0.1, uLightDir.y));
    vec3 volume = mix(uShallowColor.rgb, uDeepColor.rgb, 0.35 + 0.4 * fill) * dayLight;
    if (inside) {
        vec3 k = waterAbsorb(uDeepColor.rgb);
        // quanto mais fundo a camera, menos luz chega
        float camDepth = max(uPosition.y - uCameraPos.y, 0.0);
        vec3 dim = uFx > 0 ? exp(-k * camDepth * 0.4) : vec3(1.0);
        vec3 sunTint = uLightColor * vec3(0.45, 0.8, 0.9);
        vec3 wave = vec3(uWaveSpeed, uWaveScale, uWaveHeight);
        if (vSide > 0.001) {
            // paredes e fundo vistos por dentro: azul que fecha com a distancia
            vec3 deep = volume * dim * mix(0.6, 1.3, clamp(rd.y + 0.5, 0.0, 1.0));
            if (uFx > 0 && uCaustics > 0.5) {
                float below = max(uPosition.y - vWorldPos.y, 0.0);
                vec3 sun = normalize(uLightDir);
                vec2 top = vWorldPos.xz + sun.xz / max(sun.y, 0.35) * below;
                float c = waterLight(top, uTime, wave, max(8.0 - below, 3.0));
                float facing = vSide > 1.5 ? 1.0 : 0.45;
                deep += sunTint * c * facing * dayLight * exp(-below * 0.22 - thickness * 0.09) * 0.7;
            }
            deep += sunTint * sunShafts(rd, thickness);
            fragColor = vec4(deep, clamp(0.35 + 0.55 * fill, 0.0, 0.92));
            return;
        }
        // Olhando para cima: o ceu aparece atraves da superficie, tingido de
        // azul (janela de Snell); de lado a superficie vira um espelho azul.
        vec2 p2 = vWorldPos.xz;
        vec2 ripple = detailSlope(p2, uTime, 0.7) * 0.55 - vNormal.xz / max(vNormal.y, 0.2) * 0.6;
        float up = clamp(rd.y + dot(ripple, normalize(rd.xz + vec2(1e-4))) * 0.45, 0.0, 1.0);
        float window = smoothstep(0.30, 0.78, up);
        vec3 blue = mix(uDeepColor.rgb, uShallowColor.rgb, 0.45) * dayLight;
        vec3 sky = mix(blue, vec3(0.45, 0.72, 0.92) * dayLight, 0.55);
        vec3 look = normalize(rd + vec3(ripple.x, 0.0, ripple.y) * 0.35);
        float sun = pow(max(dot(look, normalize(uLightDir)), 0.0), 90.0);
        vec3 under = mix(blue * (0.85 + 0.5 * ripple.x), sky, window) + uLightColor * sun * 0.8 * dayLight;
        float a = mix(0.82, 0.38, window) + 0.12 * fill;
        if (uFx > 0) {
            // absorcao no caminho ate a superficie + luz espalhada
            vec3 t = exp(-k * thickness);
            under = under * mix(vec3(1.0), t, 0.6) * dim + blue * 0.35 * (vec3(1.0) - t);
            // a superficie vista por baixo cintila com as ondas que passam
            under += sunTint * waterLight(p2, uTime, wave, 6.0) * window * 0.18 * dayLight;
        }
        under += sunTint * sunShafts(rd, thickness);
        fragColor = vec4(under, clamp(a, 0.0, 0.92));
        return;
    }
    if (vSide > 1.5) {
        fragColor = vec4(volume, mix(0.6, 0.9, fill));
        return;
    }
    if (vSide > 0.001) {
        // Lateral do volume: clara em cima, escura no fundo.
        float light = mix(0.25, 1.0, smoothstep(-0.1, 0.1, uLightDir.y));
        float ripple = vnoise(vec2((vWorldPos.x + vWorldPos.z) * 1.5, vWorldPos.y * 3.0 - uTime));
        vec3 side = mix(uShallowColor.rgb * 0.75, uDeepColor.rgb, sqrt(clamp(vSide, 0.0, 1.0)));
        side *= (0.85 + 0.3 * ripple) * light;
        side += uShallowColor.rgb * 0.12 * (1.0 - smoothstep(0.0, 0.05, vSide)) * light;
        fragColor = vec4(mix(side, volume, 0.5), mix(0.5, 0.92, fill));
        return;
    }
    vec2 p = vWorldPos.xz;
    vec3 toCam = uCameraPos - vWorldPos;
    float dist = length(toCam);
    vec3 V = toCam / max(dist, 0.0001);

    float detail = clamp(1.0 - dist / 260.0, 0.0, 1.0); detail *= detail * (3.0 - 2.0 * detail);
    vec2 currentP = p - uFlow * uTime * 0.025;

    // mas aqui vira espuma com ruido — a espuma se desfaz em manchas
    // (nao some por fade uniforme) e a inclinacao radial entra na
    // normal, entao o anel reflete a luz de verdade em vez de so
    // clarear um circulo branco.
    float splashFoam = 0.0;
    float splashActivity = 0.0;
    float cavityShade = 0.0;
    vec2 rippleSlope = vec2(0.0);
    for (int i = 0; i < 8; ++i) {
        if (i >= uRippleCount) break;
        vec4 ripple = uRipples[i];
        float age = uTime - ripple.z;
        if (age < 0.0 || age > 3.2 || ripple.w <= 0.001) continue;
        vec2 d = p - ripple.xy;
        float r = length(d);
        float shapeR = clamp(uRippleShapes[i].x, 0.08, 3.0);
        float amp = uRippleShapes[i].y > 0.001
                        ? clamp(uRippleShapes[i].y, 0.0, 1.6)
                        : ripple.w * 0.35;
        float big = clamp(amp / 1.2, 0.0, 1.0);
        float frontR = shapeR + age * (1.7 + 0.9 * sqrt(shapeR));
        // Early-out por distancia ANTES de atan/ruido: pixel longe
        // do impacto nao paga nada (antes pagava atan+vnoise por
        // ripple em toda a superficie).
        if (r > frontR + 1.6) continue;
        float ang = atan(d.y, d.x);
        float n = vnoise(vec2(ang * 1.6 + ripple.x * 0.31, age * 0.9));
        float decay = smoothstep(0.0, 0.10, age) * (1.0 - smoothstep(1.9, 3.2, age));
        float wdt = 0.24 + age * 0.30;
        float front = exp(-pow((r - frontR) / wdt, 2.0));
        float waveK = 6.2831853 / (0.75 + 0.55 * shapeR);
        float trail = max(sin((r - frontR) * waveK), 0.0) *
                      exp(-max(frontR - r, 0.0) * 0.65) * step(r, frontR);
        // Coroa ao redor do corpo: espuma branca subindo nas
        // laterais, acompanhando a deformacao do vertex shader.
        float rimR = shapeR * (0.92 + age * (0.50 + 0.25 * big));
        float crown = exp(-pow((r - rimR) / max(shapeR * 0.46, 0.05), 2.0)) *
                      exp(-age * (1.55 - 0.55 * big));
        // Churn: a agua fervendo dentro da cavidade vira espuma
        // densa que persiste e se desfaz em manchas por ~3 s,
        // como atras do carro/iate no video. Ruido organico em
        // duas escalas, sem celula/quadradinho.
        float churnR = shapeR * (0.95 + age * 0.32);
        float churnEnv = (exp(-age * 1.05) - exp(-age * 3.6)) * 1.85;
        // Ruido do churn so perto da cavidade: pixel longe nao
        // paga 2 vnoise por ripple (a frente expande e a area
        // cara crescia com o quadrado da idade).
        float churn = 0.0;
        if (r < churnR * 1.75) {
            float churnNoise = vnoise(p * 1.85 + vec2(age * 0.72, -age * 0.52)) * 0.50 +
                               vnoise(p * 4.4 - vec2(age * 0.95, age * 0.65)) * 0.33 +
                               vnoise(p * 9.8 + vec2(-age * 1.1, age * 0.85)) * 0.17;
            // Gate de ruido forte: a espuma do churn vira manchas rendadas
            // com agua escura aparecendo entre elas, nao um disco cheio.
            churn = exp(-pow(r / max(churnR, 0.05), 2.0)) * churnEnv *
                    smoothstep(0.36, 0.84, churnNoise * 1.22 +
                               0.16 * (1.0 - age / 3.2));
        }
        float breakup = smoothstep(0.18, 0.60, n + (1.0 - age / 3.2) * 0.72);
        // Forca e amplitude ja carregam o tamanho do impacto:
        // multiplicar os dois cheios saturava a espuma em branco
        // solido (cratera de gelo em vez de agua).
        float foamScale = (0.35 + 0.45 * clamp(amp, 0.0, 1.2)) *
                          clamp(ripple.w, 0.0, 1.2);
        splashFoam += (front * 0.34 * exp(-age * 1.15) +
                       trail * 0.14 * exp(-age * 1.55) +
                       crown * 1.15 + churn * 0.42) *
                      (0.42 + 0.78 * n) * breakup * decay * foamScale * 0.86;
        // Cavidade sombreada: dentro da depressao a agua fica mais
        // escura/funda antes da espuma entrar por cima.
        splashActivity += (crown + churn) * decay * foamScale;
        cavityShade += exp(-pow(r / max(shapeR, 0.05), 2.0)) *
                       exp(-age * (2.4 - 1.1 * big)) * clamp(amp, 0.0, 1.2);
        vec2 radial = r > 1e-4 ? d / r : vec2(0.0);
        rippleSlope += radial * (front * 0.9 + trail * 0.4 + crown * 0.5 +
                                 churn * 0.35) *
                       (0.35 + 0.9 * n) * decay * foamScale;
    }

    // Reacao continua dos corpos: espuma da bow wave na frente,
    // bracos da esteira em V e rastro de churn atras, lendo a mesma
    // geometria que deforma a malha no vertex shader. No maximo 4
    // corpos, com early-out por distancia antes de qualquer ruido.
    float wakeFoam = 0.0;
    for (int i = 0; i < 4; ++i) {
        if (i >= uBodyCount) break;
        vec4 motion = uBodyMotion[i];
        float submerged = clamp(motion.z, 0.0, 1.0);
        float churnAmt = clamp(motion.w, 0.0, 1.0);
        if (submerged < 0.03 || submerged > 0.985) continue;
        float cut = smoothstep(0.03, 0.22, submerged) *
                    (1.0 - smoothstep(0.80, 0.985, submerged));
        if (cut <= 0.001) continue;
        float radius = clamp(uBodies[i].w, 0.08, 3.0);
        vec2 rel = p - uBodies[i].xz;
        float dist = length(rel);
        float speed = length(motion.xy);
        float wakeLen = clamp(radius * 3.0 + speed * 1.15, 3.0, 18.0);
        if (dist > wakeLen + radius * 2.0) continue;
        float activity = clamp(speed / 6.0, 0.0, 1.0) * 0.75 + churnAmt * 0.65;
        if (activity <= 0.01) continue;
        float foamNoiseW = vnoise(p * 2.3 + vec2(uTime * 0.35, -uTime * 0.28)) * 0.6 +
                           vnoise(p * 5.1 - vec2(uTime * 0.5, uTime * 0.4)) * 0.4;
        float breakupW = smoothstep(0.30, 0.75, foamNoiseW + 0.30 * activity);
        float foamHere = 0.0;
        if (speed > 0.4) {
            vec2 dir = motion.xy / speed;
            float along = dot(rel, dir);
            float across = dot(rel, vec2(-dir.y, dir.x));
            // Espuma branca onde a bow wave quebra na frente.
            float bowFoam = exp(-pow((along - radius * 0.92) / (radius * 0.62), 2.0)) *
                            exp(-pow(across / (radius * 1.05), 2.0));
            foamHere += bowFoam * clamp(speed / 5.0, 0.0, 1.0) * 0.68;
            float behind = -along;
            if (behind > 0.0) {
                float armCenter = radius * 0.55 + behind * 0.36;
                float arm = exp(-pow((abs(across) - armCenter) /
                                     (0.34 + behind * 0.08), 2.0)) *
                            exp(-behind / wakeLen);
                // Rastro central de churn: espuma persistente atras,
                // alargando e sumindo com a distancia.
                float trailFoam = exp(-pow(across /
                                           (radius * 0.78 + behind * 0.15), 2.0)) *
                                  exp(-behind / (wakeLen * 0.78));
                foamHere += arm * 0.40 * clamp(speed / 6.0, 0.0, 1.0) +
                            trailFoam * (0.22 + 0.50 * activity);
                rippleSlope += dir * trailFoam * 0.18 * activity;
            }
            rippleSlope += dir * bowFoam * 0.35 * clamp(speed / 6.0, 0.0, 1.0);
        }
        // Fervura ao redor do corpo enquanto o churn nao decai.
        if (churnAmt > 0.02) {
            foamHere += exp(-pow(dist / (radius * 1.6), 2.0)) * churnAmt * 0.52;
        }
        wakeFoam += foamHere * breakupW * cut * activity * 0.78;
    }

    vec2 slope = detail > 0.03 ? detailSlope(currentP, uTime, detail) * clamp(uWaveHeight + 0.25, 0.25, 1.5) : vec2(0.0);
    // Dentro da coroa/churn a superficie esta fervendo: micro-onda
    // mais forte ali, para a area do impacto ter textura de agua
    // agitada em vez de gelatina lisa.
    slope *= 1.0 + 0.9 * clamp(splashActivity, 0.0, 1.0);
    vec3 N = normalize(normalize(vNormal) + vec3(-slope.x - rippleSlope.x, 0.0, -slope.y - rippleSlope.y));
    // longe a superficie fica mais lisa (como o mar visto do horizonte)
    N = normalize(mix(vec3(0.0, 1.0, 0.0), N, mix(0.35, 1.0, detail)));
    // Micro-onda virada de costas para a camera (comum de perto e de
    // rasante) deixava a agua sem reflexo nem cor = traco preto. A
    // normal e puxada de volta para ficar sempre de frente.
    float nv = dot(N, V);
    if (nv < 0.05) N = normalize(N + V * (0.05 - nv));
    N.y = max(N.y, 0.15);
    N = normalize(N);

    vec3 L = length(uLightDir) > 0.0001 ? normalize(uLightDir) : vec3(0.35, 0.62, 0.42);
    float day = smoothstep(-0.1, 0.1, L.y);
    vec3 R = reflect(-V, N);
    R.y = abs(R.y);

    float nDotV = clamp(dot(N, V), 0.0, 1.0);
    // Fresnel completo (kentril0): o peso do reflexo agora vem da otica
    // (n = 1.33477), nao so da aproximacao de Schlick — de frente a
    // agua mostra o fundo, de rasante vira espelho do ceu.
    vec3 refrDir = refract(-V, N, 1.0 / WATER_IOR);
        // Reflexao interna total: nada e transmitido, tudo reflete.
    float fresnel = fresnelFast(nDotV);
    float transmittance = 1.0 - fresnel;

    // Corpo da agua (kentril0): o raio refratado atinge um plano
    // imaginario abaixo da superficie e volta atenuado por absorcao
    // (o vermelho some primeiro com a profundidade) + luz difusa
    // sub-superficial. Olhando para baixo a agua mostra o fundo;
    // de rasante o caminho na agua e longo e ela fica escura/azul.
    float edgeDistance = min(min(vPlaneUv.x, 1.0 - vPlaneUv.x),
                             min(vPlaneUv.y, 1.0 - vPlaneUv.y));
    // Angulo de visao contra o plano (nao contra o ponto deslocado):
    // igual no patch e na malha principal no mesmo ponto do mundo.
    float lookDown = clamp(normalize(uCameraPos - surfRef).y, 0.0, 1.0);
    vec3 refl = skyColor(R, L) * mix(0.2, 1.0, day);
    // Reflexo dos objetos (raio refletido x esfera) e anel de espuma
    // animado onde cada um corta a superficie.
    float contactFoam = 0.0;
    for (int i = 0; i < 4; ++i) {
        if (i >= uBodyCount) break;
        vec3 oc = uBodies[i].xyz - vWorldPos;
        float rad = uBodies[i].w;
        float along = dot(oc, R);
        if (along > 0.0 && uReflectionEnabled == 0) {
            float miss = sqrt(max(dot(oc, oc) - along * along, 0.0));
            float hit = 1.0 - smoothstep(rad * 0.75, rad * 1.1, miss);
            refl = mix(refl, uDeepColor.rgb * 0.35 * mix(0.2, 1.0, day), hit * 0.8);
        }
        float cut = rad * rad - oc.y * oc.y;
        if (cut > 0.0) {
            float edge = length(oc.xz) - sqrt(cut);
            float wave = 0.65 + 0.35 * sin(edge * 18.0 - uTime * 5.0);
            // uBodyFoam fica perto de 0 quando o corpo esta parado, entao
            // o anel nao fica preso/permanente — so aparece cheio quando
            // o objeto se move ou entra na agua.
            float activity = clamp(uBodyFoam[i], 0.0, 1.0);
            contactFoam += (1.0 - smoothstep(0.02, 0.35, abs(edge))) * wave * mix(0.08, 0.8, activity);
        }
    }
    // Reflexo planar real: projeta o ponto da superficie na textura
    // da cena espelhada e distorce o UV com a normal/ondas, entao o
    // objeto refletido quebra nas ondinhas igual agua de verdade.
    // Alfa da textura = cobertura de objeto; onde nao ha objeto fica
    // o reflexo analitico do ceu. Some nas bordas do UV e ao longe.
    float planarCoverage = 0.0;
    if (uReflectionEnabled == 1) {
        vec4 reflClip = uReflectionVP * vec4(vWorldPos, 1.0);
        if (reflClip.w > 0.001) {
            vec2 reflUv = reflClip.xy / reflClip.w * 0.5 + 0.5;
            reflUv += (N.xz * 0.055 + slope * 0.026) * detail *
                      clamp(uWaveHeight + 0.35, 0.35, 1.2);
            float uvEdge = smoothstep(0.0, 0.05, reflUv.x) *
                           smoothstep(1.0, 0.95, reflUv.x) *
                           smoothstep(0.0, 0.05, reflUv.y) *
                           smoothstep(1.0, 0.95, reflUv.y);
            vec4 planar = texture(uReflectionTex,
                                  clamp(reflUv, vec2(0.001), vec2(0.999)));
            planarCoverage = clamp(planar.a, 0.0, 1.0) * uvEdge *
                             mix(0.35, 1.0, detail);
            refl = mix(refl, planar.rgb, planarCoverage * 0.92);
        }
    }
    // So a propria agua: o fundo e o que a cena tiver embaixo, visto
    // pela transparencia.
    float wrap = clamp(dot(N, L) * 0.5 + 0.5, 0.0, 1.0);
    // Absorcao por profundidade (Beer-Lambert): vermelho some primeiro,
    // raso turquesa transparente, fundo azul profundo opaco.
    // Refracao falsa: a inclinacao da superficie desloca a profundidade
    // aparente, entao o fundo "danca" atras das ondinhas sem precisar
    // de textura da cena (custo zero de passe extra no celular).
    float refrShift = dot(slope, V.xz) * 0.9;
    float depthPath = clamp(thickness * (0.35 + 0.65 * (1.0 - lookDown)) + refrShift * detail, 0.0, 12.0);
    vec3 absorb = exp(-depthPath * vec3(0.55, 0.22, 0.10));
    float depthMix = 1.0 - exp(-depthPath * 0.45);
    // Gradiente em tres paradas: raso claro -> turquesa -> azul fundo,
    // como agua tropical de jogo AAA (nunca um degrade chapado de 2 cores).
    vec3 turquoise = mix(uShallowColor.rgb, uDeepColor.rgb, 0.45) * vec3(0.72, 1.10, 1.04);
    float dm = clamp(0.12 + 0.78 * depthMix, 0.0, 1.0);
    vec3 body = dm < 0.5 ? mix(uShallowColor.rgb, turquoise, dm * 2.0)
                         : mix(turquoise, uDeepColor.rgb, dm * 2.0 - 1.0);
    body *= mix(vec3(1.0), absorb * 1.6, 0.55);
    body = mix(body, uShallowColor.rgb * 1.15, clamp(vCrest,0.0,1.0) * 0.18);
    body *= (0.45 + 0.65 * wrap) * mix(0.25, 1.0, day);
    // Causticas falsas: rede de luz tremulando no raso, some com a
    // profundidade e com o angulo rasante (so aparece olhando p/ baixo).
    float causticNoise = 0.0;
    if (detail > 0.35 && lookDown > 0.25 && depthMix < 0.85) {
        // Mesma luz focada pelas ondas do subaquatico (waterLight):
        // filamentos tremulando, nao manchas nem celulas quadradas.
        causticNoise = waterLight(currentP, uTime,
                                  vec3(uWaveSpeed, uWaveScale, uWaveHeight), 4.0);
        body += uLightColor * causticNoise * 0.30 * (1.0 - depthMix) * lookDown * day * detail;
    }

    // Sombreado da ondulacao: e o que mostra o relevo mesmo sem reflexo.
    vec2 sunXZ = normalize(L.xz + vec2(1e-4));
    float relief = clamp(dot(N.xz, sunXZ) * 1.8 + dot(N.xz, normalize(V.xz + vec2(1e-4))) * 1.2,
                         -1.0, 1.0);
    body *= 1.0 + relief * 0.55;
    body += uShallowColor.rgb * max(relief, 0.0) * 0.26 * day;
    // Reflexo mais contrastado entre o horizonte claro e o alto escuro.
    refl *= mix(1.12, 0.78, smoothstep(0.08, 0.55, R.y));

    // Brilho do sol (GGX): nucleo forte e rastro cintilante nas ondinhas.
    // Caminho de brilho (glitter path): a rugosidade aparente e menor ao
    // longo do azimute do sol, entao o reflexo se alonga na direcao do
    // sol em vez de virar um ponto redondo no meio da agua.
    vec2 sunAz = length(L.xz) > 1e-4 ? normalize(L.xz) : vec2(1.0, 0.0);
    vec2 slopeAlong = sunAz * dot(slope, sunAz);
    vec2 slopeAcross = slope - slopeAlong;
    vec2 glitSlope = slopeAlong * 0.45 + slopeAcross;
    vec3 Ng = normalize(normalize(vNormal) + vec3(-glitSlope.x, 0.0, -glitSlope.y));
    Ng = normalize(mix(vec3(0.0, 1.0, 0.0), Ng, mix(0.35, 1.0, detail)));
    vec3 Hv = normalize(L + V);
    float nDotH = max(dot(Ng, Hv), 0.0);
    float nDotL = max(dot(N, L), 0.0);
    // Rugosidade varia com a ondulacao local: face lisa espelha o sol,
    // face agitada espalha o brilho (sem celulas, so a inclinacao real).
    float rough = clamp(mix(0.035, 0.12, 1.0 - detail) +
                        length(slope) * 0.05, 0.03, 0.22);
    float a2 = rough * rough;
    float ggxDen = nDotH * nDotH * (a2 - 1.0) + 1.0;
    float dGGX = a2 / (3.14159 * ggxDen * ggxDen);
    float sparkle = 0.95;
    // Cintilas: pontos minusculos que piscam no caminho do sol, como
    // o mar de verdade em dia ensolarado.
    // Sem celulas de hash: brilho vem so do GGX suave (sem quadradinhos).
    // Ls (kentril0): brilho direto do sol; o peso de Fresnel entra uma
    // unica vez na composicao abaixo, nao aqui dentro.
    // Dois lobos: nucleo nitido do sol + brilho largo e suave em volta
    // (luz espalhada pelas ondas maiores), como o mar de verdade.
    float aW = 0.22 * 0.22;
    float wideDen = nDotH * nDotH * (aW - 1.0) + 1.0;
    float dWide = aW / (3.14159 * wideDen * wideDen);
    float pathDot = max(dot(normalize(vec3(-V.x, 0.0, -V.z) + vec3(1e-4)),
                            normalize(vec3(L.x, 0.0, L.z) + vec3(1e-4))), 0.0);
    float pathDot2 = pathDot * pathDot;
    float pathBoost = 1.0 + 1.6 * pathDot2 * pathDot2 * pathDot2;
    float spec = (dGGX * sparkle + dWide * 0.22) * nDotL * 0.6 * pathBoost;
    float sunAbove = smoothstep(-0.05, 0.08, L.y);
    vec3 sunTint = mix(vec3(1.0, 0.55, 0.28), vec3(1.0, 0.96, 0.9), smoothstep(0.0, 0.4, L.y));
    vec3 sunSpec = uLightColor * sunTint * min(spec, 60.0) * max(uSpecularIntensity, 0.0) * sunAbove;

    // L = Fr * (Ls + La) + Ft * Lu (kentril0): reflexo do ceu + sol
    // ponderados pelo Fresnel completo, e luz subaquatica transmitida.
    // O reflexo e tingido com a cor rasa escolhida (40%): de rasante
    // a agua continua espelhando o ceu, mas com o tom da agua — sem
    // isso, mudar a cor no inspetor quase nao aparecia no angulo baixo
    // da camera do editor, onde o Fresnel domina.
    vec3 reflTinted = mix(refl, refl * (uShallowColor.rgb * 0.8 + 0.45), 0.35);
    // Um pouco acima do Fresnel fisico: o ceu precisa ler na tela do celular.
    // inclinacao virada para o ceu reflete mais: desenha cada ondinha
    float facet = clamp(0.5 + (slope.x * V.x + slope.y * V.z) * 1.6, 0.0, 1.0);
    float mirror = clamp(fresnel * 1.2 + facet * facet * 0.09 +
                         planarCoverage * 0.20, 0.0, 0.68);
    vec3 color = mix(body, reflTinted, mirror) + fresnel * sunSpec + sunSpec * 0.025;
    // Translucidez na crista contra o sol (subsurface barato).
    float backDot = max(dot(-V, L), 0.0);
    float backlit = backDot * backDot * backDot;
    // So atravessa onde a agua e fina (crista e raso): fundo nao brilha.
    color += uShallowColor.rgb * backlit * clamp(vCrest,0.0,1.0) *
             (0.20 + 0.30 * (1.0 - depthMix)) * day;
    // Dentro da cavidade do impacto a agua le mais funda/escura;
    // a espuma da coroa/churn entra por cima logo abaixo.
    color *= 1.0 - 0.30 * clamp(cavityShade, 0.0, 1.0);

    // Espuma organica nas cristas (com textura de ruido, nao faixas).
    // Ela aparece nas cristas altas E nas faces ingremes das ondas,
    // em faixas alongadas na direcao da onda dominante (nao manchas
    // redondas), e cresce com a altura e o choppiness das ondas: mar
    // calmo quase nao espuma, mar agitado espuma muito.
    float foamPotential = clamp(vCrest + (1.0 - clamp(normalize(vNormal).y,0.0,1.0)) + (1.0 - smoothstep(0.0,1.6,edgeDistance * min(uSize.x,uSize.y))) + splashFoam + wakeFoam + contactFoam, 0.0, 2.0);
    float foamNoise = foamPotential > 0.25 ? vnoise(currentP * 5.1 + uTime * 0.12) : 0.5;
    // Ruido esticado ao longo da onda dominante: a espuma vira faixas,
    // como o rastro branco no topo das ondas de verdade.
    vec2 foamDir = normalize(vec2(1.0, 0.25));
    vec2 foamPerp = vec2(-foamDir.y, foamDir.x);
    float streakNoise = foamPotential > 0.25 ? vnoise(vec2(dot(currentP, foamDir) * 0.9 + uTime * 0.05,
                                    dot(currentP, foamPerp) * 3.4 - uTime * 0.10)) : 0.5;
    float tilt = 1.0 - clamp(normalize(vNormal).y, 0.0, 1.0);
    float foamEnergy = clamp(uWaveHeight * 2.2, 0.2, 1.6) * (0.45 + 0.55 * uChoppiness);
    float crestFoam = (smoothstep(0.68, 0.95, vCrest + (foamNoise - 0.5) * 0.30) * 0.7 +
                       smoothstep(0.30, 0.60, tilt) * 0.5) *
                      smoothstep(0.40, 0.75, streakNoise) *
                      0.35 * foamEnergy * (0.3 + 0.7 * detail);
    float bandBase = max(0.0, 1.0 - abs(sin(dot(currentP, normalize(uFlow + vec2(0.001))) * 0.42)));
    float band2 = bandBase * bandBase; float band4 = band2 * band2;
    float band8 = band4 * band4;
    float currentBand = band8 * band8 * band2 *
                        min(length(uFlow) * 0.08, 0.25) * foamNoise;
    // Espuma de margem: faixa animada onde a agua encontra a borda,
    // quebrando com ruido (nunca linha reta branca).
    float shoreDist = edgeDistance * min(uSize.x, uSize.y);
    float shoreWave = 0.5 + 0.5 * sin(shoreDist * 2.4 - uTime * 1.6 + foamNoise * 4.0);
    float shoreFoam = (1.0 - smoothstep(0.0, 1.6, shoreDist)) *
                      smoothstep(0.35, 0.85, shoreWave * 0.6 + foamNoise * 0.55) * 0.55;
    float foamRaw = (crestFoam + splashFoam + wakeFoam + currentBand + contactFoam + shoreFoam) * uFoamIntensity;
    // Textura de bolhas: espuma densa fica solida, a rala vira rede de
    // filamentos que se desfaz (cellEdge animado em duas escalas).
    // Worley e caro: so roda onde existe espuma, em uma unica escala.
    float footprintFoam = length(fwidth(currentP));
    float foam = 0.0;
    float foamShade = 0.85;
    if (foamRaw > 0.02) {
        float speck = vnoise(currentP * 2.6 + vec2(uTime * 0.12, -uTime * 0.09)) * 0.65 + vnoise(currentP * 5.2 - uTime * 0.08) * 0.35;
        foamShade = 0.72 + 0.38 * clamp(speck, 0.0, 1.0);
        // Renda de espuma: filamentos finos onde o ruido cruza o meio,
        // como a rede de bolhas que fica depois que a onda quebra.
        speck = clamp(speck, 0.0, 1.0);
        float speckAA = 1.0 - smoothstep(0.05, 0.16, footprintFoam);
        float foamTex = mix(0.7, smoothstep(0.25, 0.75, speck) * 1.3, speckAA);
        foam = clamp(foamRaw * foamTex, 0.0, 0.85);
    }
    // Espuma tingida com a cor da propria agua — nunca branco puro chapado.
    // Espuma iluminada pelo sol + luz do ceu; a parte fina deixa ver a cor da agua.
    vec3 foamBase = mix(uShallowColor.rgb, vec3(0.90, 0.95, 0.97), mix(0.35, 0.7, foam));
    vec3 foamLight = uLightColor * mix(vec3(1.0, 0.6, 0.35), vec3(1.0), smoothstep(0.0, 0.4, L.y)) *
                     (0.35 + 0.65 * wrap) * day + mix(uSkyHorizonColor.rgb, uSkyZenithColor.rgb, 0.6) * 0.25;
    vec3 foamColor = foamBase * foamShade *
                     mix(foamLight, vec3(0.2), 1.0 - mix(0.2, 1.0, day));
    color = mix(color, foamColor, foam);

    // Perspectiva aerea: funde suavemente com o horizonte.
    float fog = 1.0 - exp(-max(dist - 60.0, 0.0) * 0.0035);
    vec3 horizonTone = mix(uDeepColor.rgb, uSkyHorizonColor.rgb, 0.55);
    color = mix(color, horizonTone * mix(0.2, 1.0, day), clamp(fog, 0.0, 0.65));

    // Tonemapping filmico para combinar com o ceu
    color = max(color, vec3(0.0));
    if (any(isnan(color))) color = uDeepColor.rgb;
    color = clamp((color * (2.51 * color + 0.03)) / (color * (2.43 * color + 0.59) + 0.14), 0.0, 1.0);

    float edgeFade = 1.0; // a lateral fecha o volume
    float baseAlpha = mix(0.55, 0.85, max(uShallowColor.a, uDeepColor.a));
    baseAlpha = mix(baseAlpha + 0.12, baseAlpha - 0.10, lookDown);
    // Alpha so de quantidades suaves do mundo (angulo contra o
    // plano + profundidade do plano). Antes espuma/spec/Fresnel da
    // normal entravam no alpha: na malha principal grossa eles
    // saturavam o alpha em 1 e no patch denso (normal lisa) nao,
    // entao o fundo vazava so dentro do patch e a area do impacto
    // lia como um disco turquesa liso desenhado na agua.
    float planeFresnel = fresnelFast(lookDown);
    float alpha = clamp(mix(baseAlpha, 1.0, planeFresnel), 0.0, 1.0) * edgeFade;
    float spark = causticNoise * causticNoise;
    float faceDot = max(dot(N, normalize(L + V)), 0.0);
    float face2 = faceDot * faceDot; float face4 = face2 * face2;
    float face8 = face4 * face4; float face16 = face8 * face8;
    float facing = face16 * face16;
    color += uLightColor * smoothstep(0.65, 0.95, spark) * facing * 0.18 * day * detail;
    color = mix(color, volume, fill * 0.12 * (1.0 - clamp(foam, 0.0, 1.0)));
    float clearShallow = (1.0 - depthMix) * lookDown * (1.0 - planeFresnel);
    alpha = max(alpha, mix(0.38, 0.94, clamp(depthMix + fill * 0.35, 0.0, 1.0)));
    alpha = clamp(alpha - clearShallow * 0.30 * (1.0 - foam), 0.45, 1.0);
    if (vSide < 0.001 && abs(uPatch.w) > 0.5) {
        // Crossfade complementar no anel de sobreposicao: o
        // principal entra com alpha*f e o patch (desenhado depois)
        // com alpha*(1-f)/(1-alpha*f), entao o alpha combinado e
        // exatamente o de um desenho so em todo o anel -- sem arco
        // mais opaco nem fronteira visivel do patch.
        float patchDist = length(vWorldPos.xz - uPatch.xy);
        float f = smoothstep(uPatch.z * 0.46, uPatch.z * 0.5, patchDist);
        if (uPatch.w > 0.5) alpha = alpha * (1.0 - f) / max(1.0 - alpha * f, 0.05);
        else alpha *= f;
    }
    fragColor = vec4(color, alpha);
}
)GLSL";


// Fallback simples: se o shader completo nao compilar/linkar no driver
// do aparelho, a agua continua visivel (cor + ondulacao basica) em vez
// de sumir silenciosamente da cena.
static const char* kWaterFallbackVert = R"GLSL(#version 300 es
precision highp float;
layout(location = 0) in vec2 aPosition;
uniform mat4 uVP;
uniform vec3 uPosition;
uniform vec2 uSize;
uniform float uDepth;
uniform float uWaveHeight;
uniform float uWaveScale;
uniform float uTime;
uniform vec2 uFlow;
uniform vec4 uRipples[8];
uniform vec4 uRippleShapes[8];
uniform highp int uRippleCount;
uniform vec4 uBodies[4];
uniform vec4 uBodyMotion[4];
uniform highp int uBodyCount;
uniform vec4 uPatch;
out vec3 vWorldPos;
out vec2 vPlaneUv;
out float vCrest;
out vec3 vNormal;
out float vSide;

// Soma de ondas direcionais suaves (nunca sin(x)*sin(z), que vira
// tabuleiro de xadrez). Devolve altura e gradiente analitico.
float fallbackWave(vec2 p, out vec2 grad) {
    float scale = max(uWaveScale, 0.05);
    float t = uTime;
    vec2 q = p - uFlow * t * 0.02;
    vec2 d1 = normalize(vec2(1.0, 0.25));
    vec2 d2 = normalize(vec2(0.70, 0.80));
    vec2 d3 = normalize(vec2(-0.35, 1.0));
    float k1 = 0.45 * scale, k2 = 0.80 * scale, k3 = 1.35 * scale;
    float a1 = 0.45, a2 = 0.28, a3 = 0.14;
    float p1 = dot(d1, q) * k1 - t * 0.9;
    float p2 = dot(d2, q) * k2 - t * 1.25;
    float p3 = dot(d3, q) * k3 - t * 1.7;
    grad = d1 * (a1 * k1 * cos(p1)) + d2 * (a2 * k2 * cos(p2)) +
           d3 * (a3 * k3 * cos(p3));
    return a1 * sin(p1) + a2 * sin(p2) + a3 * sin(p3);
}

void main() {
    bool isBottom = aPosition.x > 2.0;
    bool isFloor = aPosition.x > 6.0;
    vec2 grid = isBottom ? aPosition - vec2(isFloor ? 8.0 : 4.0, 0.0) : aPosition;
    vec2 p = grid * uSize;
    if (uPatch.w > 0.5 && !isBottom)
        p = (uPatch.xy - uPosition.xz) + grid * uPatch.z;
    float depth = uDepth > 0.0 ? uDepth : 2.0;
    vec2 grad = vec2(0.0);
    float wave = fallbackWave(uPosition.xz + p, grad) * uWaveHeight * 0.55;
    vec2 realUv = p / uSize + 0.5;
    vec2 rim = 0.5 - abs(realUv - 0.5);
    float edge = smoothstep(0.0, 0.14, min(rim.x, rim.y));
    wave *= edge;
    grad *= uWaveHeight * 0.55 * edge;
    float waveBase = wave;
    if (!isBottom) {
        vec2 bp = uPosition.xz + p;
        for (int i = 0; i < 8; ++i) {
            if (i >= uRippleCount) break;
            vec4 rp = uRipples[i];
            float age = uTime - rp.z;
            if (age < 0.0 || age > 3.2 || rp.w <= 0.001) continue;
            float r = length(bp - rp.xy);
            float radius = clamp(uRippleShapes[i].x, 0.08, 3.0);
            float amp = uRippleShapes[i].y > 0.001 ? clamp(uRippleShapes[i].y, 0.0, 1.6) : rp.w * 0.35;
            float big = clamp(amp / 1.2, 0.0, 1.0);
            float rimR = radius * (0.92 + age * (0.50 + 0.25 * big));
            float reboundT = 0.34 + 0.38 * clamp(radius / 2.5, 0.0, 1.0);
            wave += (-amp * 0.45 * exp(-pow(r / radius, 2.0)) * exp(-age * (2.6 - 1.3 * big))
                     + amp * 1.08 * exp(-pow((r - rimR) / max(radius * 0.46, 0.03), 2.0)) * exp(-age * (1.55 - 0.55 * big))
                     + amp * 0.48 * exp(-pow(r / (radius * 0.66), 2.0)) * exp(-pow((age - reboundT) / (0.19 + 0.13 * big), 2.0))) * edge;
        }
        // Bow wave + fervura simplificados (mesma ideia do completo).
        for (int i = 0; i < 4; ++i) {
            if (i >= uBodyCount) break;
            vec4 motion = uBodyMotion[i];
            float submerged = clamp(motion.z, 0.0, 1.0);
            if (submerged < 0.03 || submerged > 0.985) continue;
            float cut = smoothstep(0.03, 0.22, submerged) *
                        (1.0 - smoothstep(0.80, 0.985, submerged));
            float radius = clamp(uBodies[i].w, 0.08, 3.0);
            vec2 rel = bp - uBodies[i].xz;
            float dist = length(rel);
            float speed = length(motion.xy);
            if (dist > clamp(radius * 3.0 + speed * 1.15, 3.0, 18.0) + radius * 2.0) continue;
            if (speed > 0.4) {
                vec2 dir = motion.xy / speed;
                float along = dot(rel, dir);
                float across = dot(rel, vec2(-dir.y, dir.x));
                wave += clamp(speed * 0.028, 0.0, 0.22) * cut * edge *
                    exp(-pow((along - radius * 0.88) / (radius * 0.58), 2.0)) *
                    exp(-pow(across / (radius * 1.02), 2.0));
            }
            wave += 0.08 * clamp(motion.w, 0.0, 1.0) * cut * edge *
                exp(-pow(dist / (radius * 1.55), 2.0)) *
                sin(rel.x * 3.1 + uTime * 7.0) * sin(rel.y * 2.7 - uTime * 6.0);
        }
    }
    vec3 worldPos = uPosition + vec3(p.x, isBottom ? -depth : wave, p.y);
    vWorldPos = worldPos;
    vPlaneUv = realUv;
    vCrest = clamp(waveBase / max(uWaveHeight, 0.0001) * 0.9 + 0.35, 0.0, 1.0);
    vNormal = isBottom ? vec3(0.0, 1.0, 0.0)
                       : normalize(vec3(-grad.x, 1.0, -grad.y));
    vSide = isFloor ? 2.0 : (isBottom ? 1.0 : 0.0);
    gl_Position = uVP * vec4(worldPos, 1.0);
}
)GLSL";
static const char* kWaterFallbackFrag = R"GLSL(#version 300 es
precision highp float;
uniform vec4 uShallowColor;
uniform vec4 uDeepColor;
uniform vec4 uSkyHorizonColor;
uniform vec4 uSkyZenithColor;
uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uCameraPos;
uniform vec2 uSize;
uniform float uTime;
uniform vec2 uFlow;
uniform float uFoamIntensity;
uniform vec4 uRipples[8];
uniform vec4 uRippleShapes[8];
uniform highp int uRippleCount;
uniform vec4 uPatch;
in vec3 vWorldPos;
in vec2 vPlaneUv;
in float vCrest;
in vec3 vNormal;
in float vSide;
out vec4 fragColor;

float fbHash(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float fbNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = fbHash(i), b = fbHash(i + vec2(1.0, 0.0));
    float c = fbHash(i + vec2(0.0, 1.0)), d = fbHash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

void main() {
    if (vSide < 0.001 && abs(uPatch.w) > 0.5) {
        float patchDist = length(vWorldPos.xz - uPatch.xy);
        if (uPatch.w > 0.5 && patchDist > uPatch.z * 0.5) discard;
        if (uPatch.w < -0.5 && patchDist < uPatch.z * 0.46) discard;
    }
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 L = length(uLightDir) > 0.0001 ? normalize(uLightDir)
                                        : vec3(0.35, 0.62, 0.42);
    float day = mix(0.25, 1.0, smoothstep(-0.1, 0.1, L.y));
    vec2 p = vWorldPos.xz - uFlow * uTime * 0.025;
    float n1 = fbNoise(p * 0.55 + vec2(uTime * 0.10, uTime * 0.06));
    float n2 = fbNoise(p * 1.65 + vec2(-uTime * 0.16, uTime * 0.11));
    vec2 slope = vec2(n1 - 0.5, n2 - 0.5) * 0.35;
    vec3 N = normalize(normalize(vNormal) + vec3(-slope.x, 0.0, -slope.y));
    float edgeDist = min(min(vPlaneUv.x, 1.0 - vPlaneUv.x),
                         min(vPlaneUv.y, 1.0 - vPlaneUv.y));
    float shore = 1.0 - smoothstep(0.0, 0.08, edgeDist);
    vec3 body = mix(uDeepColor.rgb, uShallowColor.rgb,
                    clamp(0.25 + 0.45 * n1 + 0.30 * vCrest + 0.25 * shore,
                          0.0, 1.0));
    body *= (0.55 + 0.55 * clamp(dot(N, L) * 0.5 + 0.5, 0.0, 1.0)) * day;
    vec3 R = reflect(-V, N);
    R.y = abs(R.y);
    vec3 sky = mix(uSkyHorizonColor.rgb, uSkyZenithColor.rgb,
                   pow(clamp(R.y, 0.0, 1.0), 0.42));
    float fresnel = 0.02 + 0.98 * pow(1.0 - clamp(dot(N, V), 0.0, 1.0), 5.0);
    vec3 color = mix(body, sky * day, clamp(fresnel * 1.15, 0.0, 0.68));
    vec3 H = normalize(L + V);
    float ndh = max(dot(N, H), 0.0);
    float spec = pow(ndh, 240.0) * 1.4 + pow(ndh, 36.0) * 0.18;
    color += uLightColor * spec * day;
    float foamNoise = fbNoise(p * 3.4 + uTime * 0.18);
    // Espuma de coroa + churn do impacto (simplificada, com
    // early-out por distancia), coerente com o shader completo.
    float splashFoam = 0.0;
    for (int i = 0; i < 8; ++i) {
        if (i >= uRippleCount) break;
        vec4 ripple = uRipples[i];
        float age = uTime - ripple.z;
        if (age < 0.0 || age > 3.2 || ripple.w <= 0.001) continue;
        float r = length(vWorldPos.xz - ripple.xy);
        float shapeR = clamp(uRippleShapes[i].x, 0.08, 3.0);
        if (r > shapeR + age * 2.6 + 1.6) continue;
        float rimR = shapeR * (0.92 + age * 0.62);
        float crown = exp(-pow((r - rimR) / max(shapeR * 0.46, 0.05), 2.0)) *
                      exp(-age * 1.45);
        float churn = exp(-pow(r / max(shapeR * (0.95 + age * 0.50), 0.05), 2.0)) *
                      (exp(-age * 1.05) - exp(-age * 3.6)) * 1.85;
        splashFoam += (crown * 1.15 + churn * 0.50) * ripple.w * 0.75 *
                      smoothstep(0.30, 0.75, foamNoise + 0.35);
    }
    float foam = (smoothstep(0.72, 0.95, vCrest + (foamNoise - 0.5) * 0.25) * 0.35 +
                  shore * smoothstep(0.35, 0.8, foamNoise) * 0.45 +
                  splashFoam) *
                 clamp(uFoamIntensity, 0.0, 2.0);
    color = mix(color, mix(uShallowColor.rgb, vec3(0.92, 0.96, 0.98), 0.65),
                clamp(foam, 0.0, 0.8));
    color = clamp((color * (2.51 * color + 0.03)) /
                  (color * (2.43 * color + 0.59) + 0.14), 0.0, 1.0);
    // Alpha so do angulo contra o plano (sem espuma): igual no
    // patch e no principal, como no shader completo.
    float planeFresnel = 0.02 + 0.98 * pow(1.0 - clamp(V.y, 0.0, 1.0), 5.0);
    float alpha = vSide > 0.001 ? 0.88
                                : clamp(0.72 + planeFresnel * 0.25, 0.0, 0.97);
    if (vSide < 0.001 && abs(uPatch.w) > 0.5) {
        float patchDist = length(vWorldPos.xz - uPatch.xy);
        float f = smoothstep(uPatch.z * 0.46, uPatch.z * 0.5, patchDist);
        if (uPatch.w > 0.5) alpha = alpha * (1.0 - f) / max(1.0 - alpha * f, 0.05);
        else alpha *= f;
    }
    fragColor = vec4(color, alpha);
}
)GLSL";


// Gotas do splash: octaedros alongados na direcao da velocidade,
// instanciados (um draw, teto de 512). Sao agua de verdade voando
// com gravidade a partir da borda da coroa -- nada de sprite,
// billboard ou folha 2D. A simulacao e analitica no vertex shader
// (posicao/velocidade/nascimento por instancia), sem custo de CPU
// por frame alem do upload do buffer quando ha gota viva.
static const char* kWaterDropVert = R"GLSL(#version 300 es
precision highp float;
layout(location = 0) in vec3 aPos;        // octaedro unitario
layout(location = 1) in vec4 aDropPos;    // xyz nascimento, w raio (m)
layout(location = 2) in vec4 aDropVel;    // xyz velocidade, w nascimento (s)
uniform mat4 uVP;
uniform float uTime;
out vec3 vWorldPos;
out vec3 vNormal;
out float vLifeAlpha;
void main() {
    float age = uTime - aDropVel.w;
    // Arrasto leve do ar: spray desacelera horizontalmente de forma natural.
    float drag = exp(-age * 0.85);
    float horizFactor = (1.0 - drag) / 0.85;
    vec3 vel = vec3(aDropVel.x * drag, aDropVel.y - 9.8 * age, aDropVel.z * drag);
    // Vida = tempo ate voltar a superficie (nasce um pouco acima).
    float life = (aDropVel.y + sqrt(aDropVel.y * aDropVel.y + 2.0)) / 9.8;
    float alive = step(0.0, age) * step(age, life);
    float t = clamp(age / max(life, 0.001), 0.0, 1.0);
    // Fade suave no nascimento e no fim da trajetoria.
    vLifeAlpha = smoothstep(0.0, 0.06, t) * (1.0 - smoothstep(0.72, 1.0, t)) * alive;
    vec3 center = aDropPos.xyz +
                  vec3(aDropVel.x * horizFactor,
                       aDropVel.y * age - 4.9 * age * age,
                       aDropVel.z * horizFactor);
    float speed = length(vel);
    vec3 dir = speed > 0.01 ? vel / speed : vec3(0.0, 1.0, 0.0);
    // Alongada proporcionalmente a velocidade: no apice fica mais
    // redonda (tensao superficial), na subida/queda vira gota esticada.
    float stretch = mix(1.25, 3.6, clamp(speed / 6.5, 0.0, 1.0));
    float along = dot(aPos, dir);
    vec3 side = aPos - dir * along;
    float size = aDropPos.w * alive * mix(1.05, 0.82, t);
    vec3 local = dir * (along * size * stretch) + side * size * mix(0.95, 0.68, clamp(speed / 6.5, 0.0, 1.0));
    vec3 worldPos = center + local;
    vWorldPos = worldPos;
    vNormal = normalize(dir * (along / stretch) + side + vec3(0.0, 0.001, 0.0));
    gl_Position = uVP * vec4(worldPos, 1.0);
}
)GLSL";
static const char* kWaterDropFrag = R"GLSL(#version 300 es
precision highp float;
uniform vec3 uCameraPos;
uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec4 uShallowColor;
uniform vec4 uDeepColor;
uniform vec4 uSkyHorizonColor;
in vec3 vWorldPos;
in vec3 vNormal;
in float vLifeAlpha;
out vec4 fragColor;
void main() {
    if (vLifeAlpha <= 0.005) discard;
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCameraPos - vWorldPos);
    float ndv = dot(N, V);
    if (ndv < 0.0) {
        N = -N;
        ndv = -ndv;
    }
    vec3 L = length(uLightDir) > 0.0001 ? normalize(uLightDir)
                                        : vec3(0.35, 0.62, 0.42);
    float day = smoothstep(-0.05, 0.08, L.y);
    float fresnel = 0.04 + 0.96 * pow(1.0 - clamp(ndv, 0.0, 1.0), 4.0);
    // Mistura do corpo da agua com reflexo do ceu e borda aerada.
    vec3 body = mix(uDeepColor.rgb, uShallowColor.rgb, 0.72);
    vec3 skyRef = mix(uSkyHorizonColor.rgb, vec3(0.92, 0.96, 1.0), 0.42);
    vec3 color = mix(body, skyRef, clamp(0.28 + fresnel * 0.95, 0.0, 0.88));
    // Translucidez/backlight: gotas contra o sol brilham em ciano-branco.
    float sss = pow(clamp(dot(-V, L), 0.0, 1.0), 3.0) * (0.45 + 0.55 * (1.0 - clamp(ndv, 0.0, 1.0)));
    color += mix(uShallowColor.rgb, vec3(1.0), 0.62) * uLightColor * sss * 0.85 * day;
    // Brilho especular duplo (ponto nitido + halo suave).
    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), 220.0) * 1.15 +
                 pow(max(dot(N, H), 0.0), 28.0) * 0.22;
    color += uLightColor * spec * day;
    color = clamp((color * (2.51 * color + 0.03)) /
                  (color * (2.43 * color + 0.59) + 0.14), 0.0, 1.0);
    float alpha = clamp((0.36 + fresnel * 0.52 + sss * 0.18) * vLifeAlpha, 0.0, 0.82);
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
        char log[4096];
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
        char log[4096];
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
    DestroyReflectionFBO();
    DestroyFBO();
    DestroyShadowMaps();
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
    SetLinearTextureParams(GL_CLAMP_TO_EDGE);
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

bool GPURenderer3D::EnsureShadowMap(GLuint& framebuffer, GLuint& texture,
                                    int resolution) {
    if (framebuffer && texture) return true;

    GLint previousFramebuffer = 0;
    GLint previousTexture = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFramebuffer);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
    glGenTextures(1, &texture);
    if (!texture) return false;
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, resolution, resolution,
                 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    // LINEAR: profundidade interpolada entre texels (DEPTH24 e
    // filtrável no ES 3.0). NEAREST era o quadrado duro da sombra.
    SetLinearTextureParams(GL_CLAMP_TO_EDGE);

    glGenFramebuffers(1, &framebuffer);
    if (!framebuffer) {
        glDeleteTextures(1, &texture);
        texture = 0;
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
        return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                           texture, 0);
    const GLenum noColorBuffer = GL_NONE;
    glDrawBuffers(1, &noColorBuffer);
    glReadBuffer(GL_NONE);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousFramebuffer));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));

    if (status != GL_FRAMEBUFFER_COMPLETE) {
        LOGE("Shadow map FBO incomplete: 0x%x", status);
        if (framebuffer) glDeleteFramebuffers(1, &framebuffer);
        if (texture) glDeleteTextures(1, &texture);
        framebuffer = 0;
        texture = 0;
        return false;
    }
    return true;
}


// ============================================================
//  Reflexo planar da agua (textura pequena da cena espelhada)
// ============================================================

bool GPURenderer3D::EnsureReflectionFBO(int width, int height) {
    if (m_ReflectionFBO && m_ReflectionWidth == width &&
        m_ReflectionHeight == height) return true;
    DestroyReflectionFBO();
    glGenTextures(1, &m_ReflectionTex);
    glBindTexture(GL_TEXTURE_2D, m_ReflectionTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, nullptr);
    SetLinearTextureParams(GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    glGenRenderbuffers(1, &m_ReflectionDepth);
    glBindRenderbuffer(GL_RENDERBUFFER, m_ReflectionDepth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glGenFramebuffers(1, &m_ReflectionFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_ReflectionFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, m_ReflectionTex, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                              GL_RENDERBUFFER, m_ReflectionDepth);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, m_FBO);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        LOGE("Reflection FBO incomplete: 0x%x", status);
        DestroyReflectionFBO();
        return false;
    }
    m_ReflectionWidth = width;
    m_ReflectionHeight = height;
    m_ReflectionReady = false;
    return true;
}

void GPURenderer3D::DestroyReflectionFBO() {
    if (m_ReflectionFBO) glDeleteFramebuffers(1, &m_ReflectionFBO);
    if (m_ReflectionTex) glDeleteTextures(1, &m_ReflectionTex);
    if (m_ReflectionDepth) glDeleteRenderbuffers(1, &m_ReflectionDepth);
    m_ReflectionFBO = m_ReflectionTex = m_ReflectionDepth = 0;
    m_ReflectionWidth = m_ReflectionHeight = 0;
    m_ReflectionReady = false;
}

bool GPURenderer3D::BeginPlanarReflection(float planeY,
                                          const Camera3D& camera,
                                          Camera3D& reflectionCamera,
                                          float frameDeltaTime) {
    if (!m_FBO || !std::isfinite(planeY) ||
        !std::isfinite(camera.position.y) ||
        camera.position.y <= planeY + 0.05f) {
        return false;
    }
    // Cadencia adaptativa: frame pesado reusa a textura por 1-2
    // frames em vez de desenhar a cena espelhada toda vez. Plano
    // novo, textura velha ou camera longe forcam captura nova.
    const std::uint64_t age = m_FrameCounter - m_ReflectionFrame;
    const float camMoved = (camera.position - m_ReflectionCameraPos).Length();
    const bool force = !m_ReflectionReady ||
        std::abs(planeY - m_ReflectionPlaneY) > 0.01f || age > 12 ||
        camMoved > 2.5f;
    if (!force) {
        // Reflexo distorcido nao precisa de 60 Hz: 30 Hz no leve,
        // ~12-20 Hz quando o frame ja esta pesado.
        const std::uint64_t cadence = frameDeltaTime > 0.040f ? 6
                                    : frameDeltaTime > 0.025f ? 4 : 3;
        if (age < cadence) return false;
    }
    // Baixa resolucao: teto de 256 px. O reflexo e distorcido
    // pelas ondas, nao precisa de nitidez total.
    const float scale = std::min(0.30f, 192.0f /
        static_cast<float>(std::max(std::max(m_Width, m_Height), 1)));
    const int reflW = std::max(64, static_cast<int>(m_Width * scale));
    const int reflH = std::max(64, static_cast<int>(m_Height * scale));
    if (!EnsureReflectionFBO(reflW, reflH)) return false;

    reflectionCamera = camera;
    reflectionCamera.position.y = 2.0f * planeY - camera.position.y;
    reflectionCamera.target.y = 2.0f * planeY - camera.target.y;
    reflectionCamera.up.y = -camera.up.y;
    m_ReflectionVP = reflectionCamera.GetViewProjectionMatrix();
    m_ReflectionPlaneY = planeY;
    m_ReflectionCameraPos = camera.position;

    glBindFramebuffer(GL_FRAMEBUFFER, m_ReflectionFBO);
    glViewport(0, 0, reflW, reflH);
    // Alfa 0 = sem objeto (o ceu do reflexo e analitico no shader).
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    // Camera espelhada inverte o winding: cull na frente equivale
    // ao cull de tras da camera normal.
    glCullFace(GL_FRONT);
    // Sem tonemap/gama aqui: a agua aplica o ACES dela por cima,
    // senao o reflexo escureceria duas vezes.
    m_SavedToneMapping = m_ToneMappingEnabled;
    m_SavedGammaCorrection = m_GammaCorrectionEnabled;
    m_ToneMappingEnabled = false;
    m_GammaCorrectionEnabled = false;
    m_ReflectionPass = true;
    return true;
}

void GPURenderer3D::EndPlanarReflection() {
    if (!m_ReflectionPass) return;
    m_ReflectionPass = false;
    m_ToneMappingEnabled = m_SavedToneMapping;
    m_GammaCorrectionEnabled = m_SavedGammaCorrection;
    glBindFramebuffer(GL_FRAMEBUFFER, m_FBO);
    glViewport(0, 0, m_Width, m_Height);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                        GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    m_ReflectionReady = true;
    m_ReflectionFrame = m_FrameCounter;
}

void GPURenderer3D::DestroyShadowMaps() {
    if (m_SunShadowFBO) glDeleteFramebuffers(1, &m_SunShadowFBO);
    if (m_SunShadowTexture) glDeleteTextures(1, &m_SunShadowTexture);
    if (m_SpotShadowFBO) glDeleteFramebuffers(1, &m_SpotShadowFBO);
    if (m_SpotShadowTexture) glDeleteTextures(1, &m_SpotShadowTexture);
    m_SunShadowFBO = m_SunShadowTexture = 0;
    m_SpotShadowFBO = m_SpotShadowTexture = 0;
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
        m_uAlbedoMap    = glGetUniformLocation(m_MeshProg, "uAlbedoMap");
        m_uMetallicMap  = glGetUniformLocation(m_MeshProg, "uMetallicMap");
        m_uRoughnessMap = glGetUniformLocation(m_MeshProg, "uRoughnessMap");
        m_uNormalMap    = glGetUniformLocation(m_MeshProg, "uNormalMap");
        m_uAOMap        = glGetUniformLocation(m_MeshProg, "uAOMap");
        m_uEmissiveMap  = glGetUniformLocation(m_MeshProg, "uEmissiveMap");
        m_uNormalScale  = glGetUniformLocation(m_MeshProg, "uNormalScale");
        m_uAO           = glGetUniformLocation(m_MeshProg, "uAO");
        m_uHasAlbedoMap = glGetUniformLocation(m_MeshProg, "uHasAlbedoMap");
        m_uHasMetallicMap = glGetUniformLocation(m_MeshProg, "uHasMetallicMap");
        m_uHasRoughnessMap = glGetUniformLocation(m_MeshProg, "uHasRoughnessMap");
        m_uHasNormalMap = glGetUniformLocation(m_MeshProg, "uHasNormalMap");
        m_uHasAOMap     = glGetUniformLocation(m_MeshProg, "uHasAOMap");
        m_uHasEmissiveMap = glGetUniformLocation(m_MeshProg, "uHasEmissiveMap");
        m_uUVTiling     = glGetUniformLocation(m_MeshProg, "uUVTiling");
        m_uUVOffset     = glGetUniformLocation(m_MeshProg, "uUVOffset");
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
        m_uLightVP      = glGetUniformLocation(m_MeshProg, "uLightVP");
        m_uSpotLightVP  = glGetUniformLocation(m_MeshProg, "uSpotLightVP");
        m_uShadowMap    = glGetUniformLocation(m_MeshProg, "uShadowMap");
        m_uSpotShadowMap = glGetUniformLocation(m_MeshProg, "uSpotShadowMap");
        m_uSunShadowEnabled = glGetUniformLocation(m_MeshProg, "uSunShadowEnabled");
        m_uSpotShadowEnabled = glGetUniformLocation(m_MeshProg, "uSpotShadowEnabled");
        m_uShadowStrength = glGetUniformLocation(m_MeshProg, "uShadowStrength");
        m_uShadowTexelWorld = glGetUniformLocation(m_MeshProg, "uShadowTexelWorld");
        m_uShadowedPointLightIndex =
            glGetUniformLocation(m_MeshProg, "uShadowedPointLightIndex");
        m_uClipBelowPlane = glGetUniformLocation(m_MeshProg, "uClipBelowPlane");
        m_uClipPlaneY = glGetUniformLocation(m_MeshProg, "uClipPlaneY");
        {
            static const char* kWaterNames[8] = {"uWaterFx", "uWaterCaustics", "uWaterTime",
                "uWaterBoxMin", "uWaterBoxMax", "uWaterWave", "uWaterDeep", "uWaterShallow"};
            for (int i = 0; i < 8; ++i) m_uWater[i] = glGetUniformLocation(m_MeshProg, kWaterNames[i]);
        }
        m_uPointLightCount = glGetUniformLocation(m_MeshProg, "uPointLightCount");
        m_uPointLightPos = glGetUniformLocation(m_MeshProg, "uPointLightPos[0]");
        m_uPointLightColor = glGetUniformLocation(m_MeshProg, "uPointLightColor[0]");
        m_uPointLightRange = glGetUniformLocation(m_MeshProg, "uPointLightRange[0]");
        m_uPointLightDir = glGetUniformLocation(m_MeshProg, "uPointLightDir[0]");
        m_uPointLightCosAngle = glGetUniformLocation(m_MeshProg, "uPointLightCosAngle[0]");
    }

    // ── Shadow depth program ──────────────────────────────────
    {
        GLuint v = CompileShader(GL_VERTEX_SHADER, kShadowVert);
        GLuint f = CompileShader(GL_FRAGMENT_SHADER, kShadowFrag);
        m_ShadowProg = LinkProgram(v, f);
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        if (!m_ShadowProg) LOGE("Shadow shader falhou; cena segue sem sombra");
        m_shadowModel = glGetUniformLocation(m_ShadowProg, "uModel");
        m_shadowLightVP = glGetUniformLocation(m_ShadowProg, "uLightVP");
    }

    // ── Grid program ──────────────────────────────────────────
    {
        GLuint v = CompileShader(GL_VERTEX_SHADER,   kGridVert);
        GLuint f = CompileShader(GL_FRAGMENT_SHADER, kGridFrag);
        m_GridProg = LinkProgram(v, f);
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        if (!m_GridProg) LOGE("Grid shader falhou; cena segue sem grade");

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
        if (!m_SkyProg) LOGE("Sky shader falhou; DrawSky usa cor do horizonte");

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
        m_sTime = glGetUniformLocation(m_SkyProg, "uTime");
    }

    {
        GLuint v = CompileShader(GL_VERTEX_SHADER, kWaterVert);
        GLuint f = CompileShader(GL_FRAGMENT_SHADER, kWaterFrag);
        m_WaterProg = LinkProgram(v, f);
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        if (!m_WaterProg) {
            LOGE("Water shader falhou; usando fallback visivel");
            GLuint fv = CompileShader(GL_VERTEX_SHADER, kWaterFallbackVert);
            GLuint ff = CompileShader(GL_FRAGMENT_SHADER, kWaterFallbackFrag);
            m_WaterProg = LinkProgram(fv, ff);
            if (fv) glDeleteShader(fv);
            if (ff) glDeleteShader(ff);
        }
        m_wVP = glGetUniformLocation(m_WaterProg, "uVP");
        m_wPosition = glGetUniformLocation(m_WaterProg, "uPosition");
        m_wSize = glGetUniformLocation(m_WaterProg, "uSize");
        m_wDepth = glGetUniformLocation(m_WaterProg, "uDepth");
        m_wFx = glGetUniformLocation(m_WaterProg, "uFx");
        m_wRays = glGetUniformLocation(m_WaterProg, "uRays");
        m_wCaustics = glGetUniformLocation(m_WaterProg, "uCaustics");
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
        m_wBodies = glGetUniformLocation(m_WaterProg, "uBodies");
        m_wBodyCount = glGetUniformLocation(m_WaterProg, "uBodyCount");
        m_wBodyFoam = glGetUniformLocation(m_WaterProg, "uBodyFoam");
        m_wBodyMotion = glGetUniformLocation(m_WaterProg, "uBodyMotion");
        m_wReflectionTex = glGetUniformLocation(m_WaterProg, "uReflectionTex");
        m_wReflectionVP = glGetUniformLocation(m_WaterProg, "uReflectionVP");
        m_wReflectionEnabled = glGetUniformLocation(m_WaterProg, "uReflectionEnabled");
        for (int i = 0; i < 8; ++i) {
            const std::string name = "uRipples[" + std::to_string(i) + "]";
            m_wRipples[i] = glGetUniformLocation(m_WaterProg, name.c_str());
            const std::string shapeName = "uRippleShapes[" + std::to_string(i) + "]";
            m_wRippleShapes[i] = glGetUniformLocation(m_WaterProg, shapeName.c_str());
        }
        m_wPatch = glGetUniformLocation(m_WaterProg, "uPatch");
        m_wGridCell = glGetUniformLocation(m_WaterProg, "uGridCell");
    }

    // ── Gotas do splash (instanciadas) ───────────────────────
    {
        GLuint v = CompileShader(GL_VERTEX_SHADER, kWaterDropVert);
        GLuint f = CompileShader(GL_FRAGMENT_SHADER, kWaterDropFrag);
        m_DropProg = LinkProgram(v, f);
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        if (!m_DropProg) LOGE("Shader das gotas falhou; splash sem gotas");
        m_dVP = glGetUniformLocation(m_DropProg, "uVP");
        m_dTime = glGetUniformLocation(m_DropProg, "uTime");
        m_dCameraPos = glGetUniformLocation(m_DropProg, "uCameraPos");
        m_dLightDir = glGetUniformLocation(m_DropProg, "uLightDir");
        m_dLightColor = glGetUniformLocation(m_DropProg, "uLightColor");
        m_dShallowColor = glGetUniformLocation(m_DropProg, "uShallowColor");
        m_dDeepColor = glGetUniformLocation(m_DropProg, "uDeepColor");
        m_dSkyHorizonColor = glGetUniformLocation(m_DropProg, "uSkyHorizonColor");
    }

    // ── Billboard program ─────────────────────────────────────
    {
        GLuint v = CompileShader(GL_VERTEX_SHADER,   kBillboardVert);
        GLuint f = CompileShader(GL_FRAGMENT_SHADER, kBillboardFrag);
        m_BillboardProg = LinkProgram(v, f);
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        if (!m_BillboardProg) LOGE("Billboard shader falhou");

        m_bMVP     = glGetUniformLocation(m_BillboardProg, "uMVP");
        m_bTexture = glGetUniformLocation(m_BillboardProg, "uTexture");
        m_bTint    = glGetUniformLocation(m_BillboardProg, "uTint");
    }

    m_ShadersReady = true;
    return true;
}

void GPURenderer3D::DestroyShaders() {
    if (m_MeshProg) { glDeleteProgram(m_MeshProg); m_MeshProg = 0; }
    if (m_ShadowProg) { glDeleteProgram(m_ShadowProg); m_ShadowProg = 0; }
    if (m_GridProg) { glDeleteProgram(m_GridProg); m_GridProg = 0; }
    if (m_SkyProg)  { glDeleteProgram(m_SkyProg);  m_SkyProg  = 0; }
    if (m_WaterProg) { glDeleteProgram(m_WaterProg); m_WaterProg = 0; }
    if (m_DropProg) { glDeleteProgram(m_DropProg); m_DropProg = 0; }
    if (m_BillboardProg) { glDeleteProgram(m_BillboardProg); m_BillboardProg = 0; }
    for (auto& [key, tex] : m_BillboardTextures) {
        (void)key;
        if (tex) glDeleteTextures(1, &tex);
    }
    m_BillboardTextures.clear();
    for (auto& [key, tex] : m_MaterialTextures) {
        (void)key;
        if (tex) glDeleteTextures(1, &tex);
    }
    m_MaterialTextures.clear();
    if (m_BillboardVAO) glDeleteVertexArrays(1, &m_BillboardVAO);
    if (m_BillboardVBO) glDeleteBuffers(1, &m_BillboardVBO);
    m_BillboardVAO = 0;
    m_BillboardVBO = 0;
    m_BillboardReady = false;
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
    m_Volume = m_PendingVolume;
    m_PendingVolume.active = false;
    ++m_FrameCounter;
    m_Width  = width;
    m_Height = height;

    if (!CompileShaders())     return false;
    if (!EnsureFBO(width, height)) return false;
    ReleaseQueuedMeshes();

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

void GPURenderer3D::QueueMeshRelease(const Geometry::Mesh3D& mesh) {
    m_PendingMeshReleases.insert(&mesh);
    m_SunShadowReady = false;
    m_SpotShadowReady = false;
}

void GPURenderer3D::QueueMaterialTextureRelease(
    const std::shared_ptr<Texture2D>& texture) {
    if (texture) m_PendingMaterialTextureReleases.insert(texture.get());
}

std::size_t GPURenderer3D::GetMeshMemoryUsage(
    const Geometry::Mesh3D& mesh) const noexcept {
    if (!m_MeshCache.contains(&mesh)) return 0;
    return mesh.vertices.size() * sizeof(Geometry::Vertex3D) +
           mesh.indices.size() * sizeof(std::uint32_t);
}

void GPURenderer3D::ReleaseQueuedMeshes() {
    for (const void* key : m_PendingMeshReleases) {
        const auto mesh = m_MeshCache.find(key);
        if (mesh == m_MeshCache.end()) continue;
        if (mesh->second.vao) glDeleteVertexArrays(1, &mesh->second.vao);
        if (mesh->second.vbo) glDeleteBuffers(1, &mesh->second.vbo);
        if (mesh->second.ebo) glDeleteBuffers(1, &mesh->second.ebo);
        m_MeshCache.erase(mesh);
    }
    m_PendingMeshReleases.clear();
    for (const Texture2D* key : m_PendingMaterialTextureReleases) {
        const auto texture = m_MaterialTextures.find(key);
        if (texture == m_MaterialTextures.end()) continue;
        if (texture->second) glDeleteTextures(1, &texture->second);
        m_MaterialTextures.erase(texture);
    }
    m_PendingMaterialTextureReleases.clear();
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
void GPURenderer3D::SetShadowStrength(float strength) noexcept {
    if (std::isfinite(strength)) m_ShadowStrength = std::clamp(strength, 0.0f, 2.0f);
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
    if (!m_SkyEnabled) return;
    // Estado limpo: passe anterior (reflexo/sombra) nao pode deixar
    // FBO/viewport/scissor/blend errados e apagar o ceu.
    glBindFramebuffer(GL_FRAMEBUFFER, m_FBO);
    glViewport(0, 0, m_Width, m_Height);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    if (!m_SkyProg) {
        const Color& h = m_SkySettings.horizonColor;
        glClearColor(h.r, h.g, h.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                            GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        return;
    }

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
    // Base quente do sol (1, 0.92, 0.78) tingida pela cor escolhida no
    // nó do sol; com a cor padrão (1,1,1) o visual não muda.
    const Color sunColor{sunBrightness * m_SkySettings.sunColor.r,
                         sunBrightness * 0.92f * m_SkySettings.sunColor.g,
                         sunBrightness * 0.78f * m_SkySettings.sunColor.b, 1.0f};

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
    glUniform1f(m_sTime, m_Time);

    glBindVertexArray(m_QuadVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                        GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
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
    // Tangent frame used by the normal-map path in the PBR shader.
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(Geometry::Vertex3D),
                          reinterpret_cast<void*>(offsetof(Geometry::Vertex3D, tangent)));
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, sizeof(Geometry::Vertex3D),
                          reinterpret_cast<void*>(offsetof(Geometry::Vertex3D, bitangent)));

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
    DrawMeshInternal(mesh, modelMatrix, camera, material);
}

void GPURenderer3D::DrawMeshPart(const Geometry::Mesh3D& mesh,
                                 const Math::Matrix4x4& modelMatrix,
                                 const Camera3D& camera,
                                 const Material3D& material,
                                 size_t indexStart,
                                 size_t indexCount) {
    DrawMeshInternal(mesh, modelMatrix, camera, material, indexStart, indexCount);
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
                                   float time,
                                   float radius,
                                   float amplitude,
                                   float velX,
                                   float velZ) noexcept {
    if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
        !std::isfinite(position.z) || !std::isfinite(strength) ||
        !std::isfinite(time)) {
        return;
    }
    // Prefere um slot livre/expirado; sem nenhum, reutiliza primeiro
    // o ripple fraco mais antigo (esteira/bob) e so depois o impacto
    // forte mais antigo -- a esteira continua nao pode apagar a
    // coroa do impacto que acabou de acontecer.
    int slot = -1;
    int weakSlot = -1;
    float weakOldest = 0.0f;
    int anySlot = 0;
    float oldest = m_WaterRipples[0].birthTime;
    for (int i = 0; i < 8; ++i) {
        const float age = time - m_WaterRipples[i].birthTime;
        if (m_WaterRipples[i].strength <= 0.001f || age > 3.2f) {
            slot = i;
            break;
        }
        if (m_WaterRipples[i].strength < 0.45f &&
            (weakSlot < 0 || m_WaterRipples[i].birthTime < weakOldest)) {
            weakSlot = i;
            weakOldest = m_WaterRipples[i].birthTime;
        }
        if (m_WaterRipples[i].birthTime < oldest) {
            oldest = m_WaterRipples[i].birthTime;
            anySlot = i;
        }
    }
    if (slot < 0) slot = weakSlot >= 0 ? weakSlot : anySlot;
    m_WaterRipples[slot] = {position, std::clamp(strength, 0.0f, 2.0f), time,
                            std::isfinite(radius) ? std::clamp(radius, 0.08f, 3.0f) : 0.4f,
                            std::isfinite(amplitude) ? std::clamp(amplitude, 0.0f, 1.6f) : 0.0f,
                            std::isfinite(velX) ? std::clamp(velX, -25.0f, 25.0f) : 0.0f,
                            std::isfinite(velZ) ? std::clamp(velZ, -25.0f, 25.0f) : 0.0f};
    // Gotas so em impacto de verdade (esteira/bob sao fracos e nao
    // jogam agua para o ar). Quantidade escala com forca/amplitude.
    if (strength >= 0.55f) {
        const float amp = std::isfinite(amplitude) ? std::clamp(amplitude, 0.0f, 1.6f) : 0.0f;
        const int count = static_cast<int>(std::clamp(
            40.0f + strength * 55.0f + amp * 60.0f, 40.0f, 180.0f));
        SpawnWaterDrops(position.x, position.y, position.z,
                        m_WaterRipples[slot].radius, strength, amp,
                        m_WaterRipples[slot].velX, m_WaterRipples[slot].velZ,
                        time, count, 1.0f);
    }
}

void GPURenderer3D::SpawnWaterDrops(float cx, float cy, float cz, float radius,
                                    float strength, float amplitude,
                                    float velX, float velZ, float time,
                                    int count, float speedScale) noexcept {
    // RNG proprio (LCG): sem <random> no caminho quente e com
    // sequencia estavel entre frames.
    const auto rand01 = [this]() {
        m_DropSeed = m_DropSeed * 1664525u + 1013904223u;
        return static_cast<float>((m_DropSeed >> 9) & 0x7FFFFFu) /
               static_cast<float>(0x800000u);
    };
    const float energy = (0.45f + 0.55f * std::clamp(amplitude, 0.0f, 1.6f) +
                          0.25f * std::clamp(strength, 0.0f, 2.0f)) * speedScale;
    const int numJets = 5 + static_cast<int>(rand01() * 4.0f);
    const float jetPhase = rand01() * 6.2831853f;
    for (int i = 0; i < count; ++i) {
        WaterDrop& drop = m_WaterDrops[m_WaterDropCursor];
        m_WaterDropCursor = (m_WaterDropCursor + 1) % kMaxWaterDrops;
        const float tier = static_cast<float>(i) / static_cast<float>(std::max(count, 1));
        if (tier < 0.45f) {
            // 1) Jatos da coroa: agrupados em "dedos" angulares, gotas maiores.
            const int jetIdx = static_cast<int>(rand01() * static_cast<float>(numJets));
            const float baseAng = jetPhase + (static_cast<float>(jetIdx) / static_cast<float>(numJets)) * 6.2831853f;
            const float ang = baseAng + (rand01() - 0.5f) * 0.42f;
            const float rr = radius * (0.76f + 0.34f * rand01());
            const float outSpeed = (1.1f + 2.2f * rand01()) * energy;
            drop.pos[0] = cx + std::cos(ang) * rr;
            drop.pos[1] = cy + 0.08f + 0.30f * amplitude * rand01();
            drop.pos[2] = cz + std::sin(ang) * rr;
            drop.size = 0.018f + 0.030f * rand01() * (0.75f + 0.45f * energy);
            drop.vel[0] = std::cos(ang) * outSpeed + velX * 0.38f;
            drop.vel[1] = (2.8f + 3.8f * rand01()) * energy;
            drop.vel[2] = std::sin(ang) * outSpeed + velZ * 0.38f;
            drop.birth = time + rand01() * 0.10f;
        } else if (tier < 0.80f) {
            // 2) Spray fino / nevoa: gotas menores, mais rapidas e espalhadas.
            const float ang = rand01() * 6.2831853f;
            const float rr = radius * (0.62f + 0.62f * rand01());
            const float outSpeed = (1.4f + 3.1f * rand01()) * energy;
            drop.pos[0] = cx + std::cos(ang) * rr;
            drop.pos[1] = cy + 0.10f + 0.35f * amplitude * rand01();
            drop.pos[2] = cz + std::sin(ang) * rr;
            drop.size = 0.008f + 0.015f * rand01() * (0.7f + 0.4f * energy);
            drop.vel[0] = std::cos(ang) * outSpeed + velX * 0.32f;
            drop.vel[1] = (3.2f + 4.4f * rand01()) * energy;
            drop.vel[2] = std::sin(ang) * outSpeed + velZ * 0.32f;
            drop.birth = time + 0.02f + rand01() * 0.14f;
        } else {
            // 3) Rebote central secundario: nasce um pouco depois no meio.
            const float ang = rand01() * 6.2831853f;
            const float rr = radius * (0.12f + 0.38f * rand01());
            const float outSpeed = (0.35f + 1.15f * rand01()) * energy;
            drop.pos[0] = cx + std::cos(ang) * rr;
            drop.pos[1] = cy + 0.05f + 0.20f * amplitude * rand01();
            drop.pos[2] = cz + std::sin(ang) * rr;
            drop.size = 0.014f + 0.024f * rand01() * (0.7f + 0.45f * energy);
            drop.vel[0] = std::cos(ang) * outSpeed + velX * 0.20f;
            drop.vel[1] = (2.2f + 3.2f * rand01()) * energy;
            drop.vel[2] = std::sin(ang) * outSpeed + velZ * 0.20f;
            drop.birth = time + 0.10f + rand01() * 0.20f;
        }
    }
}

int GPURenderer3D::GetWaterDropCount(float time) const noexcept {
    if (!std::isfinite(time)) return 0;
    int count = 0;
    for (const auto& drop : m_WaterDrops) {
        const float age = time - drop.birth;
        const float life = (drop.vel[1] +
            std::sqrt(drop.vel[1] * drop.vel[1] + 2.0f)) / 9.8f;
        if (age >= 0.0f && age <= life) ++count;
    }
    return count;
}

void GPURenderer3D::SetWaterBodies(const float* xyzr, int count) noexcept {
    m_WaterBodyCount = xyzr ? std::clamp(count, 0, 4) : 0;
    for (int i = 0; i < m_WaterBodyCount * 4; ++i) m_WaterBodies[i] = xyzr[i];
    // Reseta a atividade: quem nao mandar SetWaterBodyFoam continua
    // vendo o anel cheio (comportamento antigo), mas quem mandar
    // zero para um corpo parado nao fica com a espuma grudada nele.
    for (int i = m_WaterBodyCount; i < 4; ++i) m_WaterBodyFoam[i] = 1.0f;
    // Movimento tambem reseta: quem nao mandar SetWaterBodyMotion
    // nao fica com bow wave/esteira fantasma do quadro anterior.
    for (float& v : m_WaterBodyMotion) v = 0.0f;
}

void GPURenderer3D::SetWaterBodyMotion(const float* motion, int count) noexcept {
    const int n = motion ? std::clamp(count, 0, 4) : 0;
    for (int i = 0; i < n; ++i) {
        m_WaterBodyMotion[i * 4 + 0] =
            std::isfinite(motion[i * 4 + 0]) ? std::clamp(motion[i * 4 + 0], -25.0f, 25.0f) : 0.0f;
        m_WaterBodyMotion[i * 4 + 1] =
            std::isfinite(motion[i * 4 + 1]) ? std::clamp(motion[i * 4 + 1], -25.0f, 25.0f) : 0.0f;
        m_WaterBodyMotion[i * 4 + 2] =
            std::isfinite(motion[i * 4 + 2]) ? std::clamp(motion[i * 4 + 2], 0.0f, 1.0f) : 0.0f;
        m_WaterBodyMotion[i * 4 + 3] =
            std::isfinite(motion[i * 4 + 3]) ? std::clamp(motion[i * 4 + 3], 0.0f, 1.0f) : 0.0f;
    }
    for (int i = n * 4; i < 16; ++i) m_WaterBodyMotion[i] = 0.0f;
}

void GPURenderer3D::SetWaterBodyFoam(const float* foam, int count) noexcept {
    const int n = foam ? std::clamp(count, 0, 4) : 0;
    for (int i = 0; i < n; ++i) m_WaterBodyFoam[i] = std::clamp(foam[i], 0.0f, 1.0f);
    for (int i = n; i < 4; ++i) m_WaterBodyFoam[i] = 1.0f;
}

void GPURenderer3D::SetWaterDepth(float depth) noexcept {
    m_WaterDepth = std::isfinite(depth) ? std::clamp(depth, 0.0f, 500.0f) : 0.0f;
}

void GPURenderer3D::SetWaterEffects(int quality, bool rays, bool caustics) noexcept {
    m_FxQuality = std::clamp(quality, 0, 3);
    m_FxRays = rays;
    m_FxCaustics = caustics;
}

void GPURenderer3D::ClearWaterRipples() noexcept {
    for (auto& ripple : m_WaterRipples) ripple = {};
    for (auto& drop : m_WaterDrops) drop = WaterDrop{};
    m_WaterDropCursor = 0;
}

int GPURenderer3D::GetWaterRippleCount(float time) const noexcept {
    if (!std::isfinite(time)) return 0;
    int count = 0;
    for (const auto& ripple : m_WaterRipples) {
        const float age = time - ripple.birthTime;
        if (ripple.strength > 0.001f && age >= 0.0f && age <= 3.2f) ++count;
    }
    return count;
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
        // 96x96: celula 1,5x menor que os 64 antigos p/ a cavidade/
        // coroa de um corpo de ~2 m aparecer na malha de verdade.
        // Custo so de vertex (~9,4 mil vertices); o fragment, que e
        // o gargalo no Mali, nao muda.
        constexpr int segments = 96;
        std::vector<float> vertices;
        std::vector<uint16_t> indices;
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
                const uint16_t topLeft = static_cast<uint16_t>(z * (segments + 1) + x);
                const uint16_t topRight = static_cast<uint16_t>(topLeft + 1);
                const uint16_t bottomLeft = static_cast<uint16_t>(topLeft + segments + 1);
                const uint16_t bottomRight = static_cast<uint16_t>(bottomLeft + 1);
                indices.insert(indices.end(), {
                    topLeft, bottomRight, topRight,
                    topLeft, bottomLeft, bottomRight
                });
            }
        }
        std::vector<uint16_t> sides;
        const auto addEdge = [&](int start, int step, bool flip) {
            for (int i = 0; i < segments; ++i) {
                const int topA = start + i * step;
                const int topB = topA + step;
                const auto base = static_cast<uint16_t>(vertices.size() / 2);
                for (const int top : {topA, topB}) {
                    const float x = vertices[top * 2], z = vertices[top * 2 + 1];
                    vertices.push_back(x + 4.0f);
                    vertices.push_back(z);
                }
                const auto a = static_cast<uint16_t>(topA);
                const auto b = static_cast<uint16_t>(topB);
                const auto next = static_cast<uint16_t>(base + 1);
                if (flip) sides.insert(sides.end(), {a, base, b, b, base, next});
                else sides.insert(sides.end(), {a, b, base, b, next, base});
            }
        };
        addEdge(0, 1, false);
        addEdge(segments * (segments + 1), 1, true);
        addEdge(0, segments + 1, true);
        addEdge(segments, segments + 1, false);
        const auto floorBase = static_cast<uint16_t>(vertices.size() / 2);
        for (const auto& [x, z] : {std::pair{-0.5f, -0.5f}, std::pair{0.5f, -0.5f},
                                   std::pair{0.5f, 0.5f}, std::pair{-0.5f, 0.5f}}) {
            vertices.push_back(x + 8.0f);
            vertices.push_back(z);
        }
        const auto corner = [floorBase](int c) { return static_cast<uint16_t>(floorBase + c); };
        sides.insert(sides.begin(), {corner(0), corner(1), corner(2),
                                     corner(0), corner(2), corner(3)});
        indices.insert(indices.begin(), sides.begin(), sides.end());
        m_WaterIndexCount = static_cast<GLsizei>(indices.size());
        m_WaterSideIndexCount = static_cast<GLsizei>(sides.size());
        glGenVertexArrays(1, &m_WaterVAO);
        glGenBuffers(1, &m_WaterVBO);
        glGenBuffers(1, &m_WaterEBO);
        glBindVertexArray(m_WaterVAO);
        glBindBuffer(GL_ARRAY_BUFFER, m_WaterVBO);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                     vertices.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_WaterEBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(indices.size() * sizeof(uint16_t)),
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
    glUniform1f(m_wDepth, m_WaterDepth);
    glUniform1i(m_wFx, m_FxQuality);
    glUniform1f(m_wRays, m_FxRays ? 1.0f : 0.0f);
    glUniform1f(m_wCaustics, m_FxCaustics ? 1.0f : 0.0f);
    // Guarda o bloco para os objetos do proximo quadro (desenhados
    // antes da agua). So o primeiro no de agua ilumina os objetos.
    if (!m_PendingVolume.active && m_FxQuality > 0 && !m_ReflectionPass) {
        const float depth = m_WaterDepth > 0.0f ? m_WaterDepth : 2.0f;
        m_PendingVolume = WaterVolume{
            true,
            {position.x - width * 0.5f, position.y - depth - 0.05f, position.z - length * 0.5f},
            {position.x + width * 0.5f, position.y, position.z + length * 0.5f},
            {waveSpeed, waveScale, waveHeight},
            {deepColor.r, deepColor.g, deepColor.b},
            {shallowColor.r, shallowColor.g, shallowColor.b},
            time, m_FxCaustics};
    }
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
    for (int i = 0; i < 8; ++i) {
        const auto& ripple = m_WaterRipples[i];
        const float age = time - ripple.birthTime;
        if (!std::isfinite(ripple.birthTime) || age < 0.0f || age > 3.2f ||
            ripple.strength <= 0.001f) {
            continue;
        }
        glUniform4f(m_wRipples[rippleCount],
                    ripple.position.x, ripple.position.z, ripple.birthTime, ripple.strength);
        glUniform4f(m_wRippleShapes[rippleCount],
                    ripple.radius, ripple.amplitude, ripple.velX, ripple.velZ);
        ++rippleCount;
    }
    glUniform1i(m_wRippleCount, rippleCount);
    if (m_WaterBodyCount > 0) glUniform4fv(m_wBodies, m_WaterBodyCount, m_WaterBodies);
    glUniform1i(m_wBodyCount, m_WaterBodyCount);
    if (m_wBodyFoam >= 0) glUniform1fv(m_wBodyFoam, 4, m_WaterBodyFoam);
    if (m_wBodyMotion >= 0 && m_WaterBodyCount > 0)
        glUniform4fv(m_wBodyMotion, m_WaterBodyCount, m_WaterBodyMotion);
    // Patch denso local: sem ele, numa agua grande a celula da
    // grade principal (tamanho/96) e maior que a coroa e o impacto
    // some entre vertices -- foi o que o Theo viu no celular.
    // Agua pequena ja tem celula fina e dispensa o patch.
    const float gridCell = std::max(width, length) / 96.0f;
    if (m_wGridCell >= 0) glUniform1f(m_wGridCell, gridCell);
    bool patchActive = false;
    float patchCx = 0.0f, patchCz = 0.0f, patchSpan = 0.0f;
    if (gridCell > 0.30f && m_wPatch >= 0) {
        float bestAge = 1e9f, bestRadius = 0.9f;
        for (int i = 0; i < 8; ++i) {
            const auto& ripple = m_WaterRipples[i];
            const float age = time - ripple.birthTime;
            if (ripple.strength < 0.5f || age < 0.0f || age > 1.4f) continue;
            if (age < bestAge) {
                bestAge = age;
                patchCx = ripple.position.x;
                patchCz = ripple.position.z;
                bestRadius = ripple.radius;
                patchActive = true;
            }
        }
        if (!patchActive) {
            for (int i = 0; i < m_WaterBodyCount; ++i) {
                if (m_WaterBodyMotion[i * 4 + 3] < 0.38f) continue;
                patchCx = m_WaterBodies[i * 4 + 0];
                patchCz = m_WaterBodies[i * 4 + 2];
                bestRadius = m_WaterBodies[i * 4 + 3];
                patchActive = true;
                break;
            }
        }
        if (patchActive) {
            // Patch menor: so precisa cobrir cavidade/coroa/gotas
            // (~2-3 raios), nao 30 m de superficie com fragment
            // completo. Area ~1/3 da anterior no impacto tipico.
            patchSpan = std::min(std::clamp(8.0f + 4.5f * bestRadius, 9.0f, 18.0f),
                                 std::min(width, length) * 0.92f);
            if (patchSpan < 6.0f) {
                patchActive = false;
            } else {
                // Centro dentro da agua (impacto na borda continua
                // dentro do circulo do patch).
                const float insetX = std::max(width * 0.5f - patchSpan * 0.32f, 0.0f);
                const float insetZ = std::max(length * 0.5f - patchSpan * 0.32f, 0.0f);
                patchCx = std::clamp(patchCx, position.x - insetX, position.x + insetX);
                patchCz = std::clamp(patchCz, position.z - insetZ, position.z + insetZ);
            }
        }
    }
    if (m_wPatch >= 0) {
        glUniform4f(m_wPatch, patchCx, patchCz, patchSpan,
                    patchActive ? -1.0f : 0.0f);
    }
    // Reflexo planar: so vale para a agua do plano capturado e com
    // textura recente (cadencia adaptativa pode reusar 1-2 frames).
    const bool reflectionUsable = m_ReflectionReady && m_ReflectionTex &&
        std::abs(position.y - m_ReflectionPlaneY) < 0.05f &&
        camera.position.y > m_ReflectionPlaneY + 0.02f &&
        m_FrameCounter - m_ReflectionFrame <= 14;
    glActiveTexture(GL_TEXTURE8);
    glBindTexture(GL_TEXTURE_2D, reflectionUsable ? m_ReflectionTex : 0);
    glUniform1i(m_wReflectionTex, 8);
    glUniform1i(m_wReflectionEnabled, reflectionUsable ? 1 : 0);
    if (reflectionUsable) {
        float reflVPF[16];
        MatToFloat(m_ReflectionVP, reflVPF);
        glUniformMatrix4fv(m_wReflectionVP, 1, GL_FALSE, reflVPF);
    }
    glActiveTexture(GL_TEXTURE0);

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
    // Superficie/laterais visiveis dos dois lados: estado de cull de
    // passe anterior (reflexo/sombra) nao pode apagar a agua.
    glDisable(GL_CULL_FACE);
    glDepthFunc(GL_LEQUAL);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glBindVertexArray(m_WaterVAO);
    const float blockDepth = m_WaterDepth > 0.0f ? m_WaterDepth : 2.0f;
    const bool cameraInside =
        std::abs(camera.position.x - position.x) < width * 0.5f &&
        std::abs(camera.position.z - position.z) < length * 0.5f &&
        camera.position.y < position.y && camera.position.y > position.y - blockDepth;
    if (cameraInside) {
        glCullFace(GL_FRONT);
        glDrawElements(GL_TRIANGLES, m_WaterIndexCount, GL_UNSIGNED_SHORT, nullptr);
        glCullFace(GL_BACK);
    } else if (camera.position.y > position.y && m_WaterSideIndexCount > 6) {
        // Camera acima: o piso do volume e uma camada transparente
        // de tela cheia atras da superficie (overdraw puro); a cor
        // de profundidade ja vem do shader da superficie. Desenha
        // so laterais + superficie.
        glDrawElements(GL_TRIANGLES, m_WaterSideIndexCount - 6,
                       GL_UNSIGNED_SHORT,
                       reinterpret_cast<const void*>(6 * sizeof(uint16_t)));
        glDrawElements(GL_TRIANGLES,
                       m_WaterIndexCount - m_WaterSideIndexCount,
                       GL_UNSIGNED_SHORT,
                       reinterpret_cast<const void*>(
                           static_cast<size_t>(m_WaterSideIndexCount) *
                           sizeof(uint16_t)));
    } else {
        glDrawElements(GL_TRIANGLES, m_WaterIndexCount, GL_UNSIGNED_SHORT, nullptr);
    }
    if (patchActive) {
        if (!m_WaterPatchVAO) {
            // 96 segmentos sobre ~9-18 m: celula de 0,09-0,19 m,
            // a coroa de um corpo de ~2 m ganha dezenas de vertices
            // com ~43% menos vertices que os 128 de antes.
            constexpr int patchSegments = 96;
            std::vector<float> patchVertices;
            std::vector<uint16_t> patchIndices;
            patchVertices.reserve((patchSegments + 1) * (patchSegments + 1) * 2);
            patchIndices.reserve(patchSegments * patchSegments * 6);
            for (int z = 0; z <= patchSegments; ++z) {
                for (int x = 0; x <= patchSegments; ++x) {
                    patchVertices.push_back(static_cast<float>(x) / patchSegments - 0.5f);
                    patchVertices.push_back(static_cast<float>(z) / patchSegments - 0.5f);
                }
            }
            for (int z = 0; z < patchSegments; ++z) {
                for (int x = 0; x < patchSegments; ++x) {
                    const uint16_t topLeft = static_cast<uint16_t>(z * (patchSegments + 1) + x);
                    const uint16_t topRight = static_cast<uint16_t>(topLeft + 1);
                    const uint16_t bottomLeft = static_cast<uint16_t>(topLeft + patchSegments + 1);
                    const uint16_t bottomRight = static_cast<uint16_t>(bottomLeft + 1);
                    patchIndices.insert(patchIndices.end(), {
                        topLeft, bottomRight, topRight,
                        topLeft, bottomLeft, bottomRight
                    });
                }
            }
            m_WaterPatchIndexCount = static_cast<GLsizei>(patchIndices.size());
            glGenVertexArrays(1, &m_WaterPatchVAO);
            glGenBuffers(1, &m_WaterPatchVBO);
            glGenBuffers(1, &m_WaterPatchEBO);
            glBindVertexArray(m_WaterPatchVAO);
            glBindBuffer(GL_ARRAY_BUFFER, m_WaterPatchVBO);
            glBufferData(GL_ARRAY_BUFFER,
                         static_cast<GLsizeiptr>(patchVertices.size() * sizeof(float)),
                         patchVertices.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_WaterPatchEBO);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                         static_cast<GLsizeiptr>(patchIndices.size() * sizeof(uint16_t)),
                         patchIndices.data(), GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
        }
        glUniform4f(m_wPatch, patchCx, patchCz, patchSpan, 1.0f);
        glBindVertexArray(m_WaterPatchVAO);
        glDrawElements(GL_TRIANGLES, m_WaterPatchIndexCount,
                       GL_UNSIGNED_SHORT, nullptr);
        glUniform4f(m_wPatch, patchCx, patchCz, patchSpan, 0.0f);
    }
    glBindVertexArray(0);

    // Gotas do splash: churn forte continua jogando um pouco de
    // agua para cima (com teto por tempo, sem virar fonte infinita)
    // e o draw instanciado roda uma vez por frame.
    if (m_DropProg && !m_ReflectionPass &&
        m_DropsDrawnFrame != m_FrameCounter) {
        m_DropsDrawnFrame = m_FrameCounter;
        if (time - m_LastChurnDropTime > 1.0f / 30.0f) {
            bool spawned = false;
            for (int i = 0; i < m_WaterBodyCount; ++i) {
                const float churn = m_WaterBodyMotion[i * 4 + 3];
                const float submerged = m_WaterBodyMotion[i * 4 + 2];
                if (churn < 0.72f || submerged < 0.03f || submerged > 0.985f) continue;
                SpawnWaterDrops(m_WaterBodies[i * 4 + 0], position.y,
                                m_WaterBodies[i * 4 + 2],
                                std::clamp(m_WaterBodies[i * 4 + 3], 0.15f, 3.0f),
                                churn, 0.5f,
                                m_WaterBodyMotion[i * 4 + 0],
                                m_WaterBodyMotion[i * 4 + 1],
                                time, 6, 0.42f);
                spawned = true;
            }
            if (spawned) m_LastChurnDropTime = time;
        }
        // So as gotas vivas sobem para a GPU (512 x 32 B no maximo).
        float dropData[kMaxWaterDrops * 8];
        int dropCount = 0;
        for (const auto& drop : m_WaterDrops) {
            const float age = time - drop.birth;
            const float life = (drop.vel[1] +
                std::sqrt(drop.vel[1] * drop.vel[1] + 2.0f)) / 9.8f;
            if (age < -0.15f || age > life) continue;
            float* dst = dropData + dropCount * 8;
            dst[0] = drop.pos[0]; dst[1] = drop.pos[1];
            dst[2] = drop.pos[2]; dst[3] = drop.size;
            dst[4] = drop.vel[0]; dst[5] = drop.vel[1];
            dst[6] = drop.vel[2]; dst[7] = drop.birth;
            ++dropCount;
        }
        if (dropCount > 0) {
            if (!m_DropVAO) {
                static const float kOctahedron[] = {
                    0,1,0, 1,0,0, 0,0,1,   0,1,0, 0,0,1, -1,0,0,
                    0,1,0, -1,0,0, 0,0,-1, 0,1,0, 0,0,-1, 1,0,0,
                    0,-1,0, 0,0,1, 1,0,0,  0,-1,0, -1,0,0, 0,0,1,
                    0,-1,0, 0,0,-1, -1,0,0, 0,-1,0, 1,0,0, 0,0,-1
                };
                glGenVertexArrays(1, &m_DropVAO);
                glGenBuffers(1, &m_DropVBO);
                glGenBuffers(1, &m_DropInstVBO);
                glBindVertexArray(m_DropVAO);
                glBindBuffer(GL_ARRAY_BUFFER, m_DropVBO);
                glBufferData(GL_ARRAY_BUFFER, sizeof(kOctahedron),
                             kOctahedron, GL_STATIC_DRAW);
                glEnableVertexAttribArray(0);
                glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE,
                                      3 * sizeof(float), nullptr);
                glBindBuffer(GL_ARRAY_BUFFER, m_DropInstVBO);
                glBufferData(GL_ARRAY_BUFFER,
                             kMaxWaterDrops * 8 * static_cast<GLsizeiptr>(sizeof(float)),
                             nullptr, GL_DYNAMIC_DRAW);
                glEnableVertexAttribArray(1);
                glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE,
                                      8 * sizeof(float), nullptr);
                glVertexAttribDivisor(1, 1);
                glEnableVertexAttribArray(2);
                glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE,
                                      8 * sizeof(float),
                                      reinterpret_cast<const void*>(4 * sizeof(float)));
                glVertexAttribDivisor(2, 1);
                glBindVertexArray(0);
                glBindBuffer(GL_ARRAY_BUFFER, 0);
            }
            glUseProgram(m_DropProg);
            glUniformMatrix4fv(m_dVP, 1, GL_FALSE, vpF);
            glUniform1f(m_dTime, time);
            glUniform3f(m_dCameraPos, camera.position.x, camera.position.y,
                        camera.position.z);
            Math::Vector3 sunDir = m_SkySettings.sunDirection;
            const float sunLen = sunDir.Length();
            if (sunLen > 1e-6f) sunDir = sunDir * (1.0f / sunLen);
            else sunDir = Math::Vector3(0.35f, 0.62f, 0.42f);
            glUniform3f(m_dLightDir, sunDir.x, sunDir.y, sunDir.z);
            glUniform3f(m_dLightColor, m_LightColor.r, m_LightColor.g,
                        m_LightColor.b);
            glUniform4f(m_dShallowColor, shallowColor.r, shallowColor.g,
                        shallowColor.b, shallowColor.a);
            glUniform4f(m_dDeepColor, deepColor.r, deepColor.g,
                        deepColor.b, deepColor.a);
            glUniform4f(m_dSkyHorizonColor, m_SkySettings.horizonColor.r,
                        m_SkySettings.horizonColor.g,
                        m_SkySettings.horizonColor.b,
                        m_SkySettings.horizonColor.a);
            glBindVertexArray(m_DropVAO);
            glBindBuffer(GL_ARRAY_BUFFER, m_DropInstVBO);
            glBufferSubData(GL_ARRAY_BUFFER, 0,
                            dropCount * 8 * static_cast<GLsizeiptr>(sizeof(float)),
                            dropData);
            glDrawArraysInstanced(GL_TRIANGLES, 0, 24, dropCount);
            glBindVertexArray(0);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            glUseProgram(m_WaterProg);
        }
    }
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glDepthMask(depthMaskWasEnabled);
    glDepthFunc(static_cast<GLenum>(depthFunc));
    if (depthTestWasEnabled == GL_FALSE) glDisable(GL_DEPTH_TEST);
    glBlendFuncSeparate(blendSrcRgb, blendDstRgb, blendSrcAlpha, blendDstAlpha);
    if (blendWasEnabled == GL_FALSE) glDisable(GL_BLEND);
}

void GPURenderer3D::DrawShadow(const Geometry::Mesh3D& mesh,
                               const Math::Matrix4x4&,
                               const Camera3D&,
                               float,
                               float) {}

void GPURenderer3D::RenderShadowMaps(
    const std::vector<ShadowCaster3D>& casters, const Camera3D& camera) {
    if (!m_ShadowProg) return;
    const bool hadSunShadow = m_SunShadowReady;
    const bool hadSpotShadow = m_SpotShadowReady;
    const int previousSpotIndex = m_ShadowedPointLightIndex;
    const bool castersChanged =
        casters.size() != m_LastShadowCasters.size() ||
        !std::equal(casters.begin(), casters.end(), m_LastShadowCasters.begin(),
                    [](const ShadowCaster3D& lhs, const ShadowCaster3D& rhs) {
                        return lhs.mesh == rhs.mesh &&
                               lhs.modelMatrix.m == rhs.modelMatrix.m &&
                               lhs.indexStart == rhs.indexStart &&
                               lhs.indexCount == rhs.indexCount;
                    });

    // Frustum adaptativo: antes eram sempre 120 m de largura no
    // mapa de 1024 = ~12 cm por texel, sombra blocada de perto.
    // Perto do chao/personagem o raio encolhe (texel de ~2-3 cm);
    // camera alta afasta e o raio cresce. Quantizado em degraus
    // p/ nao ficar redimensionando (e redesenhando) todo frame.
    const Math::Vector3 cameraForward = camera.GetForward();
    const float focusDistance = std::clamp(
        std::abs(camera.position.y) * 1.6f + 6.0f, 8.0f, 34.0f);
    const float wantedRadius = std::clamp(focusDistance * 1.1f, 10.0f, 45.0f);
    constexpr float kRadiusSteps[] = {10.0f, 14.0f, 20.0f, 28.0f, 38.0f, 45.0f};
    float sunRadius = kRadiusSteps[5];
    for (const float step : kRadiusSteps) {
        if (wantedRadius <= step) { sunRadius = step; break; }
    }
    m_ShadowTexelWorld = (sunRadius * 2.0f) /
                         static_cast<float>(kSunShadowResolution);
    Math::Vector3 center = camera.position + cameraForward * focusDistance;
    // Trava o centro na grade de texels do mapa: a sombra para de
    // tremer/cintilar quando a camera anda devagar.
    {
        const Math::Vector3 lightDir = m_LightDirection.Normalized();
        const Math::Vector3 upHint =
            std::abs(lightDir.y) > 0.95f ? Math::Vector3(0.0f, 0.0f, 1.0f)
                                         : Math::Vector3::Up;
        const Math::Vector3 right = upHint.Cross(lightDir).Normalized();
        const Math::Vector3 lightUpAxis = lightDir.Cross(right);
        const float texelWorld = (sunRadius * 2.0f) /
                                 static_cast<float>(kSunShadowResolution);
        const float snappedRight =
            std::floor(center.Dot(right) / texelWorld) * texelWorld;
        const float snappedUp =
            std::floor(center.Dot(lightUpAxis) / texelWorld) * texelWorld;
        center = center + right * (snappedRight - center.Dot(right)) +
                 lightUpAxis * (snappedUp - center.Dot(lightUpAxis));
    }
    const Math::Vector3 lightUp =
        std::abs(Math::Vector3::Dot(m_LightDirection, Math::Vector3::Up)) > 0.95f
            ? Math::Vector3(0.0f, 0.0f, 1.0f)
            : Math::Vector3::Up;
    const Math::Vector3 sunEye = center - m_LightDirection * (sunRadius * 2.0f);
    m_SunLightVP =
        Math::Matrix4x4::Orthographic(-sunRadius, sunRadius, -sunRadius, sunRadius,
                                      0.1f, sunRadius * 4.0f) *
        Math::Matrix4x4::LookAt(sunEye, center, lightUp);
    // Sem objetos ou sol abaixo do horizonte: sem passe, sem custo.
    // Se o mapa de 1024 falhar no aparelho, tenta 512 e 256 antes de
    // desistir; se tudo falhar, a cena segue sem sombra (fallback).
    m_SunShadowReady = false;
    if (!casters.empty() && m_LightDirection.y < 0.03f) {
        for (const int resolution :
             {kSunShadowResolution, 512, 256}) {
            if (EnsureShadowMap(m_SunShadowFBO, m_SunShadowTexture,
                                resolution)) {
                if (!hadSunShadow || castersChanged ||
                    m_SunLightVP.m != m_LastSunLightVP.m) {
                    RenderShadowDepthPass(casters, m_SunLightVP,
                                          m_SunShadowFBO, resolution);
                }
                m_SunShadowReady = true;
                break;
            }
        }
    }

    m_SpotShadowReady = false;
    m_ShadowedPointLightIndex = -1;
    for (size_t i = 0; i < m_PointLights.size(); ++i) {
        const auto& light = m_PointLights[i];
        if (light.cosConeAngle <= -1.5f || light.range <= 0.1f ||
            light.intensity <= 0.0f) {
            continue;
        }
        const Math::Vector3 direction =
            light.direction.LengthSquared() > 1e-6f
                ? light.direction.Normalized()
                : Math::Vector3(0.0f, -1.0f, 0.0f);
        const float coneAngle = std::acos(std::clamp(light.cosConeAngle, -0.99f, 0.99f));
        const float fov = std::clamp(coneAngle * 2.0f, 0.17453293f, 3.05432619f);
        const Math::Vector3 spotUp =
            std::abs(Math::Vector3::Dot(direction, Math::Vector3::Up)) > 0.95f
                ? Math::Vector3(0.0f, 0.0f, 1.0f)
                : Math::Vector3::Up;
        m_SpotLightVP =
            Math::Matrix4x4::Perspective(fov, 1.0f, 0.05f, light.range) *
            Math::Matrix4x4::LookAt(light.position, light.position + direction, spotUp);
        if (EnsureShadowMap(m_SpotShadowFBO, m_SpotShadowTexture,
                            kSpotShadowResolution)) {
            if (!hadSpotShadow || castersChanged || previousSpotIndex != static_cast<int>(i) ||
                m_SpotLightVP.m != m_LastSpotLightVP.m) {
                RenderShadowDepthPass(casters, m_SpotLightVP, m_SpotShadowFBO,
                                      kSpotShadowResolution);
            }
            m_SpotShadowReady = true;
            m_ShadowedPointLightIndex = static_cast<int>(i);
        } else {
            m_SpotShadowReady = false;
            m_ShadowedPointLightIndex = -1;
        }
        break;
    }

    // So copia quando mudou: atribuir todo frame realocava o vetor.
    if (castersChanged) m_LastShadowCasters = casters;
    m_LastSunLightVP = m_SunLightVP;
    if (m_SpotShadowReady) m_LastSpotLightVP = m_SpotLightVP;
    glBindFramebuffer(GL_FRAMEBUFFER, m_FBO);
    glViewport(0, 0, m_Width, m_Height);
}

void GPURenderer3D::RenderShadowDepthPass(
    const std::vector<ShadowCaster3D>& casters,
    const Math::Matrix4x4& lightVP, GLuint framebuffer, int resolution) {
    GLint previousFramebuffer = 0;
    GLint previousViewport[4] = {};
    GLint previousDepthFunc = GL_LESS;
    GLboolean previousDepthMask = GL_TRUE;
    GLboolean previousBlend = GL_FALSE;
    GLboolean previousCull = GL_FALSE;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFramebuffer);
    glGetIntegerv(GL_VIEWPORT, previousViewport);
    glGetIntegerv(GL_DEPTH_FUNC, &previousDepthFunc);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &previousDepthMask);
    previousBlend = glIsEnabled(GL_BLEND);
    previousCull = glIsEnabled(GL_CULL_FACE);

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, resolution, resolution);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2.0f);
    glClear(GL_DEPTH_BUFFER_BIT);
    glUseProgram(m_ShadowProg);

    float lightVPF[16];
    MatToFloat(lightVP, lightVPF);
    glUniformMatrix4fv(m_shadowLightVP, 1, GL_FALSE, lightVPF);
    for (const auto& caster : casters) {
        if (!caster.mesh || caster.mesh->vertices.empty() ||
            caster.mesh->indices.empty()) {
            continue;
        }
        const auto& mesh = *caster.mesh;
        if (caster.indexCount != 0 &&
            (caster.indexStart >= mesh.indices.size() || caster.indexCount < 3)) {
            continue;
        }
        UploadMeshIfNeeded(mesh);
        const auto gpuIt = m_MeshCache.find(static_cast<const void*>(&mesh));
        if (gpuIt == m_MeshCache.end()) continue;
        float modelF[16];
        MatToFloat(caster.modelMatrix, modelF);
        glUniformMatrix4fv(m_shadowModel, 1, GL_FALSE, modelF);
        glBindVertexArray(gpuIt->second.vao);
        if (caster.indexCount == 0) {
            glDrawElements(GL_TRIANGLES, gpuIt->second.indexCount,
                           GL_UNSIGNED_INT, nullptr);
        } else {
            const size_t count = std::min(caster.indexCount,
                                          mesh.indices.size() - caster.indexStart);
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(count),
                           GL_UNSIGNED_INT,
                           reinterpret_cast<const void*>(
                               caster.indexStart * sizeof(std::uint32_t)));
        }
    }
    glBindVertexArray(0);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(0.0f, 0.0f);

    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousFramebuffer));
    glViewport(previousViewport[0], previousViewport[1],
               previousViewport[2], previousViewport[3]);
    glDepthFunc(static_cast<GLenum>(previousDepthFunc));
    glDepthMask(previousDepthMask);
    if (previousBlend == GL_TRUE) glEnable(GL_BLEND);
    if (previousCull == GL_TRUE) glEnable(GL_CULL_FACE);
}

void GPURenderer3D::DrawMeshInternal(const Geometry::Mesh3D& mesh,
                                      const Math::Matrix4x4& modelMatrix,
                                      const Camera3D& camera,
                                      const Material3D& material,
                                      size_t indexStart,
                                      size_t indexCount) {
    if (!m_MeshProg || mesh.vertices.empty() || mesh.indices.empty()) return;
    // Trecho fora do buffer (ou vazio) não desenha nada.
    if (indexCount != 0) {
        if (indexStart >= mesh.indices.size() || indexCount < 3) return;
        indexCount = std::min(indexCount, mesh.indices.size() - indexStart);
    }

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
    {
        const WaterVolume& volume = m_Volume;
        glUniform1i(m_uWater[0], volume.active && !m_ReflectionPass ? m_FxQuality : 0);
        if (volume.active) {
            glUniform1f(m_uWater[1], volume.caustics ? 1.0f : 0.0f);
            glUniform1f(m_uWater[2], volume.time);
            glUniform3fv(m_uWater[3], 1, volume.boxMin);
            glUniform3fv(m_uWater[4], 1, volume.boxMax);
            glUniform3fv(m_uWater[5], 1, volume.wave);
            glUniform3fv(m_uWater[6], 1, volume.deep);
            glUniform3fv(m_uWater[7], 1, volume.shallow);
        }
    }
    float lightVPF[16], spotLightVPF[16];
    MatToFloat(m_SunLightVP, lightVPF);
    MatToFloat(m_SpotLightVP, spotLightVPF);
    glUniformMatrix4fv(m_uLightVP, 1, GL_FALSE, lightVPF);
    glUniformMatrix4fv(m_uSpotLightVP, 1, GL_FALSE, spotLightVPF);
    // Reflexo e borrado pelas ondas: sem sombra/luz pontual nele.
    glUniform1i(m_uSunShadowEnabled, (!m_ReflectionPass && m_SunShadowReady) ? 1 : 0);
    glUniform1i(m_uSpotShadowEnabled, (!m_ReflectionPass && m_SpotShadowReady) ? 1 : 0);
    glUniform1f(m_uShadowStrength, m_ShadowStrength);
    glUniform1f(m_uShadowTexelWorld, m_ShadowTexelWorld);
    glUniform1i(m_uClipBelowPlane, m_ReflectionPass ? 1 : 0);
    glUniform1f(m_uClipPlaneY, m_ReflectionPlaneY);
    glUniform1i(m_uShadowedPointLightIndex, m_ShadowedPointLightIndex);
    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D, m_SunShadowReady ? m_SunShadowTexture : 0);
    glUniform1i(m_uShadowMap, 6);
    glActiveTexture(GL_TEXTURE7);
    glBindTexture(GL_TEXTURE_2D, m_SpotShadowReady ? m_SpotShadowTexture : 0);
    glUniform1i(m_uSpotShadowMap, 7);
    glActiveTexture(GL_TEXTURE0);

    glUniform4f(m_uAlbedo,    material.albedo.r, material.albedo.g,
                               material.albedo.b, material.albedo.a);
    glUniform1f(m_uMetallic,  material.metallic);
    glUniform1f(m_uRoughness, material.roughness);
    glUniform1f(m_uSpecular,  material.specular);
    glUniform1f(m_uEmissive,  material.emissive);
    glUniform2f(m_uUVTiling, material.uvTiling.x, material.uvTiling.y);
    glUniform2f(m_uUVOffset, material.uvOffset.x, material.uvOffset.y);

    const std::shared_ptr<Texture2D> materialMaps[] = {
        material.albedoMap, material.metallicMap, material.roughnessMap,
        material.normalMap, material.aoMap, material.emissiveMap
    };
    const GLint samplerLocations[] = {
        m_uAlbedoMap, m_uMetallicMap, m_uRoughnessMap,
        m_uNormalMap, m_uAOMap, m_uEmissiveMap
    };
    const GLint enabledLocations[] = {
        m_uHasAlbedoMap, m_uHasMetallicMap, m_uHasRoughnessMap,
        m_uHasNormalMap, m_uHasAOMap, m_uHasEmissiveMap
    };
    for (GLuint unit = 0; unit < std::size(materialMaps); ++unit) {
        const auto& texture = materialMaps[unit];
        const bool valid = texture && texture->IsValid();
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D,
                      valid ? UploadMaterialTexture(*texture) : 0);
        glUniform1i(samplerLocations[unit], static_cast<GLint>(unit));
        glUniform1i(enabledLocations[unit], valid ? 1 : 0);
    }
    glActiveTexture(GL_TEXTURE0);
    glUniform1f(m_uNormalScale, material.normalScale);
    glUniform1f(m_uAO, material.ao);

    glUniform3f(m_uLightDir,   m_LightDirection.x, m_LightDirection.y, m_LightDirection.z);
    glUniform3f(m_uLightColor, m_LightColor.r, m_LightColor.g, m_LightColor.b);
    // Luzes de ponto/cone (Light3D): cor já com intensidade.
    glUniform1i(m_uPointLightCount, m_ReflectionPass ? 0 : static_cast<GLint>(m_PointLights.size()));
    if (!m_ReflectionPass && !m_PointLights.empty()) {
        const GLsizei count = static_cast<GLsizei>(m_PointLights.size());
        float pos[8 * 3] = {};
        float col[8 * 3] = {};
        float range[8] = {};
        float dir[8 * 3] = {};
        float cosAngle[8] = {};
        for (GLsizei i = 0; i < count; ++i) {
            const auto& light = m_PointLights[static_cast<size_t>(i)];
            pos[i * 3 + 0] = light.position.x;
            pos[i * 3 + 1] = light.position.y;
            pos[i * 3 + 2] = light.position.z;
            col[i * 3 + 0] = light.color.x * light.intensity;
            col[i * 3 + 1] = light.color.y * light.intensity;
            col[i * 3 + 2] = light.color.z * light.intensity;
            range[i] = light.range;
            const float dirLen = light.direction.Length();
            const Math::Vector3 d = dirLen > 1e-6f ? light.direction * (1.0f / dirLen)
                                                   : Math::Vector3(0.0f, -1.0f, 0.0f);
            dir[i * 3 + 0] = d.x;
            dir[i * 3 + 1] = d.y;
            dir[i * 3 + 2] = d.z;
            cosAngle[i] = light.cosConeAngle;
        }
        glUniform3fv(m_uPointLightPos, count, pos);
        glUniform3fv(m_uPointLightColor, count, col);
        glUniform1fv(m_uPointLightRange, count, range);
        glUniform3fv(m_uPointLightDir, count, dir);
        glUniform1fv(m_uPointLightCosAngle, count, cosAngle);
    }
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

    glBindVertexArray(gpu.vao);
    if (indexCount == 0) {
        glDrawElements(GL_TRIANGLES, gpu.indexCount, GL_UNSIGNED_INT, nullptr);
    } else {
        // Desenha só o trecho pedido do buffer de índices.
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indexCount), GL_UNSIGNED_INT,
                       reinterpret_cast<const void*>(indexStart * sizeof(uint32_t)));
    }
    glBindVertexArray(0);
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
    const float range = std::min(50.0f, 30.0f + std::abs(camera.position.y) * 1.5f);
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

// ============================================================
//  Point lights (Light3D) + billboard (ícone da lâmpada)
// ============================================================

void GPURenderer3D::SetPointLights(const std::vector<PointLight3D>& lights) {
    m_PointLights.clear();
    for (const auto& light : lights) {
        if (static_cast<int>(m_PointLights.size()) >= kMaxPointLights) break;
        if (!std::isfinite(light.position.x) || !std::isfinite(light.position.y) ||
            !std::isfinite(light.position.z) || !std::isfinite(light.intensity) ||
            !std::isfinite(light.range)) {
            continue;
        }
        m_PointLights.push_back(light);
    }
}

void GPURenderer3D::EnsureBillboard() {
    if (m_BillboardReady) return;
    // Quad unitário no plano XY, centrado na origem. O v é invertido
    // porque o stb carrega a primeira linha da imagem no topo, e no
    // OpenGL a linha 0 da textura é a de baixo (v = 0).
    static const float kVerts[] = {
        // x, y, z, u, v
        -0.5f, -0.5f, 0.0f, 0.0f, 1.0f,
         0.5f, -0.5f, 0.0f, 1.0f, 1.0f,
         0.5f,  0.5f, 0.0f, 1.0f, 0.0f,
        -0.5f, -0.5f, 0.0f, 0.0f, 1.0f,
         0.5f,  0.5f, 0.0f, 1.0f, 0.0f,
        -0.5f,  0.5f, 0.0f, 0.0f, 0.0f,
    };
    glGenVertexArrays(1, &m_BillboardVAO);
    glGenBuffers(1, &m_BillboardVBO);
    glBindVertexArray(m_BillboardVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_BillboardVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kVerts), kVerts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float),
                          reinterpret_cast<void*>(3 * sizeof(float)));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    m_BillboardReady = true;
}

GLuint GPURenderer3D::UploadBillboardTexture(const Texture2D& texture) {
    const auto it = m_BillboardTextures.find(&texture);
    if (it != m_BillboardTextures.end()) return it->second;
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, texture.GetWidth(), texture.GetHeight(),
                 0, GL_RGBA, GL_UNSIGNED_BYTE, texture.GetData());
    SetLinearTextureParams(GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    m_BillboardTextures.emplace(&texture, tex);
    return tex;
}

GLuint GPURenderer3D::UploadMaterialTexture(const Texture2D& texture) {
    const auto it = m_MaterialTextures.find(&texture);
    if (it != m_MaterialTextures.end()) return it->second;
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, texture.GetWidth(), texture.GetHeight(),
                 0, GL_RGBA, GL_UNSIGNED_BYTE, texture.GetData());
    SetLinearTextureParams(GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D, 0);
    m_MaterialTextures.emplace(&texture, tex);
    return tex;
}

void GPURenderer3D::DrawBillboard(const Texture2D& texture,
                                  const Math::Vector3& center,
                                  float size,
                                  const Camera3D& camera,
                                  const Color& tint) {
    if (!m_BillboardProg || !texture.IsValid() || size <= 0.0f ||
        !std::isfinite(size) || !std::isfinite(center.x) ||
        !std::isfinite(center.y) || !std::isfinite(center.z)) {
        return;
    }
    const GLuint tex = UploadBillboardTexture(texture);
    if (!tex) return;
    EnsureBillboard();

    // Base da câmera: o quad olha para a câmera, com o "cima" do mundo.
    Math::Vector3 forward = camera.target - camera.position;
    if (forward.LengthSquared() < 1e-8f) forward = Math::Vector3(0.0f, 0.0f, -1.0f);
    forward = forward.Normalized();
    Math::Vector3 right = Math::Vector3::Cross(forward, camera.up);
    if (right.LengthSquared() < 1e-8f) right = Math::Vector3(1.0f, 0.0f, 0.0f);
    right = right.Normalized();
    const Math::Vector3 up = Math::Vector3::Cross(right, forward).Normalized();

    Math::Matrix4x4 model = Math::Matrix4x4::Identity();
    model(0, 0) = right.x * size; model(1, 0) = right.y * size; model(2, 0) = right.z * size;
    model(0, 1) = up.x * size;    model(1, 1) = up.y * size;    model(2, 1) = up.z * size;
    model(0, 2) = forward.x * size; model(1, 2) = forward.y * size; model(2, 2) = forward.z * size;
    model(0, 3) = center.x;      model(1, 3) = center.y;      model(2, 3) = center.z;
    const Math::Matrix4x4 mvp = camera.GetViewProjectionMatrix() * model;
    float mvpF[16];
    MatToFloat(mvp, mvpF);

    glUseProgram(m_BillboardProg);
    glUniformMatrix4fv(m_bMVP, 1, GL_FALSE, mvpF);
    glUniform4f(m_bTint, tint.r, tint.g, tint.b, tint.a);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1i(m_bTexture, 0);
    glDisable(GL_CULL_FACE); // visível dos dois lados (frente e verso)
    glBindVertexArray(m_BillboardVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

#endif

} // namespace Sharp::Renderer

