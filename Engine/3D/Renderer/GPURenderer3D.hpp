#pragma once

// ============================================================
//  GPURenderer3D — OpenGL ES 3.0 renderer for Sharp Engine
//  Replaces SoftwareRenderer3D; same public API, all on GPU.
//  Uses an FBO so ImGui reads the result as a plain texture —
//  no CPU framebuffer, no glTexSubImage2D upload every frame.
// ============================================================

#include "Engine/3D/Renderer/Material3D.hpp"
#include "Engine/3D/Renderer/ShadowCaster3D.hpp"
#include "Engine/3D/Renderer/PointLight3D.hpp"
#include "Engine/3D/Renderer/Sky.hpp"
#include "Engine/3D/Math/Vector3.hpp"
#include "Engine/3D/Math/Matrix4x4.hpp"
#include "Engine/3D/Math/Transform3D.hpp"
#include "Engine/3D/Camera/Camera3D.hpp"
#include "Engine/3D/Geometry/Mesh3D.hpp"
#include "Engine/2D/Renderer/Color.hpp"

#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Sharp::Renderer {

using GLuint = std::uint32_t;
using GLint = std::int32_t;
using GLenum = std::uint32_t;
using GLsizei = std::int32_t;

// ── Fog (same struct as SoftwareRenderer3D) ──────────────────
// FogSettings is already declared in Sky.hpp; reuse it.

class GPURenderer3D {
public:
    GPURenderer3D();
    ~GPURenderer3D();

    // Non-copyable
    GPURenderer3D(const GPURenderer3D&) = delete;
    GPURenderer3D& operator=(const GPURenderer3D&) = delete;

    // ── Viewport / FBO ────────────────────────────────────────
    // Call once per frame before drawing anything.
    // Returns false if the FBO could not be (re)created.
    bool Begin(int width, int height);

    // Call after all drawing. Unbinds the FBO.
    void End();

    // The colour texture of the FBO — pass directly to ImGui::Image.
    // Valid only after a successful Begin()/End() pair.
    GLuint GetOutputTexture() const noexcept { return m_ColorTex; }

    // ── Clear ─────────────────────────────────────────────────
    void Clear(const Color& color = Color::Black);

    // ── Light ─────────────────────────────────────────────────
    void SetLightDirection(const Math::Vector3& dir) noexcept;
    void SetLightColor(const Color& color) noexcept { m_LightColor = color; }
    void SetShadowStrength(float strength) noexcept;
    // Luzes de ponto/cone dos nodes Light3D (até kMaxPointLights;
    // as demais são ignoradas). Valem para os meshes desenhados
    // depois desta chamada, até a próxima.
    void SetPointLights(const std::vector<PointLight3D>& lights);
    [[nodiscard]] const std::vector<PointLight3D>& GetPointLights() const noexcept { return m_PointLights; }

    // ── Billboard ─────────────────────────────────────────────
    // Desenha a textura (ex.: o SVG da lâmpada) como um quad 3D de
    // frente para a câmera, visível dos dois lados. O editor usa para
    // o ícone do Light3D no viewport. Sem textura válida, não desenha
    // nada. Só vale dentro de um Begin()/End().
    void DrawBillboard(const Texture2D& texture,
                       const Math::Vector3& center,
                       float size,
                       const Camera3D& camera,
                       const Color& tint = Color::White);
    void SetAmbientIntensity(float v) noexcept;
    void SetDiffuseStrength(float v) noexcept;
    void SetSpecularStrength(float v) noexcept;
    void SetShininess(float v) noexcept;

    // ── Fog ───────────────────────────────────────────────────
    void SetFog(const FogSettings& fog) noexcept { m_Fog = fog; }
    void SetFogEnabled(bool v) noexcept { m_Fog.enabled = v; }
    void SetFogColor(const Color& c) noexcept { m_Fog.color = c; }
    void SetFogRange(float start, float end) noexcept;

    // ── Tone-mapping / gamma ──────────────────────────────────
    void SetToneMappingEnabled(bool v) noexcept { m_ToneMappingEnabled = v; }
    void SetExposure(float v) noexcept;
    void SetGammaCorrectionEnabled(bool v) noexcept { m_GammaCorrectionEnabled = v; }
    void SetGamma(float v) noexcept;

