#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <memory>
#include <algorithm>

namespace Sharp::Functions {

// Valores de SceneNode::meshPartIndex (ver o comentário no campo).
inline constexpr int kMeshPartWhole = -1;      // desenha o mesh inteiro
inline constexpr int kMeshPartGroupOnly = -2;  // só agrupa filhos, sem geometria

// Ondas visiveis logo de cara no editor (antes a agua nascia quase
// parada: altura 0.08 e choppiness 0.25 pareciam um espelho).
inline constexpr float kEditorWaterWaveSpeed = 0.9f;
inline constexpr float kEditorWaterWaveHeight = 0.30f;
inline constexpr float kEditorWaterWaveScale = 0.8f;
inline constexpr float kEditorWaterChoppiness = 0.55f;
inline constexpr float kEditorWaterSpecularIntensity = 1.6f;


enum class EditorViewMode {
    Mode2D,
    Mode3D
};

enum class EditorPlayState {
    Stopped,
    Playing,
    Paused
};

enum class PhysicsBodyType {
    Static,
    Dynamic,
    Kinematic
};

struct SceneNode : public std::enable_shared_from_this<SceneNode> {
    uint32_t id = 0;
    std::string name;
    std::string type; // e.g., "Node2D", "Sprite2D", "Camera2D", "RigidBody2D", "CollisionShape2D", "Node3D", "MeshInstance3D", "Camera3D", "Light3D", "Control", "Label", "Button"

    // Transform properties (supports 2D & 3D)
    float position[3] = {0.0f, 0.0f, 0.0f};
    float rotation[3] = {0.0f, 0.0f, 0.0f};
    float scale[3]    = {1.0f, 1.0f, 1.0f};

    // Node state & visual properties
    bool visible = true;
    float color[4] = {1.0f, 1.0f, 1.0f, 1.0f}; // RGBA tint / modulation
    std::string texturePath;
    std::string meshPath;

    // Qual trecho do mesh este nó desenha (só vale para MeshInstance3D
    // com meshPath). -1 = o mesh inteiro; -2 = só agrupar os filhos,
    // sem desenhar geometria (é o caso do "Objeto 3D" raiz de um
    // modelo importado); >= 0 = índice da parte em Mesh3D::parts
    // (objeto/grupo do .obj). Salvo no .shcn como "MESHPART n".
    int meshPartIndex = -1;

    // Physics & Collision properties
    bool hasCollision = false;
    bool isRigidBody = false;
    PhysicsBodyType bodyType = PhysicsBodyType::Dynamic;
    float mass = 1.0f;
    float friction = 0.5f;
    float bounce = 0.0f;
    int collisionShape = 0; // 0: Box, 1: Circle/Sphere, 2: Capsule

    // Script binding
    std::string scriptPath;

    // Sky3D configuration (used by nodes of type "Sky3D", child of "Cena3D")
    bool hasSkySettings = false;
    bool skyEnabled = true;
    float skySunDirection[3] = {0.42f, 0.66f, 0.36f};
    float skyTurbidity = 2.4f;
    float skyRayleigh = 1.8f;
    float skyMie = 0.0045f;
    float skyMieDirectionalG = 0.82f;
    float skyExposure = 0.70f;
    float skySunIntensity = 4.5f;
    float skySunDiscIntensity = 4.0f;
    // Cor do sol (tinta multiplicada sobre a cor quente do sol; 1,1,1
    // = sem mudança) e força das sombras projetadas (1.0 = padrão).
    float skySunColor[3] = {1.0f, 1.0f, 1.0f};
    float skyShadowStrength = 1.0f;
    float skySunDiscSize = 0.045f;
    float skySunGlare = 0.60f;
    bool skyEnableGodRays = true;
    float skyGodRaysIntensity = 0.45f;
    float skyAmbientIntensity = 0.12f;
    bool skyEnableSunDisc = true;
    bool skyEnableClouds = true;
    float skyCloudCoverage = 0.44f;
    float skyCloudSharpness = 1.25f;
    float skyCloudAltitude = 1200.0f;
    float skyCloudScale = 0.00042f;
    float skyCloudSpeed = 0.0045f;
    float skyCloudOpacity = 0.92f;
    int skyCloudQuality = 1;
    float skyCloudWindDirection = 0.0f;
    float skyCloudThickness = 1.0f;
    float skyCloudAbsorption = 2.0f;
    float skyCloudIntensity = 1.0f;
    bool skyEnableCirrus = true;
    float skyCirrusCoverage = 0.45f;
    float skyCirrusThickness = 1.7f;
    float skyCirrusAbsorption = 2.0f;
    float skyCirrusIntensity = 1.6f;
    float skyCirrusScale = 0.11f;
    float skyCirrusSpeed = 0.2f;
    bool skyEnableStars = true;
    float skyStarIntensity = 0.0f;
    float skyZenithColor[4] = {0.06f, 0.22f, 0.72f, 1.0f};
    float skyHorizonColor[4] = {0.66f, 0.80f, 0.94f, 1.0f};
    float skyGroundColor[4] = {0.36f, 0.43f, 0.52f, 0.55f};

    // Water3D surface configuration.
    float waterColor[4] = {0.10f, 0.58f, 0.62f, 0.50f};
    float waterShallowColor[4] = {0.14f, 0.77f, 0.73f, 0.38f};
    float waterDeepColor[4] = {0.015f, 0.09f, 0.24f, 0.78f};
    float waterWaveSpeed = kEditorWaterWaveSpeed;
    float waterWaveHeight = kEditorWaterWaveHeight;
    float waterWaveScale = kEditorWaterWaveScale;
    float waterChoppiness = kEditorWaterChoppiness;
    float waterSpecularIntensity = kEditorWaterSpecularIntensity;
    float waterFlow[3] = {0.0f, 0.0f, 0.0f};
    float waterFoamIntensity = 1.0f;
    float waterDensity = 1.0f;
    float waterWidth = 20.0f;
    float waterLength = 20.0f;

    // Light3D (poste, lâmpada, etc.): luz de ponto ou cone (spot) que
    // ilumina os meshes da cena. Sem sombra própria — o motor só tem
    // sombra do sol direcional.
    // lightType: 0 = ponto (ilumina em todas as direções), 1 = cone.
    int lightType = 1;
    float lightIntensity = 2.0f;
    float lightColor[3] = {1.0f, 0.85f, 0.65f};
    float lightRange = 8.0f;
    float lightConeAngle = 45.0f; // graus, só vale para o cone

    // Hierarchy
    std::weak_ptr<SceneNode> parent;
    std::vector<std::shared_ptr<SceneNode>> children;

    SceneNode() = default;
    SceneNode(uint32_t nodeId, const std::string& nodeName, const std::string& nodeType)
        : id(nodeId), name(nodeName), type(nodeType) {}

    void AddChild(const std::shared_ptr<SceneNode>& child) {
        if (!child) return;
        child->parent = shared_from_this();
        children.push_back(child);
    }

    bool RemoveChild(uint32_t childId) {
        for (auto it = children.begin(); it != children.end(); ++it) {
            if ((*it)->id == childId) {
                children.erase(it);
                return true;
            }
            if ((*it)->RemoveChild(childId)) {
                return true;
            }
        }
        return false;
    }

    std::shared_ptr<SceneNode> FindById(uint32_t targetId) {
        if (id == targetId) {
            return shared_from_this();
        }
        for (auto& child : children) {
            auto found = child->FindById(targetId);
            if (found) return found;
        }
        return nullptr;
    }
};

} // namespace Sharp::Functions
