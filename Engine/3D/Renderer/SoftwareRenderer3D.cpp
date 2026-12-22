#include "Engine/3D/Renderer/SoftwareRenderer3D.hpp"

// Nota de atribuicao (agua): o modelo de sombreamento da agua
// (L = Fr * (Ls + La) + Ft * Lu, Fresnel completo, luz subaquatica com
// absorcao) foi adaptado de kentril0/WaterSurfaceRendering
// (https://github.com/kentril0/WaterSurfaceRendering, Copyright (c) 2022
// Martin Smutny, licenca MIT). O FFT em CPU (FFTW + AVX + OpenMP) e o
// Vulkan da referencia foram descartados: a Sharp Engine e OpenGL ES 3.0
// e Android primeiro, sem libs externas novas — as ondas continuam sendo
// Gerstner analitico multi-escala, e a espuma e propria da engine.
#include <cmath>
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <vector>

namespace Sharp::Renderer {

namespace {

Color LerpColor(const Color& a, const Color& b, float t) {
    return Color(a.r + (b.r - a.r) * t,
                 a.g + (b.g - a.g) * t,
                 a.b + (b.b - a.b) * t,
                 a.a + (b.a - a.a) * t);
}

Color ApplyOutputTransform(const Color& color,
                           bool toneMapping,
                           float exposure,
                           bool gammaCorrection,
                           float gamma) {
    Color result = color;
    if (toneMapping) {
        const auto aces = [](float value) {
            const float x = std::max(0.0f, value);
            return std::clamp((x * (2.51f * x + 0.03f)) /
                              (x * (2.43f * x + 0.59f) + 0.14f), 0.0f, 1.0f);
        };
        result = Color(aces(result.r * exposure),
                       aces(result.g * exposure),
                       aces(result.b * exposure),
                       std::clamp(result.a, 0.0f, 1.0f));
    }
    // O tonemap so comprime o HDR para 0..1 em espaco linear; ainda
    // precisa do gamma por cima para virar sRGB. Antes isso era um
    // "else if", entao com tone mapping E gamma ligados ao mesmo tempo
    // (o padrao do motor) a imagem saia sem nenhuma correção de gamma.
    if (gammaCorrection) {
        result.r = std::pow(std::max(0.0f, result.r), 1.0f / gamma);
        result.g = std::pow(std::max(0.0f, result.g), 1.0f / gamma);
        result.b = std::pow(std::max(0.0f, result.b), 1.0f / gamma);
    }
    return result;
}

bool IsFinite(const Math::Vector4& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) &&
           std::isfinite(value.z) && std::isfinite(value.w);
}

bool ClipLineToFrustum(Math::Vector4& start, Math::Vector4& end) {
    const auto planeDistance = [](const Math::Vector4& point, size_t plane) {
        switch (plane) {
            case 0: return point.w + point.x;
            case 1: return point.w - point.x;
            case 2: return point.w + point.y;
            case 3: return point.w - point.y;
            case 4: return point.w + point.z;
            default: return point.w - point.z;
        }
    };

    for (size_t plane = 0; plane < 6; ++plane) {
        const float startDistance = planeDistance(start, plane);
        const float endDistance = planeDistance(end, plane);
        if (startDistance < 0.0f && endDistance < 0.0f) {
            return false;
        }
        if (startDistance < 0.0f || endDistance < 0.0f) {
            const float t = startDistance / (startDistance - endDistance);
            const Math::Vector4 intersection = start + (end - start) * t;
            if (startDistance < 0.0f) {
                start = intersection;
            } else {
                end = intersection;
            }
        }
    }

    return start.w > 1e-6f && end.w > 1e-6f;
}

struct ClipVertex {
    Math::Vector4 clipPosition;
    Math::Vector3 worldPosition;
    Math::Vector3 worldNormal;
    Math::Vector2 uv;
    Color color;
};

constexpr size_t MaxClippedTriangleVertices = 9;

float ClipDistance(const Math::Vector4& position, size_t plane) {
    switch (plane) {
        case 0: return position.w + position.x;
        case 1: return position.w - position.x;
        case 2: return position.w + position.y;
        case 3: return position.w - position.y;
        case 4: return position.w + position.z;
        default: return position.w - position.z;
    }
}

ClipVertex Interpolate(const ClipVertex& a, const ClipVertex& b, float t) {
    return {
        a.clipPosition + (b.clipPosition - a.clipPosition) * t,
        a.worldPosition + (b.worldPosition - a.worldPosition) * t,
        a.worldNormal + (b.worldNormal - a.worldNormal) * t,
        a.uv + (b.uv - a.uv) * t,
        Color(
            a.color.r + (b.color.r - a.color.r) * t,
            a.color.g + (b.color.g - a.color.g) * t,
            a.color.b + (b.color.b - a.color.b) * t,
            a.color.a + (b.color.a - a.color.a) * t
        )
    };
}

size_t ClipTriangleToFrustum(const std::array<ClipVertex, 3>& triangle,
                             std::array<ClipVertex, MaxClippedTriangleVertices>& output) {
    std::array<ClipVertex, MaxClippedTriangleVertices> polygon;
    std::copy(triangle.begin(), triangle.end(), polygon.begin());
    size_t polygonSize = triangle.size();
    std::array<ClipVertex, MaxClippedTriangleVertices> clipped;

    for (size_t plane = 0; plane < 6 && polygonSize > 0; ++plane) {
        size_t clippedSize = 0;
        ClipVertex previous = polygon[polygonSize - 1];
        float previousDistance = ClipDistance(previous.clipPosition, plane);
        bool previousInside = previousDistance >= 0.0f;

        for (size_t i = 0; i < polygonSize; ++i) {
            const ClipVertex& current = polygon[i];
            const float currentDistance = ClipDistance(current.clipPosition, plane);
            const bool currentInside = currentDistance >= 0.0f;
            if (previousInside != currentInside) {
                const float denominator = previousDistance - currentDistance;
                if (std::abs(denominator) > 1e-8f) {
                    const float t = std::clamp(previousDistance / denominator, 0.0f, 1.0f);
                    clipped[clippedSize++] = Interpolate(previous, current, t);
                }
            }
            if (currentInside) {
                clipped[clippedSize++] = current;
            }
            previous = current;
            previousDistance = currentDistance;
            previousInside = currentInside;
        }
        polygon.swap(clipped);
        polygonSize = clippedSize;
    }

    std::copy_n(polygon.begin(), polygonSize, output.begin());
    return polygonSize;
}

} // namespace

SoftwareRenderer3D::SoftwareRenderer3D(std::shared_ptr<Framebuffer> framebuffer, std::shared_ptr<DepthBuffer> depthBuffer)
    : m_Framebuffer(std::move(framebuffer)), m_DepthBuffer(std::move(depthBuffer)) {
    if (m_LightDirection.LengthSquared() > 1e-6f) {
        m_LightDirection.Normalize();
    }
}

SoftwareRenderer3D::SoftwareRenderer3D(Framebuffer* framebuffer, DepthBuffer* depthBuffer)
    : m_Framebuffer(framebuffer, [](Framebuffer*){}), m_DepthBuffer(depthBuffer, [](DepthBuffer*){}) {
    if (m_LightDirection.LengthSquared() > 1e-6f) {
        m_LightDirection.Normalize();
    }
}

void SoftwareRenderer3D::Clear(const Color& color, float depth) {
    ClearColor(color);
    ClearDepth(depth);
}

void SoftwareRenderer3D::ClearColor(const Color& color) {
    if (m_Framebuffer && m_Framebuffer->IsValid()) {
        m_Framebuffer->Clear(color);
    }
}

void SoftwareRenderer3D::ClearDepth(float depth) {
    if (m_DepthBuffer && m_DepthBuffer->IsValid()) {
        m_DepthBuffer->Clear(depth);
    }
}

void SoftwareRenderer3D::SetSky(const SkySettings& settings) {
    m_SkySettings = settings;
    m_SkyEnabled = true;
}

void SoftwareRenderer3D::DrawSky(const Camera3D& camera) {
    if (!m_SkyEnabled || !m_Framebuffer || !m_Framebuffer->IsValid()) {
        return;
    }
    m_SkyRenderer.Render(camera, *m_Framebuffer, m_SkySettings);
}

void SoftwareRenderer3D::DrawMesh(const Geometry::Mesh3D& mesh, const Math::Transform3D& transform, const Camera3D& camera, const Color& tint) {
    DrawMesh(mesh, transform.GetWorldMatrix(), camera, tint);
}

