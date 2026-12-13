#pragma once

#include "Functions/Editor/Tools/3D/CloudVolume3D.hpp"
#include "Functions/Editor/EditorProject.hpp"
#include "Engine/3D/Renderer/Sky.hpp"
#include <memory>
#include <string>
#include <vector>

namespace Sharp::Functions::EditorTools {

inline constexpr const char* kCena3DType = "Cena3D";
inline constexpr const char* kSky3DName = "sky3D";
inline constexpr const char* kSky3DType = "Sky3D";
inline constexpr const char* kWater3DName = "water3D";
inline constexpr const char* kWater3DType = "Water3D";
inline constexpr const char* kSun3DName = "sun3D";
inline constexpr const char* kSun3DType = "Sun3D";

struct EditorNodeTemplate3D {
    const char* name;
    const char* type;
    const char* description = "";
};

std::vector<EditorNodeTemplate3D> GetEditorNodeTemplates3D();
std::vector<EditorNodeTemplate3D> GetCompatibleEditorNodeTemplates3D(
    const std::shared_ptr<SceneNode>& parent
);
bool CanAddEditorNode3D(
    const std::shared_ptr<SceneNode>& parent,
    const std::string& type
);
std::shared_ptr<SceneNode> CreateEditorNode3D(
    uint32_t& nextNodeId,
    const std::string& name,
    const std::string& type
);
Renderer::SkySettings DefaultSkySettings();
void ApplySkySettingsToNode(SceneNode& node, const Renderer::SkySettings& settings);
Renderer::SkySettings SkySettingsFromNode(const SceneNode& node);

// Posição do sol em elevação (0..90°, acima do horizonte) e azimute
// (0..360°) <-> direção do sol (vetor que aponta do observador para o
// sol). Azimute 0 = +X, crescendo em direção a +Z.
Math::Vector3 SunDirectionFromElevationAzimuth(float elevationDeg, float azimuthDeg);
void ElevationAzimuthFromDirection(const Math::Vector3& direction,
                                   float& elevationDeg, float& azimuthDeg);

// ── Sol (Sun3D) <-> direção do céu ────────────────────────────
// O node do sol e os controles de elevação/azimute do PR #51
// descrevem a mesma direção de dois jeitos. Para não brigarem:
//   * posição do node = direção do céu * kSunNodeDistance (10 m);
//   * rotação do node (Euler ZYX, graus) aponta o eixo +Z do node
//     para o sol: pitch = -elevação, yaw = 90° - azimute, roll = 0;
//   * escala.x do node = tamanho do disco / kSunDiscBaseSize.
// ApplySunNode*ToSky levam o que o usuário mexeu no node (gizmo ou
// campos) para o céu; ApplySkyToSunNode faz o caminho inverso
// (controles de elevação/azimute, ou depois de um drag, para deixar
// os dois lados concordando). A direção é sempre
// (posição do sol − posição do céu) normalizada.
inline constexpr float kSunNodeDistance = 10.0f;
inline constexpr float kSunDiscBaseSize = 0.045f;

// Tamanho efetivo da água desenhada: largura/comprimento do inspetor
// vezes a escala do node no mundo (X = largura, Z = comprimento).
// A escala é travada em no mínimo 0.01 para a água nunca sumir.
void WaterEffectiveSize(float waterWidth, float waterLength,
                        float worldScaleX, float worldScaleZ,
                        float& effectiveWidth, float& effectiveLength);

Math::Vector3 SunNodeRotationFromDirection(const Math::Vector3& direction);
Math::Vector3 SunDirectionFromNodeRotation(const float rotationDeg[3]);
void ApplySunNodePositionToSky(SceneNode& sunNode, SceneNode& skyNode);
void ApplySunNodeRotationToSky(SceneNode& sunNode, SceneNode& skyNode);
void ApplySunNodeScaleToSky(SceneNode& sunNode, SceneNode& skyNode);
void ApplySkyToSunNode(SceneNode& sunNode, const SceneNode& skyNode);

std::shared_ptr<SceneNode> EnsureSky3DChild(const std::shared_ptr<SceneNode>& cena3D, uint32_t& nextNodeId);
std::shared_ptr<SceneNode> EnsureSky3DComponents(const std::shared_ptr<SceneNode>& sky3D, uint32_t& nextNodeId);
std::shared_ptr<SceneNode> FindSky3DParent(const std::shared_ptr<SceneNode>& node);
std::shared_ptr<SceneNode> CreateCena3DScene(uint32_t& nextNodeId);
std::shared_ptr<SceneNode> FindCena3DNode(const std::shared_ptr<SceneNode>& root);
std::shared_ptr<SceneNode> FindSky3DNode(const std::shared_ptr<SceneNode>& root);
std::shared_ptr<SceneNode> FindNodeByType(const std::shared_ptr<SceneNode>& node, const std::string& type);

} // namespace Sharp::Functions::EditorTools
