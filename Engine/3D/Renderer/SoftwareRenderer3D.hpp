#pragma once

#include "Engine/2D/Renderer/Framebuffer.hpp"
#include "Engine/2D/Renderer/Color.hpp"
#include "Engine/3D/Renderer/DepthBuffer.hpp"
#include "Engine/3D/Renderer/Material3D.hpp"
#include "Engine/3D/Renderer/ShadowCaster3D.hpp"
#include "Engine/3D/Renderer/ShadowOcclusion3D.hpp"
#include "Engine/3D/Renderer/PointLight3D.hpp"
#include "Engine/3D/Renderer/Sky.hpp"
#include "Engine/3D/Math/Vector3.hpp"
#include "Engine/3D/Math/Matrix4x4.hpp"
#include "Engine/3D/Math/Transform3D.hpp"
#include "Engine/3D/Camera/Camera3D.hpp"
#include "Engine/3D/Geometry/Mesh3D.hpp"
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace Sharp::Renderer {

enum class CullMode {
    None,
    Back,
    Front
};

class SoftwareRenderer3D {
public:
    SoftwareRenderer3D() = default;
    SoftwareRenderer3D(std::shared_ptr<Framebuffer> framebuffer, std::shared_ptr<DepthBuffer> depthBuffer);
    SoftwareRenderer3D(Framebuffer* framebuffer, DepthBuffer* depthBuffer);

    void SetFramebuffer(std::shared_ptr<Framebuffer> framebuffer) { m_Framebuffer = framebuffer; }
    void SetFramebuffer(Framebuffer* rawFramebuffer) { m_Framebuffer = std::shared_ptr<Framebuffer>(rawFramebuffer, [](Framebuffer*){}); }
    [[nodiscard]] std::shared_ptr<Framebuffer> GetFramebuffer() const noexcept { return m_Framebuffer; }

    void SetDepthBuffer(std::shared_ptr<DepthBuffer> depthBuffer) { m_DepthBuffer = depthBuffer; }
    void SetDepthBuffer(DepthBuffer* rawDepthBuffer) { m_DepthBuffer = std::shared_ptr<DepthBuffer>(rawDepthBuffer, [](DepthBuffer*){}); }
    [[nodiscard]] std::shared_ptr<DepthBuffer> GetDepthBuffer() const noexcept { return m_DepthBuffer; }

    void Clear(const Color& color = Color::Black, float depth = 1.0f);
    void ClearColor(const Color& color = Color::Black);
    void ClearDepth(float depth = 1.0f);

    void SetCullMode(CullMode mode) noexcept { m_CullMode = mode; }
    [[nodiscard]] CullMode GetCullMode() const noexcept { return m_CullMode; }

    void SetLightDirection(const Math::Vector3& dir) noexcept { m_LightDirection = dir.Normalized(); }
    [[nodiscard]] Math::Vector3 GetLightDirection() const noexcept { return m_LightDirection; }
    void SetLightColor(const Color& color) noexcept { m_LightColor = color; }
    void SetShadowStrength(float strength) noexcept {
        if (std::isfinite(strength)) m_ShadowStrength = std::clamp(strength, 0.0f, 2.0f);
    }
    [[nodiscard]] Color GetLightColor() const noexcept { return m_LightColor; }
    // Luzes de ponto/cone dos nodes Light3D (até kMaxPointLights;
    // as demais são ignoradas). Valem para os meshes desenhados
    // depois desta chamada, até a próxima.
    // Build world-space occluders once before drawing the scene.
    void RenderShadowMaps(const std::vector<ShadowCaster3D>& casters, const Camera3D& camera);

    void SetPointLights(const std::vector<PointLight3D>& lights);
    [[nodiscard]] const std::vector<PointLight3D>& GetPointLights() const noexcept { return m_PointLights; }

    // Desenha a textura (ex.: o SVG da lâmpada) como um quad 3D de
    // frente para a câmera, visível dos dois lados. O editor usa para
    // o ícone do Light3D no viewport. Sem textura válida, não desenha
    // nada.
    void DrawBillboard(const Texture2D& texture,
                       const Math::Vector3& center,
                       float size,
                       const Camera3D& camera,
                       const Color& tint = Color::White);

    void SetAmbientIntensity(float ambient) noexcept {
        if (std::isfinite(ambient)) m_AmbientIntensity = std::clamp(ambient, 0.0f, 1.0f);
    }
    [[nodiscard]] float GetAmbientIntensity() const noexcept { return m_AmbientIntensity; }
    void SetDiffuseStrength(float strength) noexcept {
        if (std::isfinite(strength)) m_DiffuseStrength = std::clamp(strength, 0.0f, 1.0f);
    }
    [[nodiscard]] float GetDiffuseStrength() const noexcept { return m_DiffuseStrength; }
    void SetSpecularStrength(float strength) noexcept {
        if (std::isfinite(strength)) m_SpecularStrength = std::clamp(strength, 0.0f, 1.0f);
    }
    [[nodiscard]] float GetSpecularStrength() const noexcept { return m_SpecularStrength; }
    void SetShininess(float shininess) noexcept {
        if (std::isfinite(shininess)) m_Shininess = std::clamp(shininess, 1.0f, 256.0f);
    }
    [[nodiscard]] float GetShininess() const noexcept { return m_Shininess; }

    // Fog (distance haze).  Disabled by default so existing callers are unaffected.
    void SetFog(const FogSettings& fog) noexcept { m_Fog = fog; }
    [[nodiscard]] const FogSettings& GetFog() const noexcept { return m_Fog; }
    void SetFogEnabled(bool enabled) noexcept { m_Fog.enabled = enabled; }
    void SetFogColor(const Color& color) noexcept { m_Fog.color = color; }
    void SetFogRange(float start, float end) noexcept {
        if (std::isfinite(start)) m_Fog.start = std::max(0.0f, start);
        if (std::isfinite(end)) m_Fog.end = std::max(m_Fog.start + 0.01f, end);
    }

    // Output transform.  Disabled by default; the editor enables ACES + sRGB.
    void SetToneMappingEnabled(bool enabled) noexcept { m_ToneMappingEnabled = enabled; }
    [[nodiscard]] bool IsToneMappingEnabled() const noexcept { return m_ToneMappingEnabled; }
    void SetExposure(float exposure) noexcept {
        if (std::isfinite(exposure)) m_Exposure = std::clamp(exposure, 0.01f, 16.0f);
    }
    [[nodiscard]] float GetExposure() const noexcept { return m_Exposure; }
    void SetGammaCorrectionEnabled(bool enabled) noexcept { m_GammaCorrectionEnabled = enabled; }
    [[nodiscard]] bool IsGammaCorrectionEnabled() const noexcept { return m_GammaCorrectionEnabled; }
    void SetGamma(float gamma) noexcept {
        if (std::isfinite(gamma)) m_Gamma = std::clamp(gamma, 1.0f, 3.0f);
    }
    [[nodiscard]] float GetGamma() const noexcept { return m_Gamma; }

    // Procedural atmospheric sky.  DrawSky fills the whole colour buffer and
    // leaves the depth buffer untouched, so call it before DrawMesh.
    void SetSky(const SkySettings& settings);
    void ClearSky() noexcept { m_SkyEnabled = false; m_SkyRenderer.Reset(); }
    [[nodiscard]] bool HasSky() const noexcept { return m_SkyEnabled; }
    [[nodiscard]] const SkySettings& GetSkySettings() const noexcept { return m_SkySettings; }
    void DrawSky(const Camera3D& camera);

    // Geometry
    void DrawMesh(const Geometry::Mesh3D& mesh, const Math::Matrix4x4& modelMatrix, const Camera3D& camera, const Color& tint = Color::White);
    void DrawMesh(const Geometry::Mesh3D& mesh, const Math::Transform3D& transform, const Camera3D& camera, const Color& tint = Color::White);
    void DrawMesh(const Geometry::Mesh3D& mesh, const Math::Matrix4x4& modelMatrix, const Camera3D& camera, const Material3D& material);
    void DrawMesh(const Geometry::Mesh3D& mesh, const Math::Transform3D& transform, const Camera3D& camera, const Material3D& material);
    // Desenha só um trecho do buffer de índices — uma parte do modelo
    // (Mesh3D::Part: indexStart/indexCount). O editor usa isso para
    // desenhar cada filho "Objeto 3D" com a sua parte do .obj.
    // Trecho inválido (fora do buffer) não desenha nada.
    void DrawMeshPart(const Geometry::Mesh3D& mesh, const Math::Matrix4x4& modelMatrix, const Camera3D& camera, const Material3D& material, size_t indexStart, size_t indexCount);
    void DrawWater(const Math::Vector3& position,
                   float width,
                   float length,
                   const Color& color,
                   float waveSpeed,
                   float waveHeight,
                   float time,
                   const Camera3D& camera);
    // Mesma agua, com as cores rasa/profunda separadas e os demais
    // parametros (igual ao GPURenderer3D): o corpo usa a cor profunda,
    // as cristas e a beira clareiam para a cor rasa e a espuma e branca
    // tingida com a cor rasa. A sobrecarga simples delega para esta,
    // com a profunda derivada da rasa (mesma regra do carregamento de
    // cenas antigas).
    void DrawWater(const Math::Vector3& position,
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
                   const Camera3D& camera);
    // Ondulações de impacto (mesma ideia do GPURenderer3D): até 8
    // impactos recentes, cada um com centro, força e instante de
    // nascimento (no mesmo relógio `time` do DrawWater). O anel
    // expande, vira espuma e some em ~4.5 s. Sem impactos, a água
    // é exatamente a de antes.
    void AddWaterRipple(const Math::Vector3& position, float strength, float time,
                        float radius = 0.4f, float amplitude = 0.0f) noexcept;
    void ClearWaterRipples() noexcept;
    [[nodiscard]] int GetWaterRippleCount(float time) const noexcept;
    // Impacto decomposto (mesmas formulas do shader da GPU):
    // RippleDisplacement levanta a superficie em metros no ponto
    // (frente em expansao + aneis + coroa central, com ruido angular);
    // RippleFoam e a espuma do impacto (0..~1), que se desfaz em
    // manchas em vez de sumir por fade uniforme. Sem impactos, ambos
    // sao 0 e a agua e exatamente a de antes.
    [[nodiscard]] float RippleDisplacement(float worldX, float worldZ, float time) const noexcept;
    [[nodiscard]] float RippleFoam(float worldX, float worldZ, float time) const noexcept;
    void DrawShadow(const Geometry::Mesh3D& mesh,
                    const Math::Matrix4x4& modelMatrix,
                    const Camera3D& camera,
                    float receiverHeight = 0.0f,
                    float opacity = 0.28f);
    void DrawGrid(const Camera3D& camera, float spacing = 1.0f, const Color& color = Color(1.0f, 1.0f, 1.0f, 0.25f));
    void DrawLine3D(const Math::Vector3& start, const Math::Vector3& end, const Camera3D& camera, const Color& color);

    void DrawTriangle(const Geometry::Vertex3D& v0,
                      const Geometry::Vertex3D& v1,
                      const Geometry::Vertex3D& v2,
                      const Math::Matrix4x4& modelMatrix,
                      const Camera3D& camera,
                      const Color& tint = Color::White);
    void DrawTriangle(const Geometry::Vertex3D& v0,
                      const Geometry::Vertex3D& v1,
                      const Geometry::Vertex3D& v2,
                      const Math::Matrix4x4& modelMatrix,
                      const Camera3D& camera,
                      const Material3D& material);

private:
    void DrawTriangleInternal(const Geometry::Vertex3D& v0,
                              const Geometry::Vertex3D& v1,
                              const Geometry::Vertex3D& v2,
                              const Math::Matrix4x4& modelMatrix,
                              const Math::Matrix4x4& modelViewProjection,
                              const Math::Matrix4x4& normalMatrix,
                              const Camera3D& camera,
                              const Material3D& material);

    std::shared_ptr<Framebuffer> m_Framebuffer;
    std::shared_ptr<DepthBuffer> m_DepthBuffer;

    CullMode m_CullMode = CullMode::Back;
    Math::Vector3 m_LightDirection{0.40824829f, -0.81649658f, 0.40824829f};
    Color m_LightColor{1.0f, 1.0f, 1.0f, 1.0f};
    std::vector<PointLight3D> m_PointLights;
    ShadowOcclusion3D m_ShadowOcclusion;
    float m_ShadowStrength = 1.0f;
    float m_AmbientIntensity = 0.2f;
    float m_DiffuseStrength = 0.8f;
    float m_SpecularStrength = 0.12f;
    float m_Shininess = 32.0f;

    FogSettings m_Fog;
    bool m_ToneMappingEnabled = false;
    float m_Exposure = 1.0f;
    bool m_GammaCorrectionEnabled = false;
    float m_Gamma = 2.2f;

    bool m_SkyEnabled = false;
    SkySettings m_SkySettings;
    SkyRenderer m_SkyRenderer;

    // ── Ondulações de impacto na água ─────────────────────────
    struct WaterRipple {
        Math::Vector3 position{0.0f, 0.0f, 0.0f};
        float strength = 0.0f;
        float birthTime = 0.0f;
        float radius = 0.4f;
        float amplitude = 0.0f;
    };
    WaterRipple m_WaterRipples[8];
};

} // namespace Sharp::Renderer

namespace Sharp {
    using Renderer::CullMode;
    using Renderer::SoftwareRenderer3D;
}