void SoftwareRenderer3D::DrawMesh(const Geometry::Mesh3D& mesh, const Math::Transform3D& transform, const Camera3D& camera, const Material3D& material) {
    DrawMesh(mesh, transform.GetWorldMatrix(), camera, material);
}

void SoftwareRenderer3D::DrawMesh(const Geometry::Mesh3D& mesh, const Math::Matrix4x4& modelMatrix, const Camera3D& camera, const Color& tint) {
    Material3D material;
    material.albedo = tint;
    DrawMesh(mesh, modelMatrix, camera, material);
}

void SoftwareRenderer3D::DrawMesh(const Geometry::Mesh3D& mesh, const Math::Matrix4x4& modelMatrix, const Camera3D& camera, const Material3D& material) {
    DrawMeshPart(mesh, modelMatrix, camera, material, 0, mesh.indices.size());
}

void SoftwareRenderer3D::DrawMeshPart(const Geometry::Mesh3D& mesh, const Math::Matrix4x4& modelMatrix, const Camera3D& camera, const Material3D& material, size_t indexStart, size_t indexCount) {
    if (!m_Framebuffer || !m_DepthBuffer || !m_Framebuffer->IsValid() || !m_DepthBuffer->IsValid()) {
        return;
    }

    const auto& vertices = mesh.vertices;
    const auto& indices = mesh.indices;
    const Math::Matrix4x4 viewProjection = camera.GetViewProjectionMatrix();
    const Math::Matrix4x4 modelViewProjection = viewProjection * modelMatrix;
    const Math::Matrix4x4 normalMatrix = modelMatrix.Inversed().Transposed();
    // Trecho fora do buffer (ou vazio) não desenha nada.
    if (indexStart >= indices.size() || indexCount < 3) return;
    const size_t indexEnd = std::min(indexStart + indexCount, indices.size());

    for (size_t i = indexStart; i + 2 < indexEnd; i += 3) {
        const uint32_t i0 = indices[i];
        const uint32_t i1 = indices[i + 1];
        const uint32_t i2 = indices[i + 2];

        if (i0 < vertices.size() && i1 < vertices.size() && i2 < vertices.size()) {
            DrawTriangleInternal(vertices[i0], vertices[i1], vertices[i2], modelMatrix,
                                 modelViewProjection, normalMatrix, camera, material);
        }
    }
}

void SoftwareRenderer3D::AddWaterRipple(const Math::Vector3& position,
                                        float strength, float time,
                                        float radius, float amplitude) noexcept {
    if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
        !std::isfinite(position.z) || !std::isfinite(strength) ||
        !std::isfinite(time)) {
        return;
    }
    // Prefere slot livre/expirado; depois o ripple fraco mais
    // antigo (esteira), so entao o impacto forte mais antigo --
    // mesma regra do GPURenderer3D.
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
                            std::isfinite(amplitude) ? std::clamp(amplitude, 0.0f, 1.6f) : 0.0f};
}

void SoftwareRenderer3D::ClearWaterRipples() noexcept {
    for (auto& ripple : m_WaterRipples) ripple = {};
}

int SoftwareRenderer3D::GetWaterRippleCount(float time) const noexcept {
    if (!std::isfinite(time)) return 0;
    int count = 0;
    for (const auto& ripple : m_WaterRipples) {
        const float age = time - ripple.birthTime;
        if (ripple.strength > 0.001f && age >= 0.0f && age <= 3.2f) ++count;
    }
    return count;
}

// Ruido de valor deterministico (mesma ideia do vnoise do shader da
// GPU): quebra o circulo perfeito do impacto em manchas irregulares.
float SoftWaterHash(int x, int y) noexcept {
    uint32_t h = static_cast<uint32_t>(x * 374761393 + y * 668265263);
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}

float SoftWaterNoise(float x, float y) noexcept {
    const int ix = static_cast<int>(std::floor(x));
    const int iy = static_cast<int>(std::floor(y));
    const float fx = x - static_cast<float>(ix);
    const float fy = y - static_cast<float>(iy);
    const float ux = fx * fx * (3.0f - 2.0f * fx);
    const float uy = fy * fy * (3.0f - 2.0f * fy);
    const float a = SoftWaterHash(ix, iy);
    const float b = SoftWaterHash(ix + 1, iy);
    const float c = SoftWaterHash(ix, iy + 1);
    const float d = SoftWaterHash(ix + 1, iy + 1);
    return (a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy);
}

