#include "Functions/Editor/Tools/3D/SceneTools.hpp"
#include "Engine/3D/Math/Quaternion.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace Sharp::Functions::EditorTools {

namespace {

std::shared_ptr<SceneNode> EnsureChild(
    const std::shared_ptr<SceneNode>& parent,
    uint32_t& nextNodeId,
    const char* name,
    const char* type
) {
    if (!parent) return nullptr;
    for (const auto& child : parent->children) {
        if (child && child->type == type) return child;
    }
    auto node = std::make_shared<SceneNode>(nextNodeId++, name, type);
    parent->AddChild(node);
    return node;
}

} // namespace

std::vector<EditorNodeTemplate3D> GetEditorNodeTemplates3D() {
    return {
        {"Node3D", "Node3D", "Agrupa objetos espaciais e transformações."},
        {"MeshInstance3D", "MeshInstance3D", "Exibe uma malha 3D na cena."},
        {"Camera3D", "Camera3D", "Define um ponto de vista para a cena."},
        {"Light3D", "Light3D", "Luz de poste/lâmpada: ponto ou cone que ilumina a cena."},
        {"Sky3D", kSky3DType, "Controla o céu e a iluminação do ambiente."},
        {"CloudVolume3D", kCloudVolume3DType, "Configura a densidade e a camada de nuvens do céu."},
        {"Water3D", kWater3DType, "Cria uma superfície de água."},
        {"Sun3D", kSun3DType, "Representa o sol associado ao céu."},
    };
}

bool CanAddEditorNode3D(
    const std::shared_ptr<SceneNode>& parent,
    const std::string& type
) {
    if (!parent) return false;

    const bool isSceneRoot = parent->type == kCena3DType || parent->type == "Scene3D";
    const bool isDirectionalLight = type == "Light3D" || type == "DirectionalLight";
    if (isSceneRoot) {
        if (type == kSky3DType) {
            for (const auto& child : parent->children) {
                if (child && (child->type == kSky3DType || child->name == kSky3DName))
                    return false;
            }
            return true;
        }
        return type == kWater3DType || type == "MeshInstance3D" ||
             type == "Camera3D" || isDirectionalLight || type == "Node3D";
    }
    if (parent->type == kSky3DType) {
        if (type == kCloudVolume3DType) {
            return std::none_of(parent->children.begin(), parent->children.end(),
                                [](const auto& child) {
                                    return child && child->type == kCloudVolume3DType;
                                });
        }
        return type == kSun3DType;
    }
    if (parent->type == "Water3D" || parent->type == "MeshInstance3D" ||
        parent->type == "Camera3D" || parent->type == "Light3D") {
        return type == "Node3D" || type == "MeshInstance3D";
    }
    if (parent->type == "Node3D") {
        return type == "Node3D" || type == "MeshInstance3D" ||
               type == "Camera3D" || isDirectionalLight || type == kWater3DType;
    }
    return false;
}

std::vector<EditorNodeTemplate3D> GetCompatibleEditorNodeTemplates3D(
    const std::shared_ptr<SceneNode>& parent
) {
    std::vector<EditorNodeTemplate3D> compatible;
    for (const auto& nodeTemplate : GetEditorNodeTemplates3D()) {
        if (CanAddEditorNode3D(parent, nodeTemplate.type))
            compatible.push_back(nodeTemplate);
    }
    return compatible;
}

std::shared_ptr<SceneNode> CreateEditorNode3D(
    uint32_t& nextNodeId,
    const std::string& name,
    const std::string& type
) {
    if (type == kCena3DType || type == "Cena3D") {
        auto cena = CreateCena3DScene(nextNodeId);
        cena->name = name;
        return cena;
    }
    if (type == kSky3DType) {
        auto sky = std::make_shared<SceneNode>(nextNodeId++, name, kSky3DType);
        ApplySkySettingsToNode(*sky, DefaultSkySettings());
        EnsureSky3DComponents(sky, nextNodeId);
        return sky;
    }
    if (type == kWater3DType) {
        const std::string nodeName = name.empty() ? kWater3DName : name;
        return std::make_shared<SceneNode>(nextNodeId++, nodeName, kWater3DType);
    }
    if (type == kCloudVolume3DType) {
        const std::string nodeName = name.empty() ? "CloudVolume3D" : name;
        auto cloudVolume =
            std::make_shared<CloudVolume3D>(nextNodeId++, nodeName);
        ApplySkySettingsToNode(*cloudVolume, DefaultSkySettings());
        cloudVolume->skyEnableClouds = true;
        return cloudVolume;
    }
    if (type == kSun3DType ||
        type == "Node3D" || type == "MeshInstance3D" ||
        type == "Camera3D" || type == "Light3D" || type == "DirectionalLight") {
        const char* nodeName = name.c_str();
        if (type == "DirectionalLight") nodeName = "DirectionalLight";
        const std::string nodeType = type == "DirectionalLight" ? "Light3D" : type;
        auto node = std::make_shared<SceneNode>(nextNodeId++, nodeName, nodeType);
        if (type == kSun3DType) {
            node->color[0] = 1.0f;
            node->color[1] = 0.91f;
            node->color[2] = 0.74f;
        }
        if (type == "Light3D") {
            // Uma lâmpada nasce a 1,5 m do chão, apontando para baixo,
            // para iluminar alguma coisa logo de cara.
            node->position[1] = 1.5f;
        }
        return node;
    }
    return nullptr;
}