    // ── Sky ───────────────────────────────────────────────────
    void SetSky(const SkySettings& settings);
    void ClearSky() noexcept { m_SkyEnabled = false; }
    bool HasSky() const noexcept { return m_SkyEnabled; }
    // Tempo da cena em segundos (anima a rotacao lenta dos raios
    // solares). Opcional: sem ele os raios ficam estaticos.
    void SetTime(float t) noexcept { m_Time = std::isfinite(t) ? t : 0.0f; }
    void DrawSky(const Camera3D& camera);

    // ── Geometry ──────────────────────────────────────────────
    void DrawMesh(const Geometry::Mesh3D& mesh,
                  const Math::Matrix4x4& modelMatrix,
                  const Camera3D& camera,
                  const Color& tint = Color::White);

    void DrawMesh(const Geometry::Mesh3D& mesh,
                  const Math::Transform3D& transform,
                  const Camera3D& camera,
                  const Color& tint = Color::White);

    void DrawMesh(const Geometry::Mesh3D& mesh,
                  const Math::Matrix4x4& modelMatrix,
                  const Camera3D& camera,
                  const Material3D& material);
    void QueueMeshRelease(const Geometry::Mesh3D& mesh);
    void QueueMaterialTextureRelease(const std::shared_ptr<Texture2D>& texture);
    [[nodiscard]] std::size_t GetMeshMemoryUsage(
        const Geometry::Mesh3D& mesh) const noexcept;

    // Desenha só um trecho do buffer de índices — uma parte do modelo
    // (Mesh3D::Part: indexStart/indexCount). O editor usa isso para
    // desenhar cada filho "Objeto 3D" com a sua parte do .obj.
    // Trecho inválido (fora do buffer) não desenha nada.
    void DrawMeshPart(const Geometry::Mesh3D& mesh,
                      const Math::Matrix4x4& modelMatrix,
                      const Camera3D& camera,
                      const Material3D& material,
                      size_t indexStart,
                      size_t indexCount);

    // Kept for API compatibility; dynamic shadows are generated by RenderShadowMaps.
    void DrawShadow(const Geometry::Mesh3D& mesh,
                    const Math::Matrix4x4& modelMatrix,
                    const Camera3D& camera,
                    float receiverHeight = 0.0f,
                    float opacity = 0.28f);
    // Rebuilds the sun map and, when available, the first spot-light map
    // from the visible scene geometry. Call once after setting lights.
    void RenderShadowMaps(const std::vector<ShadowCaster3D>& casters,
                          const Camera3D& camera);

    void DrawMesh(const Geometry::Mesh3D& mesh,
                  const Math::Transform3D& transform,
                  const Camera3D& camera,
                  const Material3D& material);

    void DrawWater(const Math::Vector3& position,
                   float width,
                   float length,
                   const Color& color,
                   float waveSpeed,
                   float waveHeight,
                   float time,
                   const Camera3D& camera);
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
                   float time,
                   const Camera3D& camera);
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
    // Impacto deforma a propria malha da agua (cavidade, coroa ao
    // redor do corpo, rebote, churn e ondas). radius/amplitude em
    // metros; velX/velZ = velocidade horizontal de entrada (m/s), que
    // alonga a cavidade e levanta mais a coroa na frente do corpo.
    void AddWaterRipple(const Math::Vector3& position, float strength, float time,
                        float radius = 0.4f, float amplitude = 0.0f,
                        float velX = 0.0f, float velZ = 0.0f) noexcept;
    void ClearWaterRipples() noexcept;
    // Ate 4 objetos (x, y, z, raio) para reflexo e espuma de contato.
    void SetWaterBodies(const float* xyzr, int count) noexcept;
    // Opcional: intensidade do anel de espuma por corpo (0..1), na mesma
    // ordem passada a SetWaterBodies. Sem chamar isso o anel fica sempre
    // no maximo, o que fazia a espuma parecer "grudada" em objetos parados.
    void SetWaterBodyFoam(const float* foam, int count) noexcept;
    // Movimento dos mesmos corpos de SetWaterBodies, 4 floats por
    // corpo: velocidade XZ (m/s), fracao submersa (0..1) e churn
    // (0..1, agitacao que persiste e decai apos impacto/movimento).
    // E o que gera bow wave na frente, esteira em V atras e espuma
    // de churn continua enquanto o corpo se move na superficie --
    // a propria superficie reage, sem nenhum objeto de splash.
    void SetWaterBodyMotion(const float* motion, int count) noexcept;
    // Profundidade do bloco de agua em metros (0 = padrao de 2 m).
    void SetWaterDepth(float depth) noexcept;
    // Efeitos subaquaticos: 0 desligado, 1 baixa, 2 media, 3 alta.
    void SetWaterEffects(int quality, bool rays, bool caustics) noexcept;
    // Reflexo planar dos objetos na agua: renderiza a cena com a
    // camera espelhada no plano Y=planeY para uma textura pequena
    // (max. 384 px no maior lado) que o shader da agua amostra com
    // distorcao das ondas. Retorna true quando o passe deve rodar
    // agora (desenhe os meshes com reflectionCamera e chame
    // EndPlanarReflection); false = reusa a textura anterior
    // (cadencia adaptativa quando o frame esta pesado) ou reflexo
    // indisponivel (camera abaixo do plano). So dentro de Begin/End.
    bool BeginPlanarReflection(float planeY, const Camera3D& camera,
                               Camera3D& reflectionCamera,
                               float frameDeltaTime);
    void EndPlanarReflection();
    // Quantos impactos ainda estão vivos (idade 0..4.5 s) no relógio `time`.
    [[nodiscard]] int GetWaterRippleCount(float time) const noexcept;
    // Gotas 3D do splash ainda no ar no relógio `time` (teto rígido
    // de 512; nascem na borda da coroa de um impacto forte).
    [[nodiscard]] int GetWaterDropCount(float time) const noexcept;

    void DrawGrid(const Camera3D& camera,
                  float spacing = 1.0f,
                  const Color& color = Color(1.0f, 1.0f, 1.0f, 0.25f));

    void DrawLine3D(const Math::Vector3& start,
                    const Math::Vector3& end,
                    const Camera3D& camera,
                    const Color& color);