float SoftWaterSmoothstep(float e0, float e1, float x) noexcept {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Altura em metros que os impactos vivos levantam a agua num ponto:
// frente em expansao + aneis secundarios + coroa central no instante
// do impacto, tudo quebrado por ruido angular (nunca um circulo
// perfeito). Mesma formula do vertex shader da GPU.
float SoftwareRenderer3D::RippleDisplacement(float worldX, float worldZ,
                                             float time) const noexcept {
    float height = 0.0f;
    for (const auto& ripple : m_WaterRipples) {
        const float age = time - ripple.birthTime;
        if (ripple.strength <= 0.001f || age < 0.0f || age > 3.2f) continue;
        const float dx = worldX - ripple.position.x;
        const float dz = worldZ - ripple.position.z;
        const float radius = std::sqrt(dx * dx + dz * dz);
        const float ang = std::atan2(dz, dx);
        const float n = 0.55f + 0.9f * SoftWaterNoise(ang * 1.6f + ripple.position.x * 0.31f,
                                                      age * 0.9f);
        const float fade = SoftWaterSmoothstep(0.0f, 0.10f, age) *
                           (1.0f - SoftWaterSmoothstep(1.9f, 3.2f, age));
        const float r0 = age * 2.4f;
        const float wdt = 0.25f + age * 0.35f;
        const float front = std::exp(-std::pow((radius - r0) / wdt, 2.0f));
        const float trail = std::sin((radius - r0) * 9.0f) *
                            std::exp(-std::max(r0 - radius, 0.0f) * 0.9f) *
                            (radius <= r0 ? 1.0f : 0.0f);
        const float trail2 = std::sin((radius - r0 * 0.8f) * 16.0f) *
                             std::exp(-std::max(r0 * 0.8f - radius, 0.0f) * 1.4f) *
                             (radius <= r0 * 0.8f ? 1.0f : 0.0f);
        // Cavidade onde o corpo entrou + fervura (churn) dentro
        // dela, coerentes com o vertex shader da GPU. Raio/
        // amplitude do impacto mandam no tamanho quando informados.
        const float shapeR = std::clamp(ripple.radius, 0.08f, 3.0f);
        const float amp = ripple.amplitude > 0.001f
                              ? std::clamp(ripple.amplitude, 0.0f, 1.6f)
                              : ripple.strength * 0.35f;
        const float cavity = -amp * 0.45f *
            std::exp(-std::pow(radius / shapeR, 2.0f)) *
            std::exp(-age * 2.2f);
        // Coroa em anel ao redor do corpo, alta e continua (mesma
        // formula do vertex shader; antes era um calombo no centro
        // que nao lia como coroa).
        const float big = std::clamp(amp / 1.2f, 0.0f, 1.0f);
        const float rimR = shapeR * (0.92f + age * (0.50f + 0.25f * big));
        const float crown = amp * 1.08f *
            std::exp(-std::pow((radius - rimR) /
                               std::max(shapeR * (0.40f + age * 0.32f), 0.03f), 2.0f)) *
            std::exp(-age * (1.55f - 0.55f * big));
        const float churn = amp * 0.14f *
            std::sin(ang * 5.0f + age * 9.0f) *
            std::exp(-radius / (shapeR * 1.45f)) * std::exp(-age * 1.05f);
        height += ripple.strength *
                      (front * 1.1f + trail * 0.4f + trail2 * 0.18f) *
                      n * fade * 0.22f +
                  (cavity + crown + churn) * fade;
    }
    return height;
}

// Espuma do impacto (0..~1): faixa em volta da frente em expansao,
// com ruido angular e desfazimento em manchas — some se quebrando,
// nao por fade uniforme. Mesma formula do fragment shader da GPU.
float SoftwareRenderer3D::RippleFoam(float worldX, float worldZ,
                                     float time) const noexcept {
    float foam = 0.0f;
    for (const auto& ripple : m_WaterRipples) {
        const float age = time - ripple.birthTime;
        if (ripple.strength <= 0.001f || age < 0.0f || age > 3.2f) continue;
        const float dx = worldX - ripple.position.x;
        const float dz = worldZ - ripple.position.z;
        const float radius = std::sqrt(dx * dx + dz * dz);
        const float ang = std::atan2(dz, dx);
        const float n = SoftWaterNoise(ang * 1.6f + ripple.position.x * 0.31f,
                                       age * 0.9f);
        const float decay = SoftWaterSmoothstep(0.0f, 0.10f, age) *
                            (1.0f - SoftWaterSmoothstep(1.9f, 3.2f, age));
        const float r0 = age * 2.4f;
        const float wdt = 0.25f + age * 0.35f;
        const float front = std::exp(-std::pow((radius - r0) / wdt, 2.0f));
        const float trail = std::max(std::sin((radius - r0) * 9.0f), 0.0f) *
                            std::exp(-std::max(r0 - radius, 0.0f) * 0.9f) *
                            (radius <= r0 ? 1.0f : 0.0f);
        // Churn: espuma densa dentro da cavidade, persistindo e se
        // desfazendo em manchas por ~3 s (mesma ideia do fragment).
        const float shapeR = std::clamp(ripple.radius, 0.08f, 3.0f);
        const float churnNoise = SoftWaterNoise(
            worldX * 1.9f + age * 0.7f, worldZ * 1.9f - age * 0.5f);
        const float churn = std::exp(
            -std::pow(radius / (shapeR * (0.95f + age * 0.50f)), 2.0f)) *
            (std::exp(-age * 1.05f) - std::exp(-age * 3.6f)) * 1.85f *
            SoftWaterSmoothstep(0.28f, 0.72f,
                                churnNoise + 0.25f * (1.0f - age / 3.2f));
        const float rimR = shapeR * (0.92f + age * 1.1f);
        const float crown = std::exp(
            -std::pow((radius - rimR) / std::max(shapeR * 0.46f, 0.05f), 2.0f)) *
            std::exp(-age * 0.95f);
        const float breakup = SoftWaterSmoothstep(
            0.20f, 0.62f, n + (1.0f - age / 3.2f) * 0.75f);
        foam += (front * 0.9f + trail * 0.45f + crown * 1.6f + churn * 0.85f) *
                (0.45f + 0.75f * n) * breakup * decay * ripple.strength * 0.62f;
    }
    return foam;
}

void SoftwareRenderer3D::DrawWater(const Math::Vector3& position,
                                   float width,
                                   float length,
                                   const Color& color,
                                   float waveSpeed,
                                   float waveHeight,
                                   float time,
                                   const Camera3D& camera) {
    // Compatibilidade: cor profunda derivada da rasa, mesma regra do
    // carregamento de cenas antigas (vermelho some mais, azul menos).
    const Color deep(color.r * 0.18f, color.g * 0.36f, color.b * 0.72f, color.a);
    DrawWater(position, width, length, color, deep, waveSpeed, waveHeight,
              1.0f, 0.5f, 1.0f, Math::Vector3::Zero, 1.0f, time, camera);
}

void SoftwareRenderer3D::DrawWater(const Math::Vector3& position,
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
    if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
        !std::isfinite(position.z) || !std::isfinite(width) ||
        !std::isfinite(length) || !std::isfinite(waveSpeed) ||
        !std::isfinite(waveHeight) || !std::isfinite(waveScale) ||
        !std::isfinite(choppiness) || !std::isfinite(specularIntensity) ||
        !std::isfinite(flow.x) || !std::isfinite(flow.z) ||
        !std::isfinite(foamIntensity) || !std::isfinite(time) ||
        width <= 0.0f || length <= 0.0f) {
        return;
    }

    // Tres ondas direcionais (antes eram duas senoides) + 48x48
    // segmentos (antes 24x24): a superficie ganha cristas visiveis
    // em vez de parecer um plano liso. A cor por vertice vem das
    // cores do inspetor — o corpo e a cor profunda, as cristas e a
    // borda clareiam para a cor rasa — e o material fica bem mais
    // liso (roughness 0.08) para o brilho do sol aparecer. Antes o
    // tom por vertice era um azul fixo (0.30/0.45/0.55), entao a cor
    // escolhida no inspetor quase nao aparecia neste caminho.
    constexpr int segments = 48;
    Geometry::Mesh3D mesh;
    mesh.vertices.reserve((segments + 1) * (segments + 1));
    mesh.indices.reserve(segments * segments * 6);
    const float freqScale = std::clamp(waveScale, 0.05f, 8.0f);
    const float foamEnergy = std::clamp(waveHeight * 2.2f, 0.2f, 1.6f) *
                             (0.45f + 0.55f * std::clamp(choppiness, 0.0f, 1.0f));
    for (int z = 0; z <= segments; ++z) {
        const float v = static_cast<float>(z) / segments;
        const float localZ = (v - 0.5f) * length;
        for (int x = 0; x <= segments; ++x) {
            const float u = static_cast<float>(x) / segments;
            const float localX = (u - 0.5f) * width;
            // A correnteza desloca as ondas (como no vertex shader da
            // GPU); os impactos continuam em coordenadas de mundo.
            const float sampleX = localX - flow.x * time * 0.025f;
            const float sampleZ = localZ - flow.z * time * 0.025f;
            const float phaseA = (sampleX + sampleZ) * 0.45f * freqScale + time * waveSpeed;
            const float phaseB = (sampleX - sampleZ) * 0.31f * freqScale - time * waveSpeed * 0.72f;
            const float phaseC = (sampleX * 0.8f - sampleZ * 0.6f) * 0.63f * freqScale +
                                 time * waveSpeed * 1.35f;
            const float wave = std::sin(phaseA) + std::cos(phaseB) * 0.45f +
                               std::sin(phaseC) * 0.22f;
            // Impacto de verdade: o anel LEVANTA a superficie (altura
            // em metros, mesma formula do vertex shader da GPU) e vira
            // espuma com ruido — nao e so um clareamento circular.
            const float rippleDisp = RippleDisplacement(position.x + localX,
                                                        position.z + localZ, time);
            const float rippleFoam = RippleFoam(position.x + localX,
                                                position.z + localZ, time);
            const float y = position.y + wave * waveHeight + rippleDisp;
            const float slopeX = std::cos(phaseA) * waveHeight * 0.45f * freqScale -
                                 std::sin(phaseB) * waveHeight * 0.1395f * freqScale +
                                 std::cos(phaseC) * waveHeight * 0.1109f * freqScale;
            const float slopeZ = std::cos(phaseA) * waveHeight * 0.45f * freqScale +
                                 std::sin(phaseB) * waveHeight * 0.1395f * freqScale -
                                 std::cos(phaseC) * waveHeight * 0.0832f * freqScale;
            const Math::Vector3 normal = Math::Vector3(-slopeX, 1.0f, -slopeZ).Normalized();
            // Crista (0..1) clareia o vertice; a borda do plano vira
            // agua rasa, como na beira de um lago.
            const float crest = std::clamp(wave / 1.67f * 0.5f + 0.5f, 0.0f, 1.0f);
            // Espuma da crista: aparece mais cedo (a partir de 0.68,
            // antes era 0.80), em faixas alongadas (ruido esticado) e
            // cresce com a altura/choppiness das ondas — mar calmo
            // quase nao espuma, mar agitado espuma muito.
            const float foamT = std::clamp((crest - 0.68f) / 0.27f, 0.0f, 1.0f);
            const float foam = foamT * foamT * (3.0f - 2.0f * foamT);
            const float streak = SoftWaterNoise(sampleX * 0.35f + time * 0.05f,
                                                sampleZ * 1.4f - time * 0.10f);
            const float streakFactor = 0.4f + 0.6f * SoftWaterSmoothstep(0.35f, 0.70f, streak);
            const float edgeU = std::min(std::min(u, 1.0f - u), std::min(v, 1.0f - v));
            const float shore = 1.0f - std::clamp(edgeU / 0.06f, 0.0f, 1.0f);
            // Espuma (crista + impacto com ruido) clareia o vertice,
            // como antes — mas a espuma do impacto agora vem com
            // quebra de ruido, nao e um anel uniforme. O peso do
            // impacto e maior aqui que na GPU porque o efeito e por
            // vertice (48x48) e a interpolacao dilui a faixa fina.
            const float foamAmt = std::clamp(
                (foam * streakFactor + rippleFoam * 1.8f) * foamEnergy *
                    std::clamp(foamIntensity, 0.0f, 2.0f),
                0.0f, 1.0f);
            const float light = std::clamp(0.30f + 0.70f * crest + foamAmt * 0.45f +
                                           shore * 0.45f,
                                           0.0f, 1.0f);
            // A cor da agua e a escolhida no inspetor: o corpo e a cor
            // profunda, as cristas e a beira clareiam para a cor rasa,
            // e a espuma e branca tingida com a cor rasa — nunca branco
            // puro chapado nem azul fixo. O albedo fica branco para a
            // cor nao ser aplicada duas vezes (albedo x vertice).
            const float bodyMix = std::clamp(crest * 0.55f + shore * 0.6f, 0.0f, 1.0f);
            const float shade = 0.35f + 0.65f * light;
            const Color tint(
                std::clamp((deepColor.r + (shallowColor.r - deepColor.r) * bodyMix) * shade +
                               (shallowColor.r + (0.92f - shallowColor.r) * 0.35f) * foamAmt * 0.55f,
                           0.0f, 1.0f),
                std::clamp((deepColor.g + (shallowColor.g - deepColor.g) * bodyMix) * shade +
                               (shallowColor.g + (0.95f - shallowColor.g) * 0.35f) * foamAmt * 0.55f,
                           0.0f, 1.0f),
                std::clamp((deepColor.b + (shallowColor.b - deepColor.b) * bodyMix) * shade +
                               (shallowColor.b + (0.97f - shallowColor.b) * 0.35f) * foamAmt * 0.55f,
                           0.0f, 1.0f),
                1.0f);
            mesh.vertices.emplace_back(
                Math::Vector3(position.x + localX, y, position.z + localZ),
                normal, Math::Vector2(u, v), tint.ToRGBA8());
        }
    }
    for (int z = 0; z < segments; ++z) {
        for (int x = 0; x < segments; ++x) {
            const uint32_t topLeft = static_cast<uint32_t>(z * (segments + 1) + x);
            const uint32_t topRight = topLeft + 1;
            const uint32_t bottomLeft = topLeft + segments + 1;
            const uint32_t bottomRight = bottomLeft + 1;
            mesh.indices.insert(mesh.indices.end(), {
                topLeft, bottomRight, topRight,
                topLeft, bottomLeft, bottomRight
            });
        }
    }

    Material3D material;
    material.albedo = Color(1.0f, 1.0f, 1.0f, shallowColor.a);
    material.roughness = 0.08f;
    material.specular = std::clamp(specularIntensity, 0.0f, 8.0f);
    DrawMesh(mesh, Math::Matrix4x4::Identity(), camera, material);
}