Renderer::SkySettings DefaultSkySettings() {
    Renderer::SkySettings sky;
    sky.sunDirection = Math::Vector3(0.42f, 0.66f, 0.36f);
    sky.enableClouds = false;
    sky.enableCirrus = false;
    sky.cloudCoverage = 0.54f;
    sky.cloudSharpness = 1.55f;
    sky.cloudScale = 0.0005f;
    sky.cloudOpacity = 0.96f;
    sky.cloudWindDirection = 0.0f;
    sky.cloudThickness = 1.0f;
    sky.cloudAbsorption = 2.0f;
    sky.cloudIntensity = 1.0f;
    sky.cirrusCoverage = 0.45f;
    sky.cirrusThickness = 1.7f;
    sky.cirrusAbsorption = 2.0f;
    sky.cirrusIntensity = 1.6f;
    sky.cirrusScale = 1.2f;
    sky.cirrusSpeed = 0.2f;
    sky.exposure = 0.75f;
    sky.ambientIntensity = 0.12f;
    sky.zenithColor = Renderer::Color(0.04f, 0.16f, 0.65f, 1.0f);
    sky.horizonColor = Renderer::Color(0.52f, 0.72f, 0.92f, 1.0f);
    sky.groundColor = Renderer::Color(0.36f, 0.43f, 0.52f, 0.55f);
    return sky;
}

void ApplySkySettingsToNode(SceneNode& node, const Renderer::SkySettings& settings) {
    node.hasSkySettings = true;
    node.skyEnabled = true;
    node.skySunDirection[0] = settings.sunDirection.x;
    node.skySunDirection[1] = settings.sunDirection.y;
    node.skySunDirection[2] = settings.sunDirection.z;
    node.skyTurbidity = settings.turbidity;
    node.skyRayleigh = settings.rayleigh;
    node.skyMie = settings.mie;
    node.skyMieDirectionalG = settings.mieDirectionalG;
    node.skyExposure = settings.exposure;
    node.skySunIntensity = settings.sunIntensity;
    node.skySunColor[0] = settings.sunColor.r;
    node.skySunColor[1] = settings.sunColor.g;
    node.skySunColor[2] = settings.sunColor.b;
    node.skyShadowStrength = settings.shadowStrength;
    node.skySunDiscIntensity = settings.sunDiscIntensity;
    node.skySunDiscSize = settings.sunDiscSize;
    node.skySunGlare = settings.sunGlare;
    node.skyEnableGodRays = settings.enableGodRays;
    node.skyGodRaysIntensity = settings.godRaysIntensity;
    node.skyAmbientIntensity = settings.ambientIntensity;
    node.skyEnableSunDisc = settings.enableSunDisc;
    node.skyEnableClouds = settings.enableClouds;
    node.skyCloudCoverage = settings.cloudCoverage;
    node.skyCloudSharpness = settings.cloudSharpness;
    node.skyCloudAltitude = settings.cloudAltitude;
    node.skyCloudScale = settings.cloudScale;
    node.skyCloudSpeed = settings.cloudSpeed;
    node.skyCloudOpacity = settings.cloudOpacity;
    node.skyCloudQuality = static_cast<int>(settings.cloudQuality);
    node.skyCloudWindDirection = settings.cloudWindDirection;
    node.skyCloudThickness = settings.cloudThickness;
    node.skyCloudAbsorption = settings.cloudAbsorption;
    node.skyCloudIntensity = settings.cloudIntensity;
    node.skyEnableCirrus = settings.enableCirrus;
    node.skyCirrusCoverage = settings.cirrusCoverage;
    node.skyCirrusThickness = settings.cirrusThickness;
    node.skyCirrusAbsorption = settings.cirrusAbsorption;
    node.skyCirrusIntensity = settings.cirrusIntensity;
    node.skyCirrusScale = settings.cirrusScale;
    node.skyCirrusSpeed = settings.cirrusSpeed;
    node.skyEnableStars = settings.enableStars;
    node.skyStarIntensity = settings.starIntensity;
    node.skyZenithColor[0] = settings.zenithColor.r; node.skyZenithColor[1] = settings.zenithColor.g; node.skyZenithColor[2] = settings.zenithColor.b; node.skyZenithColor[3] = settings.zenithColor.a;
    node.skyHorizonColor[0] = settings.horizonColor.r; node.skyHorizonColor[1] = settings.horizonColor.g; node.skyHorizonColor[2] = settings.horizonColor.b; node.skyHorizonColor[3] = settings.horizonColor.a;
    node.skyGroundColor[0] = settings.groundColor.r; node.skyGroundColor[1] = settings.groundColor.g; node.skyGroundColor[2] = settings.groundColor.b; node.skyGroundColor[3] = settings.groundColor.a;
}