private:
    // ── Internal helpers ──────────────────────────────────────
    bool EnsureFBO(int width, int height);
    void DestroyFBO();

    bool CompileShaders();
    void DestroyShaders();

    static GLuint CompileShader(GLenum type, const char* src);
    static GLuint LinkProgram(GLuint vert, GLuint frag);

    void UploadMeshIfNeeded(const Geometry::Mesh3D& mesh);
    void ReleaseQueuedMeshes();
    void BindMeshBuffers(const Geometry::Mesh3D& mesh);
    void UnbindMeshBuffers();
    void DrawMeshInternal(const Geometry::Mesh3D& mesh,
                          const Math::Matrix4x4& modelMatrix,
                          const Camera3D& camera,
                          const Material3D& material,
                          size_t indexStart = 0,
                          size_t indexCount = 0);  // 0 = buffer inteiro
    bool EnsureShadowMap(GLuint& framebuffer, GLuint& texture, int resolution);
    bool EnsureReflectionFBO(int width, int height);
    void DestroyReflectionFBO();
    void DestroyShadowMaps();
    void RenderShadowDepthPass(const std::vector<ShadowCaster3D>& casters,
                               const Math::Matrix4x4& lightVP,
                               GLuint framebuffer,
                               int resolution);

    // ── FBO ───────────────────────────────────────────────────
    GLuint m_FBO        = 0;
    GLuint m_ColorTex   = 0;
    GLuint m_DepthRBO   = 0;
    int    m_FBOWidth   = 0;
    int    m_FBOHeight  = 0;

    // ── Shader programs ───────────────────────────────────────
    GLuint m_MeshProg   = 0;   // Blinn-Phong mesh program
    GLuint m_ShadowProg = 0;  // Depth-only shadow caster program
    GLuint m_GridProg   = 0;   // Flat-colour line program
    GLuint m_SkyProg    = 0;   // Fullscreen sky gradient program
    GLuint m_WaterProg  = 0;   // Animated transparent water surface
    GLuint m_BillboardProg = 0; // Textured camera-facing quad (lamp icon)

    bool   m_ShadersReady = false;

    // ── Mesh uniform locations ────────────────────────────────
    GLint m_uMVP            = -1;
    GLint m_uVP             = -1;
    GLint m_uModel          = -1;
    GLint m_uNormalMat      = -1;
    GLint m_uAlbedo         = -1;
    GLint m_uMetallic       = -1;
    GLint m_uRoughness      = -1;
    GLint m_uAlbedoMap      = -1;
    GLint m_uMetallicMap    = -1;
    GLint m_uRoughnessMap   = -1;
    GLint m_uNormalMap      = -1;
    GLint m_uAOMap          = -1;
    GLint m_uEmissiveMap    = -1;
    GLint m_uNormalScale    = -1;
    GLint m_uAO             = -1;
    GLint m_uHasAlbedoMap   = -1;
    GLint m_uHasMetallicMap = -1;
    GLint m_uHasRoughnessMap = -1;
    GLint m_uHasNormalMap   = -1;
    GLint m_uHasAOMap       = -1;
    GLint m_uHasEmissiveMap = -1;
    GLint m_uUVTiling       = -1;
    GLint m_uUVOffset       = -1;
    GLint m_uSpecular       = -1;
    GLint m_uEmissive       = -1;
    GLint m_uLightDir       = -1;
    GLint m_uLightColor     = -1;
    GLint m_uCameraPos      = -1;
    GLint m_uAmbient        = -1;
    GLint m_uDiffuse        = -1;
    GLint m_uSpecStr        = -1;
    GLint m_uShininess      = -1;
    GLint m_uFogEnabled     = -1;
    GLint m_uFogColor       = -1;
    GLint m_uFogStart       = -1;
    GLint m_uFogEnd         = -1;
    GLint m_uFogDensity     = -1;
    GLint m_uToneMapping    = -1;
    GLint m_uExposure       = -1;
    GLint m_uGammaEnabled   = -1;
    GLint m_uGamma          = -1;
    GLint m_uLightVP        = -1;
    GLint m_uSpotLightVP    = -1;
    GLint m_uShadowMap      = -1;
    GLint m_uSpotShadowMap  = -1;
    GLint m_uSunShadowEnabled = -1;
    GLint m_uSpotShadowEnabled = -1;
    GLint m_uShadowStrength = -1;
    GLint m_uShadowTexelWorld = -1;
    GLint m_uShadowedPointLightIndex = -1;
    GLint m_uClipBelowPlane = -1;
    GLint m_uClipPlaneY     = -1;
    GLint m_shadowModel     = -1;
    GLint m_shadowLightVP   = -1;
    GLint m_uPointLightCount    = -1;
    GLint m_uPointLightPos      = -1;
    GLint m_uPointLightColor    = -1;
    GLint m_uPointLightRange    = -1;
    GLint m_uPointLightDir      = -1;
    GLint m_uPointLightCosAngle = -1;

    // ── Billboard uniform locations / geometry ────────────────
    GLint m_bMVP     = -1;
    GLint m_bTexture = -1;
    GLint m_bTint    = -1;
    GLuint m_BillboardVAO = 0;
    GLuint m_BillboardVBO = 0;
    bool   m_BillboardReady = false;
    void   EnsureBillboard();
    // Texturas do editor subidas para a GPU (chave: o Texture2D da CPU).
    std::unordered_map<const Texture2D*, GLuint> m_BillboardTextures;
    GLuint UploadBillboardTexture(const Texture2D& texture);
    std::unordered_map<const Texture2D*, GLuint> m_MaterialTextures;
    GLuint UploadMaterialTexture(const Texture2D& texture);

    // ── Grid/Line uniform locations ───────────────────────────
    GLint m_gVP             = -1;
    GLint m_gColor          = -1;
    GLint m_gCameraPos      = -1;
    GLint m_gFadeStart      = -1;
    GLint m_gFadeEnd        = -1;

    // ── Sky uniform locations ─────────────────────────────────
    GLint m_sInvVP          = -1;
    GLint m_sSkyTop         = -1;
    GLint m_sSkyHorizon     = -1;
    GLint m_sSunDir         = -1;
    GLint m_sSunColor       = -1;
    GLint m_sSunSize        = -1;
    GLint m_sSunEnabled     = -1;
    GLint m_sSunIntensity   = -1;
    GLint m_sSunDiscIntensity = -1;
    GLint m_sSunGlare        = -1;
    GLint m_sGodRaysEnabled  = -1;
    GLint m_sGodRaysIntensity = -1;
    GLint m_sRayleigh       = -1;
    GLint m_sExposure       = -1;
    GLint m_sStarsEnabled   = -1;
    GLint m_sStarIntensity  = -1;
    GLint m_sTime           = -1;
    // ── Water uniforms / geometry ────────────────────────────
    GLint m_wVP             = -1;
    GLint m_wPosition       = -1;
    GLint m_wSize           = -1;
    GLint m_wShallowColor   = -1;
    GLint m_wDeepColor      = -1;
    GLint m_wSkyHorizonColor = -1;
    GLint m_wSkyZenithColor = -1;
    GLint m_wWaveSpeed      = -1;
    GLint m_wWaveHeight     = -1;
    GLint m_wWaveScale      = -1;
    GLint m_wChoppiness     = -1;
    GLint m_wSpecular       = -1;
    GLint m_wTime           = -1;
    GLint m_wCameraPos      = -1;
    GLint m_wLightDir       = -1;
    GLint m_wLightColor     = -1;
    GLint m_wFlow           = -1;
    GLint m_wFoam           = -1;
    GLint m_wRipples[8]     = {-1, -1, -1, -1, -1, -1, -1, -1};
    GLint m_wRippleShapes[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
    GLint m_wRippleCount    = -1;
    // Patch denso local: a grade principal tem 96 segmentos sobre a
    // agua inteira (celula de 6,25 m numa agua de 600 m) e uma coroa
    // de corpo de ~2 m some entre os vertices. Quando ha impacto/
    // churn e a celula principal e grande, um segundo desenho da
    // MESMA superficie cobre so a area do impacto com grade fina
    // (uPatch: xz=centro no mundo, z=span, w=+1 patch / -1 principal
    // com furo circular / 0 sem patch). uGridCell mantem o LOD das
    // ondas igual nos dois desenhos p/ a altura casar na borda.
    GLint m_wPatch          = -1;
    GLint m_wGridCell       = -1;
    GLuint m_WaterPatchVAO  = 0;
    GLuint m_WaterPatchVBO  = 0;
    GLuint m_WaterPatchEBO  = 0;
    GLsizei m_WaterPatchIndexCount = 0;
    // Gotas do splash: octaedros alongados instanciados (3D de
    // verdade, nada de sprite/billboard), simulacao balistica no
    // vertex shader a partir de posicao/velocidade/nascimento.
    GLuint m_DropProg       = 0;
    GLint m_dVP = -1, m_dTime = -1, m_dCameraPos = -1;
    GLint m_dLightDir = -1, m_dLightColor = -1;
    GLint m_dShallowColor = -1, m_dDeepColor = -1, m_dSkyHorizonColor = -1;
    GLuint m_DropVAO = 0, m_DropVBO = 0, m_DropInstVBO = 0;
    struct WaterDrop {
        float pos[3] = {};   // nascimento (borda da coroa)
        float size = 0.0f;   // raio (m)
        float vel[3] = {};   // velocidade inicial (m/s)
        float birth = -1e9f;
    };
    static constexpr int kMaxWaterDrops = 512;
    WaterDrop m_WaterDrops[kMaxWaterDrops];
    int m_WaterDropCursor = 0;
    std::uint32_t m_DropSeed = 22222u;
    float m_LastChurnDropTime = -1e9f;
    std::uint64_t m_DropsDrawnFrame = ~std::uint64_t{0};
    void SpawnWaterDrops(float cx, float cy, float cz, float radius,
                         float strength, float amplitude,
                         float velX, float velZ, float time,
                         int count, float speedScale) noexcept;
    GLuint m_WaterVAO       = 0;
    GLuint m_WaterVBO       = 0;
    GLuint m_WaterEBO       = 0;
    GLsizei m_WaterIndexCount = 0;
    GLsizei m_WaterSideIndexCount = 0; // piso(6)+laterais, antes da superficie
    struct WaterRipple {
        Math::Vector3 position{0.0f, 0.0f, 0.0f};
        float strength = 0.0f;
        float birthTime = 0.0f;
        float radius = 0.4f;
        float amplitude = 0.0f;
        float velX = 0.0f;
        float velZ = 0.0f;
    };
    WaterRipple m_WaterRipples[8];
    float m_WaterBodies[16] = {};
    int m_WaterBodyCount = 0;
    // Intensidade do anel de espuma de contato por corpo (0 = parado,
    // 1 = em movimento rapido). Sem isso o anel ficava fixo/permanente
    // ao redor de objetos boiando parados.
    float m_WaterBodyFoam[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    // Por corpo: velX, velZ, fracao submersa, churn (ver
    // SetWaterBodyMotion). Zerado = corpo sem reacao continua.
    float m_WaterBodyMotion[16] = {};
    float m_WaterDepth = 0.0f;
    GLint m_wDepth = -1;
    struct WaterVolume {
        bool active = false;
        float boxMin[3] = {};
        float boxMax[3] = {};
        float wave[3] = {};
        float deep[3] = {};
        float shallow[3] = {};
        float time = 0.0f;
        bool caustics = true;
    };
    WaterVolume m_Volume;
    WaterVolume m_PendingVolume;
    int m_FxQuality = 2;
    bool m_FxRays = true;
    bool m_FxCaustics = true;
    GLint m_wFx = -1;
    GLint m_wRays = -1;
    GLint m_wCaustics = -1;
    GLint m_uWater[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
    GLint m_wBodies = -1;
    GLint m_wBodyCount = -1;
    GLint m_wBodyFoam = -1;
    GLint m_wBodyMotion = -1;
    GLint m_wReflectionTex     = -1;
    GLint m_wReflectionVP      = -1;
    GLint m_wReflectionEnabled = -1;
    // Textura do reflexo planar (alfa = cobertura de objeto; o ceu
    // continua vindo do modelo analitico do shader da agua).
    GLuint m_ReflectionFBO   = 0;
    GLuint m_ReflectionTex   = 0;
    GLuint m_ReflectionDepth = 0;
    int    m_ReflectionWidth  = 0;
    int    m_ReflectionHeight = 0;
    Math::Matrix4x4 m_ReflectionVP;
    float  m_ReflectionPlaneY = 0.0f;
    bool   m_ReflectionReady  = false;
    bool   m_ReflectionPass   = false;
    std::uint64_t m_FrameCounter = 0;
    std::uint64_t m_ReflectionFrame = 0;
    Math::Vector3 m_ReflectionCameraPos{0.0f, 0.0f, 0.0f};
    bool   m_SavedToneMapping = false;
    bool   m_SavedGammaCorrection = false;

    // ── GPU mesh cache ────────────────────────────────────────
    struct MeshGPU {
        GLuint vbo = 0;
        GLuint ebo = 0;
        GLuint vao = 0;   // VAO (ES 3.0 supports them)
        GLsizei indexCount = 0;
    };
    // keyed by address of Mesh3D (simple cache; invalidated on resize)
    std::unordered_map<const void*, MeshGPU> m_MeshCache;
    std::unordered_set<const void*> m_PendingMeshReleases;
    std::unordered_set<const Texture2D*> m_PendingMaterialTextureReleases;

    // ── Fullscreen quad (for sky) ─────────────────────────────
    GLuint m_QuadVBO = 0;
    GLuint m_QuadVAO = 0;
    bool   m_QuadReady = false;
    void   EnsureQuad();

    // ── Lighting state ────────────────────────────────────────
    Math::Vector3 m_LightDirection{0.40824829f, -0.81649658f, 0.40824829f};
    Color         m_LightColor{1.0f, 1.0f, 1.0f, 1.0f};
    std::vector<PointLight3D> m_PointLights;
    float         m_AmbientIntensity = 0.2f;
    float         m_DiffuseStrength  = 0.8f;
    float         m_SpecularStrength = 0.12f;
    float         m_Shininess        = 32.0f;
    float         m_ShadowStrength   = 1.0f;
    static constexpr int kSunShadowResolution = 1024;
    static constexpr int kSpotShadowResolution = 512;
    GLuint m_SunShadowFBO = 0;
    GLuint m_SunShadowTexture = 0;
    GLuint m_SpotShadowFBO = 0;
    GLuint m_SpotShadowTexture = 0;
    Math::Matrix4x4 m_SunLightVP;
    Math::Matrix4x4 m_SpotLightVP;
    Math::Matrix4x4 m_LastSunLightVP;
    Math::Matrix4x4 m_LastSpotLightVP;
    std::vector<ShadowCaster3D> m_LastShadowCasters;
    int m_ShadowedPointLightIndex = -1;
    float m_ShadowTexelWorld = 0.12f; // metros por texel do mapa do sol
    bool m_SunShadowReady = false;
    bool m_SpotShadowReady = false;

    // ── Fog state ─────────────────────────────────────────────
    FogSettings m_Fog;

    // ── Tone-mapping / gamma state ────────────────────────────
    bool  m_ToneMappingEnabled    = false;
    float m_Exposure              = 1.0f;
    bool  m_GammaCorrectionEnabled = false;
    float m_Gamma                 = 2.2f;

    // ── Sky state ─────────────────────────────────────────────
    bool        m_SkyEnabled  = false;
    SkySettings m_SkySettings;
    float       m_Time        = 0.0f;

    // ── Current frame size ────────────────────────────────────
    int m_Width  = 0;
    int m_Height = 0;
};

} // namespace Sharp::Renderer

namespace Sharp {
    using Renderer::GPURenderer3D;
}