void SoftwareRenderer3D::DrawShadow(const Geometry::Mesh3D& mesh,
                                    const Math::Matrix4x4& modelMatrix,
                                    const Camera3D& camera,
                                    float receiverHeight,
                                    float opacity) {
    if (!std::isfinite(receiverHeight) || !std::isfinite(opacity) ||
        m_LightDirection.y >= -1e-4f || mesh.vertices.empty() || mesh.indices.empty()) {
        return;
    }

    std::vector<Math::Vector3> projectedPositions;
    projectedPositions.reserve(mesh.vertices.size());
    std::vector<Math::Vector3> worldPositions;
    worldPositions.reserve(mesh.vertices.size());

    for (const Geometry::Vertex3D& vertex : mesh.vertices) {
        const Math::Vector3 worldPosition = modelMatrix.MultiplyPoint(vertex.position);
        worldPositions.push_back(worldPosition);
        Math::Vector3 projectedPosition = worldPosition;
        if (worldPosition.y > receiverHeight + 1e-3f) {
            const float distanceToPlane = (receiverHeight - worldPosition.y) / m_LightDirection.y;
            if (distanceToPlane > 0.0f) {
                projectedPosition += m_LightDirection * distanceToPlane;
            }
        }
        projectedPosition.y = receiverHeight + 0.003f;
        projectedPositions.push_back(projectedPosition);
    }

    if (projectedPositions.empty()) return;
    Math::Vector3 shadowCenter{0.0f, 0.0f, 0.0f};
    for (const auto& position : projectedPositions) {
        shadowCenter = shadowCenter + position;
    }
    shadowCenter = shadowCenter * (1.0f / static_cast<float>(projectedPositions.size()));

    Geometry::Mesh3D shadowMesh;
    shadowMesh.vertices.reserve(mesh.vertices.size());
    shadowMesh.indices.reserve(mesh.indices.size());
    for (size_t i = 0; i < projectedPositions.size(); ++i) {
        const auto& vertex = mesh.vertices[i];
        shadowMesh.vertices.emplace_back(projectedPositions[i], Math::Vector3::Up,
                                         vertex.uv, vertex.color);
    }
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const uint32_t i0 = mesh.indices[i];
        const uint32_t i1 = mesh.indices[i + 1];
        const uint32_t i2 = mesh.indices[i + 2];
        if (i0 >= worldPositions.size() || i1 >= worldPositions.size() ||
            i2 >= worldPositions.size()) {
            continue;
        }
        if (worldPositions[i0].y <= receiverHeight + 1e-3f ||
            worldPositions[i1].y <= receiverHeight + 1e-3f ||
            worldPositions[i2].y <= receiverHeight + 1e-3f) {
            continue;
        }
        shadowMesh.indices.insert(shadowMesh.indices.end(), {i0, i1, i2});
    }
    if (shadowMesh.indices.empty()) return;

    const CullMode originalCullMode = m_CullMode;
    m_CullMode = CullMode::None;
    constexpr float passScale[3] = {1.00f, 1.10f, 1.22f};
    constexpr float passWeight[3] = {0.58f, 0.28f, 0.14f};
    for (int pass = 0; pass < 3; ++pass) {
        Geometry::Mesh3D softMesh;
        softMesh.vertices.reserve(projectedPositions.size());
        softMesh.indices = shadowMesh.indices;
        for (size_t i = 0; i < projectedPositions.size(); ++i) {
            const Math::Vector3 scaled =
                shadowCenter + (projectedPositions[i] - shadowCenter) * passScale[pass];
            const auto& vertex = mesh.vertices[i];
            softMesh.vertices.emplace_back(scaled, Math::Vector3::Up,
                                           vertex.uv, vertex.color);
        }
        Material3D shadowMaterial;
        const float passOpacity =
            std::clamp(opacity, 0.0f, 1.0f) * passWeight[pass];
        shadowMaterial.albedo =
            Color(0.035f, 0.045f, 0.055f, passOpacity);
        DrawMesh(softMesh, Math::Matrix4x4::Identity(), camera, shadowMaterial);
    }
    m_CullMode = originalCullMode;
}