Renderer::SkySettings SkySettingsFromNode(const SceneNode& node) {
    Renderer::SkySettings settings = DefaultSkySettings();
    const SceneNode* cloudSettings = &node;
    for (const auto& child : node.children) {
        if (child && child->type == kCloudVolume3DType) {
            cloudSettings = child.get();
            break;
        }
    }
    settings.sunDirection = Math::Vector3(node.skySunDirection[0], node.skySunDirection[1], node.skySunDirection[2]);
    settings.turbidity = node.skyTurbidity;
    settings.rayleigh = node.skyRayleigh;
    settings.mie = node.skyMie;
    settings.mieDirectionalG = node.skyMieDirectionalG;
    settings.exposure = node.skyExposure;
    settings.sunIntensity = node.skySunIntensity;
    settings.sunColor = Renderer::Color(node.skySunColor[0], node.skySunColor[1],
                                        node.skySunColor[2], 1.0f);
    settings.shadowStrength = node.skyShadowStrength;
    settings.sunDiscIntensity = node.skySunDiscIntensity;
    settings.sunDiscSize = node.skySunDiscSize;
    settings.sunGlare = node.skySunGlare;
    settings.enableGodRays = node.skyEnableGodRays;
    settings.godRaysIntensity = node.skyGodRaysIntensity;
    settings.ambientIntensity = node.skyAmbientIntensity;
    settings.enableSunDisc = node.skyEnableSunDisc;
    settings.enableClouds = cloudSettings->skyEnableClouds;
    settings.cloudCoverage = cloudSettings->skyCloudCoverage;
    settings.cloudSharpness = cloudSettings->skyCloudSharpness;
    settings.cloudAltitude = cloudSettings->skyCloudAltitude;
    settings.cloudScale = cloudSettings->skyCloudScale;
    settings.cloudSpeed = cloudSettings->skyCloudSpeed;
    settings.cloudOpacity = cloudSettings->skyCloudOpacity;
    settings.cloudQuality = static_cast<Renderer::CloudQuality>(
        std::clamp(cloudSettings->skyCloudQuality, 0, 2));
    settings.cloudWindDirection = cloudSettings->skyCloudWindDirection;
    settings.cloudThickness = cloudSettings->skyCloudThickness;
    settings.cloudAbsorption = cloudSettings->skyCloudAbsorption;
    settings.cloudIntensity = cloudSettings->skyCloudIntensity;
    settings.enableCirrus = node.skyEnableCirrus;
    settings.cirrusCoverage = node.skyCirrusCoverage;
    settings.cirrusThickness = node.skyCirrusThickness;
    settings.cirrusAbsorption = node.skyCirrusAbsorption;
    settings.cirrusIntensity = node.skyCirrusIntensity;
    settings.cirrusScale = node.skyCirrusScale;
    settings.cirrusSpeed = node.skyCirrusSpeed;
    settings.enableStars = node.skyEnableStars;
    settings.starIntensity = node.skyStarIntensity;
    settings.zenithColor = Renderer::Color(node.skyZenithColor[0], node.skyZenithColor[1], node.skyZenithColor[2], node.skyZenithColor[3]);
    settings.horizonColor = Renderer::Color(node.skyHorizonColor[0], node.skyHorizonColor[1], node.skyHorizonColor[2], node.skyHorizonColor[3]);
    settings.groundColor = Renderer::Color(node.skyGroundColor[0], node.skyGroundColor[1], node.skyGroundColor[2], node.skyGroundColor[3]);
    return settings;
}

