#pragma once

#include <cstddef>
#include <cstdint>
#include <istream>
#include <string>
#include <vector>

namespace Sharp::Engine::Scene {

struct SceneNodeData {
    uint32_t id = 0;
    uint32_t parentId = 0;
    std::string type;
    std::string name;
    float position[3] = {0.0f, 0.0f, 0.0f};
    float rotation[3] = {0.0f, 0.0f, 0.0f};
    float scale[3] = {1.0f, 1.0f, 1.0f};
    bool visible = true;
    bool hasCollision = false;
    bool isRigidBody = false;
    float color[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    int bodyType = 1;
    float mass = 1.0f;
    float friction = 0.5f;
    float bounce = 0.0f;
    int collisionShape = 0;
    std::string texturePath;
    std::string meshPath;
    // Trecho do mesh que o nó desenha (-1 = inteiro; -2 = só agrupa
    // os filhos, sem geometria; >= 0 = parte em Mesh3D::parts).
    int meshPartIndex = -1;
    std::string scriptPath;
    bool hasSky = false;
    bool skyEnabled = true;
    float skySunDirection[3] = {0.42f, 0.66f, 0.36f};
    float skyTurbidity = 2.4f;
    float skyRayleigh = 1.8f;
    float skyMie = 0.0045f;
    float skyMieDirectionalG = 0.82f;
    float skyExposure = 0.55f;
    float skySunIntensity = 3.0f;
    float skySunColor[3] = {1.0f, 1.0f, 1.0f};
    float skyShadowStrength = 1.0f;
    float skySunDiscIntensity = 3.5f;
    float skyAmbientIntensity = 0.12f;
    bool skyEnableSunDisc = true;
    float skySunDiscSize = 0.045f;
    float skySunGlare = 0.60f;
    bool skyEnableGodRays = true;
    float skyGodRaysIntensity = 0.45f;
    bool skyEnableStars = true;
    float skyStarIntensity = 0.0f;
    float skyZenithColor[4] = {0.06f, 0.22f, 0.72f, 1.0f};
    float skyHorizonColor[4] = {0.66f, 0.80f, 0.94f, 1.0f};
    float skyGroundColor[4] = {0.36f, 0.43f, 0.52f, 0.55f};
    // Water3D / Light3D / Animacao: antes o ParseScene so aceitava
    // os registros e o jogo transpilado perdia agua/luz/animacao.
    float waterColor[4] = {0.10f, 0.58f, 0.62f, 0.50f};
    float waterShallowColor[4] = {0.14f, 0.77f, 0.73f, 0.38f};
    float waterDeepColor[4] = {0.015f, 0.09f, 0.24f, 0.78f};
    float waterWaveSpeed = 0.9f, waterWaveHeight = 0.30f;
    float waterWaveScale = 0.8f, waterChoppiness = 0.55f;
    float waterSpecularIntensity = 1.6f;
    float waterFlow[3] = {0.0f, 0.0f, 0.0f};
    float waterFoamIntensity = 1.0f, waterDensity = 1.0f;
    int waterFxQuality = 2;
    bool waterRays = true, waterCaustics = true;
    float waterWidth = 20.0f, waterLength = 20.0f;
    int lightType = 1;
    float lightIntensity = 2.0f;
    float lightColor[3] = {1.0f, 0.85f, 0.65f};
    float lightRange = 8.0f, lightConeAngle = 45.0f;
    float animDuration = 5.0f;
    bool animLoop = true, animAutoplay = true;
    struct Keyframe { float time = 0.0f; float position[3]{}; float rotation[3]{}; float scale[3]{1.0f, 1.0f, 1.0f}; };
    std::vector<Keyframe> animKeyframes;
};

struct SceneData {
    std::vector<SceneNodeData> nodes;
    std::size_t rootIndex = 0;
};

[[nodiscard]] bool ParseScene(std::istream& input, SceneData& scene, std::string& error);

} // namespace Sharp::Engine::Scene