void SoftwareRenderer3D::DrawGrid(const Camera3D& camera, float spacing, const Color& color) {
    if (!m_Framebuffer || !m_DepthBuffer || !m_Framebuffer->IsValid() || !m_DepthBuffer->IsValid() ||
        !std::isfinite(spacing) || spacing <= 0.0f) {
        return;
    }

    const Math::Matrix4x4 viewProjection = camera.GetViewProjectionMatrix();
    const Math::Matrix4x4 inverseViewProjection = viewProjection.Inversed();
    std::array<Math::Vector3, 8> frustumCorners;
    for (size_t i = 0; i < frustumCorners.size(); ++i) {
        const float x = (i & 4u) ? 1.0f : -1.0f;
        const float y = (i & 2u) ? 1.0f : -1.0f;
        const float z = (i & 1u) ? 1.0f : -1.0f;
        const Math::Vector4 corner = inverseViewProjection * Math::Vector4(x, y, z, 1.0f);
        if (!IsFinite(corner) || std::abs(corner.w) <= 1e-6f) {
            return;
        }
        frustumCorners[i] = Math::Vector3(corner.x / corner.w, corner.y / corner.w, corner.z / corner.w);
        if (!std::isfinite(frustumCorners[i].x) || !std::isfinite(frustumCorners[i].y) ||
            !std::isfinite(frustumCorners[i].z)) {
            return;
        }
    }

    float minX = std::numeric_limits<float>::max();
    float maxX = std::numeric_limits<float>::lowest();
    float minZ = std::numeric_limits<float>::max();
    float maxZ = std::numeric_limits<float>::lowest();
    bool intersectsGround = false;
    const auto includeIntersection = [&](const Math::Vector3& point) {
        minX = std::min(minX, point.x);
        maxX = std::max(maxX, point.x);
        minZ = std::min(minZ, point.z);
        maxZ = std::max(maxZ, point.z);
        intersectsGround = true;
    };

    for (size_t i = 0; i < frustumCorners.size(); ++i) {
        for (size_t axis = 0; axis < 3; ++axis) {
            const size_t other = i ^ (1u << axis);
            if (other <= i) {
                continue;
            }

            const Math::Vector3& a = frustumCorners[i];
            const Math::Vector3& b = frustumCorners[other];
            if (std::abs(a.y) <= 1e-6f) {
                includeIntersection(a);
            }
            if (std::abs(b.y) <= 1e-6f) {
                includeIntersection(b);
            }
            if ((a.y < 0.0f && b.y > 0.0f) || (a.y > 0.0f && b.y < 0.0f)) {
                const float t = a.y / (a.y - b.y);
                includeIntersection(a + (b - a) * t);
            }
        }
    }
    if (!intersectsGround) {
        return;
    }

    std::vector<uint8_t> gridPixelDrawn(m_Framebuffer->GetPixelCount(), 0);
    const auto drawClippedLine = [&](const Math::Vector3& worldStart,
                                     const Math::Vector3& worldEnd,
                                     const Color& lineColor) {
        Math::Vector4 clipStart = viewProjection * Math::Vector4(worldStart, 1.0f);
        Math::Vector4 clipEnd = viewProjection * Math::Vector4(worldEnd, 1.0f);
        if (!IsFinite(clipStart) || !IsFinite(clipEnd) || !ClipLineToFrustum(clipStart, clipEnd)) {
            return;
        }

        const float invW0 = 1.0f / clipStart.w;
        const float invW1 = 1.0f / clipEnd.w;
        const float width = static_cast<float>(m_Framebuffer->GetWidth() - 1);
        const float height = static_cast<float>(m_Framebuffer->GetHeight() - 1);
        const float x0 = (clipStart.x * invW0 + 1.0f) * 0.5f * width;
        const float y0 = (1.0f - clipStart.y * invW0) * 0.5f * height;
        const float z0 = (clipStart.z * invW0 + 1.0f) * 0.5f;
        const float x1 = (clipEnd.x * invW1 + 1.0f) * 0.5f * width;
        const float y1 = (1.0f - clipEnd.y * invW1) * 0.5f * height;
        const float z1 = (clipEnd.z * invW1 + 1.0f) * 0.5f;
        const int32_t steps = static_cast<int32_t>(std::ceil(std::max(std::abs(x1 - x0), std::abs(y1 - y0))));
        const int32_t safeSteps = std::max(steps, 1);
        const uint32_t lineColorRGBA = lineColor.ToRGBA8();

        for (int32_t step = 0; step <= safeSteps; ++step) {
            const float t = static_cast<float>(step) / static_cast<float>(safeSteps);
            const int32_t x = static_cast<int32_t>(std::lround(x0 + (x1 - x0) * t));
            const int32_t y = static_cast<int32_t>(std::lround(y0 + (y1 - y0) * t));
            const float depth = z0 + (z1 - z0) * t;
            if (m_DepthBuffer->TestAndSet(x, y, depth)) {
                const size_t pixelIndex = static_cast<size_t>(y * m_Framebuffer->GetWidth() + x);
                if (!gridPixelDrawn[pixelIndex]) {
                    m_Framebuffer->SetPixelBlend(x, y, lineColorRGBA);
                    gridPixelDrawn[pixelIndex] = 1;
                }
            }
        }
    };

    const double firstGridX = std::ceil(static_cast<double>(minX) / spacing);
    const double lastGridX = std::floor(static_cast<double>(maxX) / spacing);
    const double firstGridZ = std::ceil(static_cast<double>(minZ) / spacing);
    const double lastGridZ = std::floor(static_cast<double>(maxZ) / spacing);
    const double maxIndex = static_cast<double>(std::numeric_limits<int64_t>::max());
    const double minIndex = static_cast<double>(std::numeric_limits<int64_t>::min());
    if (firstGridX < minIndex || firstGridX >= maxIndex || lastGridX < minIndex || lastGridX >= maxIndex ||
        firstGridZ < minIndex || firstGridZ >= maxIndex || lastGridZ < minIndex || lastGridZ >= maxIndex) {
        return;
    }

    const int64_t firstX = static_cast<int64_t>(firstGridX);
    const int64_t lastX = static_cast<int64_t>(lastGridX);
    const int64_t firstZ = static_cast<int64_t>(firstGridZ);
    const int64_t lastZ = static_cast<int64_t>(lastGridZ);
    const float xAxisFade = 1.0f / (1.0f + std::abs(camera.position.x) * 0.035f);
    const float zAxisFade = 1.0f / (1.0f + std::abs(camera.position.z) * 0.035f);
    if (firstX <= 0 && lastX >= 0) {
        drawClippedLine(Math::Vector3(0.0f, 0.0f, minZ), Math::Vector3(0.0f, 0.0f, maxZ),
                        Color(1.0f, 0.28f, 0.22f, std::clamp(color.a * 3.0f * xAxisFade, 0.0f, 0.9f)));
    }
    if (firstZ <= 0 && lastZ >= 0) {
        drawClippedLine(Math::Vector3(minX, 0.0f, 0.0f), Math::Vector3(maxX, 0.0f, 0.0f),
                        Color(0.20f, 0.68f, 1.0f, std::clamp(color.a * 3.0f * zAxisFade, 0.0f, 0.9f)));
    }

    for (int64_t index = firstX; index <= lastX; ++index) {
        if (index == 0) {
            if (index == lastX) break;
            continue;
        }
        const float x = static_cast<float>(static_cast<double>(index) * spacing);
        const float distanceFade = 1.0f / (1.0f + std::abs(x - camera.position.x) * 0.035f);
        const float lineStrength = index % 5 == 0 ? 1.6f : 0.65f;
        const float alpha = std::clamp(color.a * lineStrength * distanceFade, 0.0f, 0.75f);
        drawClippedLine(Math::Vector3(x, 0.0f, minZ), Math::Vector3(x, 0.0f, maxZ),
                        Color(color.r, color.g, color.b, alpha));
        if (index == lastX) break;
    }
    for (int64_t index = firstZ; index <= lastZ; ++index) {
        if (index == 0) {
            if (index == lastZ) break;
            continue;
        }
        const float z = static_cast<float>(static_cast<double>(index) * spacing);
        const float distanceFade = 1.0f / (1.0f + std::abs(z - camera.position.z) * 0.035f);
        const float lineStrength = index % 5 == 0 ? 1.6f : 0.65f;
        const float alpha = std::clamp(color.a * lineStrength * distanceFade, 0.0f, 0.75f);
        drawClippedLine(Math::Vector3(minX, 0.0f, z), Math::Vector3(maxX, 0.0f, z),
                        Color(color.r, color.g, color.b, alpha));
        if (index == lastZ) break;
    }
}

void SoftwareRenderer3D::DrawLine3D(const Math::Vector3& start,
                                    const Math::Vector3& end,
                                    const Camera3D& camera,
                                    const Color& color) {
    if (!m_Framebuffer || !m_DepthBuffer || !m_Framebuffer->IsValid() || !m_DepthBuffer->IsValid()) {
        return;
    }

    const Math::Matrix4x4 viewProjection = camera.GetViewProjectionMatrix();
    Math::Vector4 clipStart = viewProjection * Math::Vector4(start, 1.0f);
    Math::Vector4 clipEnd = viewProjection * Math::Vector4(end, 1.0f);
    if (!IsFinite(clipStart) || !IsFinite(clipEnd) || !ClipLineToFrustum(clipStart, clipEnd)) {
        return;
    }

    const float invW0 = 1.0f / clipStart.w;
    const float invW1 = 1.0f / clipEnd.w;
    const float width = static_cast<float>(m_Framebuffer->GetWidth() - 1);
    const float height = static_cast<float>(m_Framebuffer->GetHeight() - 1);
    const float x0 = (clipStart.x * invW0 + 1.0f) * 0.5f * width;
    const float y0 = (1.0f - clipStart.y * invW0) * 0.5f * height;
    const float z0 = (clipStart.z * invW0 + 1.0f) * 0.5f;
    const float x1 = (clipEnd.x * invW1 + 1.0f) * 0.5f * width;
    const float y1 = (1.0f - clipEnd.y * invW1) * 0.5f * height;
    const float z1 = (clipEnd.z * invW1 + 1.0f) * 0.5f;

    const int32_t steps = std::max(1, static_cast<int32_t>(std::ceil(
        std::max(std::abs(x1 - x0), std::abs(y1 - y0)))));
    const uint32_t pixel = color.ToRGBA8();
    for (int32_t step = 0; step <= steps; ++step) {
        const float t = static_cast<float>(step) / static_cast<float>(steps);
        const int32_t x = static_cast<int32_t>(std::lround(x0 + (x1 - x0) * t));
        const int32_t y = static_cast<int32_t>(std::lround(y0 + (y1 - y0) * t));
        const float depth = z0 + (z1 - z0) * t;
        if (m_DepthBuffer->TestAndSet(x, y, depth)) {
            m_Framebuffer->SetPixelBlend(x, y, pixel);
        }
    }
}