Math::Vector3 SunDirectionFromElevationAzimuth(float elevationDeg, float azimuthDeg) {
    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    const float elevation = elevationDeg * kDegToRad;
    const float azimuth = azimuthDeg * kDegToRad;
    const float cosElevation = std::cos(elevation);
    return Math::Vector3(cosElevation * std::cos(azimuth),
                         std::sin(elevation),
                         cosElevation * std::sin(azimuth));
}

void ElevationAzimuthFromDirection(const Math::Vector3& direction,
                                   float& elevationDeg, float& azimuthDeg) {
    constexpr float kRadToDeg = 180.0f / 3.14159265358979323846f;
    const float length = direction.Length();
    if (length < 1e-6f) {
        elevationDeg = 45.0f;
        azimuthDeg = 0.0f;
        return;
    }
    const Math::Vector3 dir = direction * (1.0f / length);
    elevationDeg = std::asin(std::clamp(dir.y, -1.0f, 1.0f)) * kRadToDeg;
    azimuthDeg = std::atan2(dir.z, dir.x) * kRadToDeg;
    if (azimuthDeg < 0.0f) azimuthDeg += 360.0f;
}

void WaterEffectiveSize(float waterWidth, float waterLength,
                        float worldScaleX, float worldScaleZ,
                        float& effectiveWidth, float& effectiveLength) {
    effectiveWidth = waterWidth * std::max(worldScaleX, 0.01f);
    effectiveLength = waterLength * std::max(worldScaleZ, 0.01f);
}

Math::Vector3 SunNodeRotationFromDirection(const Math::Vector3& direction) {
    float elevationDeg = 45.0f, azimuthDeg = 0.0f;
    ElevationAzimuthFromDirection(direction, elevationDeg, azimuthDeg);
    // FromEuler(pitch, yaw, roll) com pitch = -elevação e
    // yaw = 90° - azimute aponta o +Z do node para a direção do sol.
    return Math::Vector3(-elevationDeg, 90.0f - azimuthDeg, 0.0f);
}

Math::Vector3 SunDirectionFromNodeRotation(const float rotationDeg[3]) {
    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    const Math::Quaternion rotation = Math::Quaternion::FromEuler(
        rotationDeg[0] * kDegToRad, rotationDeg[1] * kDegToRad,
        rotationDeg[2] * kDegToRad);
    return rotation * Math::Vector3(0.0f, 0.0f, 1.0f);
}

void ApplySunNodePositionToSky(SceneNode& sunNode, SceneNode& skyNode) {
    const Math::Vector3 sunPos(sunNode.position[0], sunNode.position[1],
                               sunNode.position[2]);
    const Math::Vector3 skyPos(skyNode.position[0], skyNode.position[1],
                               skyNode.position[2]);
    const Math::Vector3 offset = sunPos - skyPos;
    if (offset.LengthSquared() < 0.01f * 0.01f) return;
    const Math::Vector3 direction = offset.Normalized();
    skyNode.skySunDirection[0] = direction.x;
    skyNode.skySunDirection[1] = direction.y;
    skyNode.skySunDirection[2] = direction.z;
}

void ApplySunNodeRotationToSky(SceneNode& sunNode, SceneNode& skyNode) {
    const Math::Vector3 direction = SunDirectionFromNodeRotation(sunNode.rotation);
    if (direction.LengthSquared() < 0.5f) return;
    const Math::Vector3 normalized = direction.Normalized();
    skyNode.skySunDirection[0] = normalized.x;
    skyNode.skySunDirection[1] = normalized.y;
    skyNode.skySunDirection[2] = normalized.z;
}

void ApplySunNodeScaleToSky(SceneNode& sunNode, SceneNode& skyNode) {
    const float scaleX = sunNode.scale[0];
    if (!std::isfinite(scaleX) || scaleX <= 0.001f) return;
    skyNode.skySunDiscSize = std::clamp(kSunDiscBaseSize * scaleX, 0.005f, 0.5f);
}