void SoftwareRenderer3D::DrawTriangle(const Geometry::Vertex3D& v0,
                                      const Geometry::Vertex3D& v1,
                                      const Geometry::Vertex3D& v2,
                                      const Math::Matrix4x4& modelMatrix,
                                      const Camera3D& camera,
                                      const Color& tint) {
    Material3D material;
    material.albedo = tint;
    DrawTriangle(v0, v1, v2, modelMatrix, camera, material);
}

void SoftwareRenderer3D::DrawTriangle(const Geometry::Vertex3D& v0,
                                      const Geometry::Vertex3D& v1,
                                      const Geometry::Vertex3D& v2,
                                      const Math::Matrix4x4& modelMatrix,
                                      const Camera3D& camera,
                                      const Material3D& material) {
    if (!m_Framebuffer || !m_DepthBuffer || !m_Framebuffer->IsValid() || !m_DepthBuffer->IsValid()) {
        return;
    }

    const Math::Matrix4x4 viewProjection = camera.GetViewProjectionMatrix();
    DrawTriangleInternal(v0, v1, v2, modelMatrix, viewProjection * modelMatrix,
                         modelMatrix.Inversed().Transposed(), camera, material);
}

void SoftwareRenderer3D::DrawTriangleInternal(const Geometry::Vertex3D& v0,
                                              const Geometry::Vertex3D& v1,
                                              const Geometry::Vertex3D& v2,
                                              const Math::Matrix4x4& modelMatrix,
                                              const Math::Matrix4x4& modelViewProjection,
                                              const Math::Matrix4x4& normalMatrix,
                                              const Camera3D& camera,
                                              const Material3D& material) {
    if (!m_Framebuffer || !m_DepthBuffer || !m_Framebuffer->IsValid() || !m_DepthBuffer->IsValid()) {
        return;
    }

    const int32_t width = m_Framebuffer->GetWidth();
    const int32_t height = m_Framebuffer->GetHeight();
    const Math::Vector3 geometricNormal =
        Math::Vector3::Cross(v1.position - v0.position, v2.position - v0.position).Normalized();

    const auto makeVertex = [&](const Geometry::Vertex3D& vertex) {
        const Math::Vector4 worldPosition = modelMatrix * Math::Vector4(vertex.position, 1.0f);
        const float inverseWorldW = std::abs(worldPosition.w) > 1e-6f ? 1.0f / worldPosition.w : 1.0f;
        Math::Vector3 normal = vertex.normal;
        if (normal.LengthSquared() <= 1e-8f) {
            normal = geometricNormal;
        }
        normal = normalMatrix.MultiplyDirection(normal).Normalized();
        const Color sourceColor = Color::FromRGBA8(vertex.color);
        return ClipVertex{
            modelViewProjection * Math::Vector4(vertex.position, 1.0f),
            Math::Vector3(worldPosition.x * inverseWorldW,
                          worldPosition.y * inverseWorldW,
                          worldPosition.z * inverseWorldW),
            normal,
            vertex.uv,
            Color(sourceColor.r * material.albedo.r, sourceColor.g * material.albedo.g,
                  sourceColor.b * material.albedo.b, sourceColor.a * material.albedo.a)
        };
    };

    const std::array<ClipVertex, 3> inputVertices{makeVertex(v0), makeVertex(v1), makeVertex(v2)};
    for (const ClipVertex& vertex : inputVertices) {
        if (!IsFinite(vertex.clipPosition) ||
            !std::isfinite(vertex.worldPosition.x) || !std::isfinite(vertex.worldPosition.y) ||
            !std::isfinite(vertex.worldPosition.z)) {
            return;
        }
    }

    std::array<ClipVertex, MaxClippedTriangleVertices> clippedPolygon;
    const size_t clippedVertexCount = ClipTriangleToFrustum(inputVertices, clippedPolygon);
    if (clippedVertexCount < 3) {
        return;
    }

    const Math::Vector3 lightDirection = (-m_LightDirection).Normalized();
    const auto rasterizeTriangle = [&](const ClipVertex& vertex0,
                                       const ClipVertex& vertex1,
                                       const ClipVertex& vertex2) {
        const Math::Vector4& clip0 = vertex0.clipPosition;
        const Math::Vector4& clip1 = vertex1.clipPosition;
        const Math::Vector4& clip2 = vertex2.clipPosition;
        if (!IsFinite(clip0) || !IsFinite(clip1) || !IsFinite(clip2) ||
            clip0.w <= 1e-6f || clip1.w <= 1e-6f || clip2.w <= 1e-6f) {
            return;
        }

        const float invW0 = 1.0f / clip0.w;
        const float invW1 = 1.0f / clip1.w;
        const float invW2 = 1.0f / clip2.w;
        const Math::Vector3 ndc0(clip0.x * invW0, clip0.y * invW0, clip0.z * invW0);
        const Math::Vector3 ndc1(clip1.x * invW1, clip1.y * invW1, clip1.z * invW1);
        const Math::Vector3 ndc2(clip2.x * invW2, clip2.y * invW2, clip2.z * invW2);

        const float ndcArea = (ndc1.x - ndc0.x) * (ndc2.y - ndc0.y) -
                              (ndc1.y - ndc0.y) * (ndc2.x - ndc0.x);
        if ((m_CullMode == CullMode::Back && ndcArea <= 0.0f) ||
            (m_CullMode == CullMode::Front && ndcArea >= 0.0f)) {
            return;
        }

        const float fW = static_cast<float>(width);
        const float fH = static_cast<float>(height);
        const float sx0 = (ndc0.x + 1.0f) * 0.5f * fW;
        const float sy0 = (1.0f - ndc0.y) * 0.5f * fH;
        const float sz0 = (ndc0.z + 1.0f) * 0.5f;
        const float sx1 = (ndc1.x + 1.0f) * 0.5f * fW;
        const float sy1 = (1.0f - ndc1.y) * 0.5f * fH;
        const float sz1 = (ndc1.z + 1.0f) * 0.5f;
        const float sx2 = (ndc2.x + 1.0f) * 0.5f * fW;
        const float sy2 = (1.0f - ndc2.y) * 0.5f * fH;
        const float sz2 = (ndc2.z + 1.0f) * 0.5f;

        const float screenArea = (sx1 - sx0) * (sy2 - sy0) - (sy1 - sy0) * (sx2 - sx0);
        if (std::abs(screenArea) < 1e-6f) {
            return;
        }
        const float invScreenArea = 1.0f / screenArea;

        const int minX = static_cast<int>(std::floor(std::clamp(std::min({sx0, sx1, sx2}), 0.0f, fW - 1.0f)));
        const int maxX = static_cast<int>(std::ceil(std::clamp(std::max({sx0, sx1, sx2}), 0.0f, fW - 1.0f)));
        const int minY = static_cast<int>(std::floor(std::clamp(std::min({sy0, sy1, sy2}), 0.0f, fH - 1.0f)));
        const int maxY = static_cast<int>(std::ceil(std::clamp(std::max({sy0, sy1, sy2}), 0.0f, fH - 1.0f)));

        for (int y = minY; y <= maxY; ++y) {
            const float py = static_cast<float>(y) + 0.5f;
            for (int x = minX; x <= maxX; ++x) {
                const float px = static_cast<float>(x) + 0.5f;
                const float e12 = (sx2 - sx1) * (py - sy1) - (sy2 - sy1) * (px - sx1);
                const float e20 = (sx0 - sx2) * (py - sy2) - (sy0 - sy2) * (px - sx2);
                const float e01 = (sx1 - sx0) * (py - sy0) - (sy1 - sy0) * (px - sx0);
                const float w0 = e12 * invScreenArea;
                const float w1 = e20 * invScreenArea;
                const float w2 = e01 * invScreenArea;

                if (w0 >= -1e-5f && w1 >= -1e-5f && w2 >= -1e-5f) {
                    const float depth = w0 * sz0 + w1 * sz1 + w2 * sz2;
                    const float perspectiveWeight = w0 * invW0 + w1 * invW1 + w2 * invW2;
                    if (perspectiveWeight <= 1e-8f || !std::isfinite(perspectiveWeight)) {
                        continue;
                    }

                    const float p0 = w0 * invW0 / perspectiveWeight;
                    const float p1 = w1 * invW1 / perspectiveWeight;
                    const float p2 = w2 * invW2 / perspectiveWeight;
                    if (!m_DepthBuffer->TestAndSet(x, y, depth)) {
                        continue;
                    }

                    const Math::Vector3 worldPosition =
                        vertex0.worldPosition * p0 + vertex1.worldPosition * p1 + vertex2.worldPosition * p2;
                    Math::Vector3 normal =
                        vertex0.worldNormal * p0 + vertex1.worldNormal * p1 + vertex2.worldNormal * p2;
                    normal = normal.Normalized();
                    if (normal.LengthSquared() <= 1e-8f) {
                        normal = normalMatrix.MultiplyDirection(geometricNormal).Normalized();
                    }

                    Color baseColor(
                        vertex0.color.r * p0 + vertex1.color.r * p1 + vertex2.color.r * p2,
                        vertex0.color.g * p0 + vertex1.color.g * p1 + vertex2.color.g * p2,
                        vertex0.color.b * p0 + vertex1.color.b * p1 + vertex2.color.b * p2,
                        vertex0.color.a * p0 + vertex1.color.a * p1 + vertex2.color.a * p2
                    );
                    const Math::Vector2 uv(
                        (vertex0.uv.x * p0 + vertex1.uv.x * p1 + vertex2.uv.x * p2) *
                            material.uvTiling.x + material.uvOffset.x,
                        (vertex0.uv.y * p0 + vertex1.uv.y * p1 + vertex2.uv.y * p2) *
                            material.uvTiling.y + material.uvOffset.y);
                    if (material.albedoMap && material.albedoMap->IsValid()) {
                        const Color texel = material.albedoMap->SampleBilinear(uv.x, uv.y);
                        baseColor = Color(baseColor.r * texel.r, baseColor.g * texel.g,
                                          baseColor.b * texel.b, baseColor.a * texel.a);
                    }
                    const float shadowStrength = std::clamp(m_ShadowStrength, 0.0f, 1.0f);
                    const float sunVisibility = 1.0f - shadowStrength * (1.0f -
                        m_ShadowOcclusion.Visibility(worldPosition, normal, lightDirection));
                    const float diffuse = std::max(0.0f, Math::Vector3::Dot(normal, lightDirection));
                    const Math::Vector3 viewDirection = (camera.position - worldPosition).Normalized();
                    const Math::Vector3 halfDirection = (lightDirection + viewDirection).Normalized();
                    const float nDotV = std::max(0.001f, Math::Vector3::Dot(normal, viewDirection));
                    const float nDotH = std::max(0.0f, Math::Vector3::Dot(normal, halfDirection));
                    const float vDotH = std::max(0.0f, Math::Vector3::Dot(viewDirection, halfDirection));
                    const float metallicSample = material.metallicMap &&
                        material.metallicMap->IsValid()
                        ? material.metallicMap->SampleBilinear(uv.x, uv.y).r : 1.0f;
                    const float roughnessSample = material.roughnessMap &&
                        material.roughnessMap->IsValid()
                        ? material.roughnessMap->SampleBilinear(uv.x, uv.y).r : 1.0f;
                    const float roughness = std::clamp(
                        material.roughness * roughnessSample, 0.04f, 1.0f);
                    const float metallic = std::clamp(
                        material.metallic * metallicSample, 0.0f, 1.0f);
                    const float alpha = roughness * roughness;
                    const float alphaSquared = alpha * alpha;
                    const float distributionDenominator =
                        nDotH * nDotH * (alphaSquared - 1.0f) + 1.0f;
                    const float distribution = alphaSquared / std::max(
                        3.14159265f * distributionDenominator * distributionDenominator, 0.001f);
                    const float geometryK = (roughness + 1.0f) * (roughness + 1.0f) * 0.125f;
                    const float geometryV = nDotV / (nDotV * (1.0f - geometryK) + geometryK);
                    const float geometryL = diffuse / (diffuse * (1.0f - geometryK) + geometryK);
                    const float specularScale = m_SpecularStrength * distribution *
                        geometryV * geometryL / std::max(4.0f * nDotV * diffuse, 0.001f);
                    const float specularLevel = std::clamp(material.specular, 0.0f, 1.0f);
                    const float f0 = specularLevel * 0.04f;
                    const float fresnel = specularLevel *
                        (f0 + (1.0f - f0) * std::pow(1.0f - vDotH, 5.0f));
                    const float specular = diffuse > 0.0f
                        ? specularScale * fresnel : 0.0f;
                    // Luzes de ponto/cone dos Light3D: difusa + brilho de
                    // Blinn, com atenuação por distância e cone suave no
                    // spot. Mesma matemática do GPURenderer3D.
                    Color pointLight(0.0f, 0.0f, 0.0f, 1.0f);
                    for (const auto& light : m_PointLights) {
                        const Math::Vector3 toLight = light.position - worldPosition;
                        const float distance = toLight.Length();
                        if (distance < 0.001f || distance >= light.range) continue;
                        const Math::Vector3 lightDirection = toLight / distance;
                        const float attenuation =
                            PointLightAttenuation(distance, light.range) *
                            PointLightConeFactor(lightDirection, light.direction,
                                               light.cosConeAngle);
                        if (attenuation <= 0.0f) continue;
                        const float nDotLight = std::max(
                            0.0f, Math::Vector3::Dot(normal, lightDirection));
                        const Math::Vector3 halfDirection =
                            (lightDirection + viewDirection).Normalized();
                        const float nDotHalf = std::max(
                            0.0f, Math::Vector3::Dot(normal, halfDirection));
                        const float diffusePoint = nDotLight *
                            (1.0f - fresnel) * (1.0f - metallic);
                        const float specularPoint = std::pow(nDotHalf, m_Shininess) *
                            m_SpecularStrength * nDotLight;
                        const float scale = attenuation * m_DiffuseStrength *
                            light.intensity * (1.0f - shadowStrength * (1.0f -
                                m_ShadowOcclusion.Visibility(worldPosition, normal, lightDirection, distance)));
                        pointLight.r += (baseColor.r * diffusePoint + specularPoint) *
                            scale * light.color.x;
                        pointLight.g += (baseColor.g * diffusePoint + specularPoint) *
                            scale * light.color.y;
                        pointLight.b += (baseColor.b * diffusePoint + specularPoint) *
                            scale * light.color.z;
                    }
                    const float diffuseLighting = std::clamp(
                        m_AmbientIntensity + sunVisibility * m_DiffuseStrength * diffuse *
                            (1.0f - fresnel) * (1.0f - metallic),
                        0.0f, 1.0f);
                    const float hemiWeight = std::clamp(normal.y * 0.5f + 0.5f, 0.0f, 1.0f);
                    const Color skyAmbient(0.72f, 0.82f, 1.0f, 1.0f);
                    const Color groundAmbient(0.10f, 0.09f, 0.07f, 1.0f);
                    const float hemiR = groundAmbient.r + (skyAmbient.r - groundAmbient.r) * hemiWeight;
                    const float hemiG = groundAmbient.g + (skyAmbient.g - groundAmbient.g) * hemiWeight;
                    const float hemiB = groundAmbient.b + (skyAmbient.b - groundAmbient.b) * hemiWeight;
                    const float rim = std::pow(1.0f - nDotV, 3.0f) *
                                      m_AmbientIntensity * 0.18f;
                    Color litColor(
                        baseColor.r * (diffuseLighting * m_LightColor.r +
                                       m_AmbientIntensity * hemiR * 0.22f + rim) +
                            sunVisibility * specular * m_LightColor.r +
                            baseColor.r * material.emissive + pointLight.r,
                        baseColor.g * (diffuseLighting * m_LightColor.g +
                                       m_AmbientIntensity * hemiG * 0.22f + rim) +
                            sunVisibility * specular * m_LightColor.g +
                            baseColor.g * material.emissive + pointLight.g,
                        baseColor.b * (diffuseLighting * m_LightColor.b +
                                       m_AmbientIntensity * hemiB * 0.22f + rim) +
                            sunVisibility * specular * m_LightColor.b +
                            baseColor.b * material.emissive + pointLight.b,
                        baseColor.a
                    );

                    if (m_Fog.enabled) {
                        const float distance = (camera.position - worldPosition).Length();
                        float fogFactor = 1.0f - std::exp(
                            -m_Fog.density * std::max(0.0f, distance - m_Fog.start));
                        fogFactor = std::clamp(fogFactor, 0.0f, 1.0f);
                        litColor = LerpColor(litColor, m_Fog.color, fogFactor);
                    }

                    const Color outputColor = ApplyOutputTransform(
                        litColor, m_ToneMappingEnabled, m_Exposure,
                        m_GammaCorrectionEnabled, m_Gamma);
                    const uint32_t pixel = outputColor.ToRGBA8();
                    if (baseColor.a < 0.999f) {
                        m_Framebuffer->SetPixelBlend(x, y, pixel);
                    } else {
                        m_Framebuffer->SetPixelUnchecked(x, y, pixel);
                    }
                }
            }
        }
    };

    for (size_t i = 1; i + 1 < clippedVertexCount; ++i) {
        rasterizeTriangle(clippedPolygon[0], clippedPolygon[i], clippedPolygon[i + 1]);
    }
}

void SoftwareRenderer3D::RenderShadowMaps(
    const std::vector<ShadowCaster3D>& casters, const Camera3D&) {
    m_ShadowOcclusion.Clear();
    for (const auto& caster : casters) {
        if (!caster.mesh) continue;
        const auto& mesh = *caster.mesh;
        const size_t start = caster.indexCount == 0 ? 0 : caster.indexStart;
        if (start >= mesh.indices.size()) continue;
        const size_t count = caster.indexCount == 0 ? mesh.indices.size()
            : std::min(caster.indexCount, mesh.indices.size() - start);
        for (size_t i = start; i + 2 < start + count; i += 3) {
            const auto a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
            if (a >= mesh.vertices.size() || b >= mesh.vertices.size() || c >= mesh.vertices.size()) continue;
            m_ShadowOcclusion.AddTriangle(
                caster.modelMatrix.MultiplyPoint(mesh.vertices[a].position),
                caster.modelMatrix.MultiplyPoint(mesh.vertices[b].position),
                caster.modelMatrix.MultiplyPoint(mesh.vertices[c].position));
        }
    }
    m_ShadowOcclusion.Build();
}

void SoftwareRenderer3D::SetPointLights(const std::vector<PointLight3D>& lights) {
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

void SoftwareRenderer3D::DrawBillboard(const Texture2D& texture,
                                       const Math::Vector3& center,
                                       float size,
                                       const Camera3D& camera,
                                       const Color& tint) {
    if (!m_Framebuffer || !m_DepthBuffer || !m_Framebuffer->IsValid() ||
        !m_DepthBuffer->IsValid()) {
        return;
    }
    if (!texture.IsValid() || size <= 0.0f || !std::isfinite(size) ||
        !std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z)) {
        return;
    }
    const int32_t width = m_Framebuffer->GetWidth();
    const int32_t height = m_Framebuffer->GetHeight();

    // Base da câmera: o quad olha para a câmera, com o "cima" do mundo.
    // Mesma matemática do GPURenderer3D::DrawBillboard.
    Math::Vector3 forward = camera.target - camera.position;
    if (forward.LengthSquared() < 1e-8f) forward = Math::Vector3(0.0f, 0.0f, -1.0f);
    forward = forward.Normalized();
    Math::Vector3 right = Math::Vector3::Cross(forward, camera.up);
    if (right.LengthSquared() < 1e-8f) right = Math::Vector3(1.0f, 0.0f, 0.0f);
    right = right.Normalized();
    const Math::Vector3 up = Math::Vector3::Cross(right, forward).Normalized();

    const float half = size * 0.5f;
    const Math::Matrix4x4 vp = camera.GetViewProjectionMatrix();
    struct ScreenVertex {
        float x, y, z, invW, u, v;
    };
    // Cantos do quad (v = 0 é o topo da imagem, como SampleNearest).
    const std::array<Math::Vector3, 4> worldCorners{
        center - right * half - up * half,
        center + right * half - up * half,
        center + right * half + up * half,
        center - right * half + up * half,
    };
    const std::array<std::array<float, 2>, 4> uvs{{
        {0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f},
    }};
    std::array<ScreenVertex, 4> screen{};
    for (size_t i = 0; i < 4; ++i) {
        const Math::Vector4 clip = vp * Math::Vector4(worldCorners[i], 1.0f);
        if (clip.w <= 1e-6f) return; // quad atrás da câmera: não desenha
        const float invW = 1.0f / clip.w;
        const float ndcX = clip.x * invW;
        const float ndcY = clip.y * invW;
        const float ndcZ = clip.z * invW;
        screen[i] = {
            (ndcX + 1.0f) * 0.5f * static_cast<float>(width),
            (1.0f - ndcY) * 0.5f * static_cast<float>(height),
            (ndcZ + 1.0f) * 0.5f,
            invW,
            uvs[i][0],
            uvs[i][1],
        };
    }

    const auto rasterizeTextured = [&](const ScreenVertex& a,
                                       const ScreenVertex& b,
                                       const ScreenVertex& c) {
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::abs(area) < 1e-6f) return;
        const float invArea = 1.0f / area;
        const float fW = static_cast<float>(width);
        const float fH = static_cast<float>(height);
        const int minX = static_cast<int>(std::floor(
            std::clamp(std::min({a.x, b.x, c.x}), 0.0f, fW - 1.0f)));
        const int maxX = static_cast<int>(std::ceil(
            std::clamp(std::max({a.x, b.x, c.x}), 0.0f, fW - 1.0f)));
        const int minY = static_cast<int>(std::floor(
            std::clamp(std::min({a.y, b.y, c.y}), 0.0f, fH - 1.0f)));
        const int maxY = static_cast<int>(std::ceil(
            std::clamp(std::max({a.y, b.y, c.y}), 0.0f, fH - 1.0f)));
        for (int y = minY; y <= maxY; ++y) {
            const float py = static_cast<float>(y) + 0.5f;
            for (int x = minX; x <= maxX; ++x) {
                const float px = static_cast<float>(x) + 0.5f;
                const float w0 = ((c.x - b.x) * (py - b.y) - (c.y - b.y) * (px - b.x)) * invArea;
                const float w1 = ((a.x - c.x) * (py - c.y) - (a.y - c.y) * (px - c.x)) * invArea;
                const float w2 = ((b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x)) * invArea;
                if (w0 < -1e-5f || w1 < -1e-5f || w2 < -1e-5f) continue;
                const float depth = w0 * a.z + w1 * b.z + w2 * c.z;
                const float perspectiveWeight = w0 * a.invW + w1 * b.invW + w2 * c.invW;
                if (perspectiveWeight <= 1e-8f || !std::isfinite(perspectiveWeight)) continue;
                if (!m_DepthBuffer->TestAndSet(x, y, depth)) continue;
                const float p0 = w0 * a.invW / perspectiveWeight;
                const float p1 = w1 * b.invW / perspectiveWeight;
                const float p2 = w2 * c.invW / perspectiveWeight;
                const float u = a.u * p0 + b.u * p1 + c.u * p2;
                const float v = a.v * p0 + b.v * p1 + c.v * p2;
                const Color texel = texture.SampleNearest(u, v);
                if (texel.a < 0.05f) continue; // transparente: não pinta
                const Color pixel(
                    std::clamp(texel.r * tint.r, 0.0f, 1.0f),
                    std::clamp(texel.g * tint.g, 0.0f, 1.0f),
                    std::clamp(texel.b * tint.b, 0.0f, 1.0f),
                    std::clamp(texel.a * tint.a, 0.0f, 1.0f));
                const uint32_t rgba = pixel.ToRGBA8();
                if (pixel.a < 0.999f) {
                    m_Framebuffer->SetPixelBlend(x, y, rgba);
                } else {
                    m_Framebuffer->SetPixelUnchecked(x, y, rgba);
                }
            }
        }
    };

    rasterizeTextured(screen[0], screen[1], screen[2]);
    rasterizeTextured(screen[0], screen[2], screen[3]);
}

} // namespace Sharp::Renderer