void ApplySkyToSunNode(SceneNode& sunNode, const SceneNode& skyNode) {
    const Math::Vector3 direction(skyNode.skySunDirection[0],
                                  skyNode.skySunDirection[1],
                                  skyNode.skySunDirection[2]);
    const Math::Vector3 normalized = direction.LengthSquared() > 1e-8f
        ? direction.Normalized()
        : Math::Vector3(0.42f, 0.66f, 0.36f).Normalized();
    const Math::Vector3 skyPos(skyNode.position[0], skyNode.position[1],
                               skyNode.position[2]);
    const Math::Vector3 position = skyPos + normalized * kSunNodeDistance;
    sunNode.position[0] = position.x;
    sunNode.position[1] = position.y;
    sunNode.position[2] = position.z;
    const Math::Vector3 rotation = SunNodeRotationFromDirection(normalized);
    sunNode.rotation[0] = rotation.x;
    sunNode.rotation[1] = rotation.y;
    sunNode.rotation[2] = rotation.z;
    const float discScale = std::clamp(
        skyNode.skySunDiscSize / kSunDiscBaseSize, 0.1f, 11.0f);
    sunNode.scale[0] = discScale;
    sunNode.scale[1] = discScale;
    sunNode.scale[2] = discScale;
}

std::shared_ptr<SceneNode> FindNodeByType(const std::shared_ptr<SceneNode>& node, const std::string& type) {
    if (!node) return nullptr;
    if (node->type == type) return node;
    for (const auto& child : node->children) {
        if (auto found = FindNodeByType(child, type)) return found;
    }
    return nullptr;
}

std::shared_ptr<SceneNode> FindCena3DNode(const std::shared_ptr<SceneNode>& root) {
    return FindNodeByType(root, kCena3DType);
}

std::shared_ptr<SceneNode> FindSky3DParent(const std::shared_ptr<SceneNode>& node) {
    if (!node) return nullptr;
    const auto parent = node->parent.lock();
    return parent && parent->type == kSky3DType ? parent : nullptr;
}

std::shared_ptr<SceneNode> EnsureSky3DComponents(
    const std::shared_ptr<SceneNode>& sky3D,
    uint32_t& nextNodeId
) {
    if (!sky3D || sky3D->type != kSky3DType) return nullptr;
    const bool hasSun = std::any_of(sky3D->children.begin(), sky3D->children.end(),
                                    [](const auto& child) {
                                        return child && child->type == kSun3DType;
                                    });
    auto sun = EnsureChild(sky3D, nextNodeId, kSun3DName, kSun3DType);
    if (sun && !hasSun) {
        sun->color[0] = 1.0f;
        sun->color[1] = 0.91f;
        sun->color[2] = 0.74f;
    }
    return sky3D;
}

std::shared_ptr<SceneNode> EnsureSky3DChild(const std::shared_ptr<SceneNode>& cena3D, uint32_t& nextNodeId) {
    if (!cena3D) return nullptr;
    for (const auto& child : cena3D->children) {
        if (child && (child->type == kSky3DType || child->name == kSky3DName)) {
            if (!child->hasSkySettings) ApplySkySettingsToNode(*child, DefaultSkySettings());
            return EnsureSky3DComponents(child, nextNodeId);
        }
    }
    auto sky = std::make_shared<SceneNode>(nextNodeId++, kSky3DName, kSky3DType);
    ApplySkySettingsToNode(*sky, DefaultSkySettings());
    cena3D->AddChild(sky);
    return EnsureSky3DComponents(sky, nextNodeId);
}

std::shared_ptr<SceneNode> FindSky3DNode(const std::shared_ptr<SceneNode>& root) {
    if (!root) return nullptr;
    auto cena = FindNodeByType(root, kCena3DType);
    if (cena) {
        for (const auto& child : cena->children) {
            if (child && (child->type == kSky3DType || child->name == kSky3DName)) return child;
        }
        return nullptr;
    }
    std::function<std::shared_ptr<SceneNode>(const std::shared_ptr<SceneNode>&)> visit;
    visit = [&](const std::shared_ptr<SceneNode>& n) -> std::shared_ptr<SceneNode> {
        if (!n) return nullptr;
        if (n->type == kSky3DType || n->name == kSky3DName) return n;
        for (const auto& c : n->children) if (auto f = visit(c)) return f;
        return nullptr;
    };
    return visit(root);
}

std::shared_ptr<SceneNode> CreateCena3DScene(uint32_t& nextNodeId) {
    auto cena = std::make_shared<SceneNode>(nextNodeId++, "Cena 3D", kCena3DType);
    EnsureSky3DChild(cena, nextNodeId);
    return cena;
}

} // namespace Sharp::Functions::EditorTools
