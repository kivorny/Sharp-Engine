#include "Engine/Scene/SceneLoader.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace Sharp::Engine::Scene {
namespace {

bool ReadFloat(std::istream& input, float& value) {
    double parsed = 0.0;
    if (!(input >> parsed) || !std::isfinite(parsed) ||
        parsed > std::numeric_limits<float>::max() ||
        parsed < -std::numeric_limits<float>::max()) {
        return false;
    }
    value = static_cast<float>(parsed);
    return true;
}

std::string DecodeScenePath(const std::string& path) {
    std::string out;
    for (size_t i = 0; i < path.size(); ++i) {
        if (path[i] == '%' && i + 2 < path.size()) {
            const std::string hex = path.substr(i + 1, 2);
            if (hex == "20") { out += ' '; i += 2; continue; }
            if (hex == "25") { out += '%'; i += 2; continue; }
        }
        out += path[i];
    }
    return out;
}

bool ReadFlag(std::istream& input, bool& value) {
    int parsed = 0;
    if (!(input >> parsed) || (parsed != 0 && parsed != 1)) return false;
    value = parsed != 0;
    return true;
}

} // namespace

bool ParseScene(std::istream& input, SceneData& scene, std::string& error) {
    scene = {};
    error.clear();
    std::string line;
    std::unordered_map<uint32_t, std::size_t> nodeIndices;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::istringstream row(line);
        std::string tag;
        row >> tag;
        if (tag == "NODE") {
            SceneNodeData node;
            if (!(row >> node.id >> node.parentId >> node.type) || node.id == 0) {
                error = "Registro NODE inválido.";
                return false;
            }
            std::getline(row, node.name);
            const auto first = node.name.find_first_not_of(" \t");
            node.name = first == std::string::npos ? node.type : node.name.substr(first);
            node.hasSky = node.type == "Sky3D";
            if (!nodeIndices.emplace(node.id, scene.nodes.size()).second) {
                error = "A cena contém IDs de nó duplicados.";
                return false;
            }
            scene.nodes.push_back(std::move(node));
            continue;
        }
        if (scene.nodes.empty()) {
            error = "A cena contém propriedades antes do primeiro nó.";
            return false;
        }
        auto& node = scene.nodes.back();
        bool valid = true;
        if (tag == "TRANSFORM") {
            for (float& value : node.position) valid = valid && ReadFloat(row, value);
            for (float& value : node.rotation) valid = valid && ReadFloat(row, value);
            for (float& value : node.scale) valid = valid && ReadFloat(row, value);
        } else if (tag == "PROPERTIES") {
            valid = ReadFlag(row, node.visible) &&
                    ReadFlag(row, node.hasCollision) &&
                    ReadFlag(row, node.isRigidBody);
            for (float& value : node.color) valid = valid && ReadFloat(row, value);
        } else if (tag == "PHYSICS") {
            valid = static_cast<bool>(row >> node.bodyType) &&
                    ReadFloat(row, node.mass) &&
                    ReadFloat(row, node.friction) &&
                    ReadFloat(row, node.bounce) &&
                    static_cast<bool>(row >> node.collisionShape);
        } else if (tag == "VISUAL") {
            valid = static_cast<bool>(row >> node.texturePath >> node.meshPath);
            node.texturePath = node.texturePath == "-" ? "" : DecodeScenePath(node.texturePath);
            node.meshPath = node.meshPath == "-" ? "" : DecodeScenePath(node.meshPath);
        } else if (tag == "MESHPART") {
            int partIndex = -1;
            valid = static_cast<bool>(row >> partIndex);
            if (valid) node.meshPartIndex = partIndex;
        } else if (tag == "SCRIPT") {
            valid = static_cast<bool>(row >> node.scriptPath);
            node.scriptPath = node.scriptPath == "-" ? "" : DecodeScenePath(node.scriptPath);
        } else if (tag == "SKY2") {
            valid = ReadFlag(row, node.skyEnabled);
            for (float& value : node.skySunDirection) valid = valid && ReadFloat(row, value);
            valid = valid &&
                    ReadFloat(row, node.skyTurbidity) &&
                    ReadFloat(row, node.skyRayleigh) &&
                    ReadFloat(row, node.skyMie) &&
                    ReadFloat(row, node.skyMieDirectionalG) &&
                    ReadFloat(row, node.skyExposure) &&
                    ReadFloat(row, node.skySunIntensity) &&
                    ReadFloat(row, node.skySunDiscIntensity) &&
                    ReadFloat(row, node.skyAmbientIntensity) &&
                    ReadFlag(row, node.skyEnableSunDisc) &&
                    ReadFlag(row, node.skyEnableStars) &&
                    ReadFloat(row, node.skyStarIntensity);
            for (float& value : node.skyZenithColor) valid = valid && ReadFloat(row, value);
            for (float& value : node.skyHorizonColor) valid = valid && ReadFloat(row, value);
            for (float& value : node.skyGroundColor) valid = valid && ReadFloat(row, value);
            valid = valid &&
                    ReadFloat(row, node.skySunDiscSize) &&
                    ReadFloat(row, node.skySunGlare) &&
                    ReadFlag(row, node.skyEnableGodRays) &&
                    ReadFloat(row, node.skyGodRaysIntensity);
            for (float& value : node.skySunColor) valid = valid && ReadFloat(row, value);
            valid = valid && ReadFloat(row, node.skyShadowStrength);
            // Campos legados no fim do SKY2 (cenas antigas): le e ignora.
            {
                bool legacyFlag = false;
                float legacyValue = 0.0f;
                int legacyInt = 0;
                if (valid && ReadFlag(row, legacyFlag)) {
                    for (int i = 0; i < 6; ++i) ReadFloat(row, legacyValue);
                    row >> legacyInt;
                }
            }
            node.hasSky = true;
        } else if (tag == "SKY") {
            bool unusedFlag = false;
            float unusedLegacyLayerValues[6]{};
            valid = ReadFlag(row, node.skyEnabled);
            for (float& value : node.skySunDirection) valid = valid && ReadFloat(row, value);
            valid = valid &&
                    ReadFloat(row, node.skyTurbidity) &&
                    ReadFloat(row, node.skyRayleigh) &&
                    ReadFloat(row, node.skyMie) &&
                    ReadFloat(row, node.skyMieDirectionalG) &&
                    ReadFloat(row, node.skyExposure) &&
                    ReadFloat(row, node.skySunIntensity) &&
                    ReadFloat(row, node.skySunDiscIntensity) &&
                    ReadFloat(row, node.skyAmbientIntensity) &&
                    ReadFlag(row, node.skyEnableSunDisc) &&
                    ReadFlag(row, unusedFlag) &&
                    ReadFloat(row, unusedLegacyLayerValues[0]) &&
                    ReadFloat(row, unusedLegacyLayerValues[1]) &&
                    ReadFloat(row, unusedLegacyLayerValues[2]) &&
                    ReadFloat(row, unusedLegacyLayerValues[3]) &&
                    ReadFloat(row, unusedLegacyLayerValues[4]) &&
                    ReadFloat(row, unusedLegacyLayerValues[5]) &&
                    ReadFlag(row, node.skyEnableStars) &&
                    ReadFloat(row, node.skyStarIntensity);
            for (float& value : node.skyZenithColor) valid = valid && ReadFloat(row, value);
            for (float& value : node.skyHorizonColor) valid = valid && ReadFloat(row, value);
            for (float& value : node.skyGroundColor) valid = valid && ReadFloat(row, value);
            int unusedQuality = 1;
            float unusedTail[4]{};
            int unusedLegacyFlag = 1;
            float unusedLegacyValues[6]{};
            if (valid) {
                row >> unusedQuality
                    >> unusedTail[0] >> unusedTail[1] >> unusedTail[2] >> unusedTail[3]
                    >> unusedLegacyFlag
                    >> unusedLegacyValues[0] >> unusedLegacyValues[1]
                    >> unusedLegacyValues[2] >> unusedLegacyValues[3]
                    >> unusedLegacyValues[4] >> unusedLegacyValues[5];
                // Campos finais do SKY do editor (tamanho do disco,
                // brilho, raios, cor do sol e força da sombra): opcionais,
                // para cenas salvas antes deles continuarem carregando.
                int godRaysEnabled = 1;
                if (!(row >> node.skySunDiscSize)) node.skySunDiscSize = 0.045f;
                if (!(row >> node.skySunGlare)) node.skySunGlare = 0.60f;
                if (!(row >> godRaysEnabled)) godRaysEnabled = 1;
                node.skyEnableGodRays = (godRaysEnabled != 0);
                if (!(row >> node.skyGodRaysIntensity)) node.skyGodRaysIntensity = 0.45f;
                if (!(row >> node.skySunColor[0] >> node.skySunColor[1] >> node.skySunColor[2])) {
                    node.skySunColor[0] = node.skySunColor[1] = node.skySunColor[2] = 1.0f;
                }
                if (!(row >> node.skyShadowStrength)) node.skyShadowStrength = 1.0f;
            }
            node.hasSky = true;
        } else if (tag == "WATER") {
            for (float& v : node.waterColor) valid = valid && ReadFloat(row, v);
            valid = valid && ReadFloat(row, node.waterWaveSpeed) &&
                    ReadFloat(row, node.waterWaveHeight) &&
                    ReadFloat(row, node.waterWidth) && ReadFloat(row, node.waterLength);
            // Campos novos sao opcionais (cenas antigas param aqui).
            float shallow[4], deep[4], scale = 0, chop = 0, spec = 0;
            bool ok = true;
            for (float& v : shallow) ok = ok && ReadFloat(row, v);
            for (float& v : deep) ok = ok && ReadFloat(row, v);
            ok = ok && ReadFloat(row, scale) && ReadFloat(row, chop) && ReadFloat(row, spec);
            if (ok) {
                for (int i = 0; i < 4; ++i) { node.waterShallowColor[i] = shallow[i]; node.waterDeepColor[i] = deep[i]; }
                node.waterWaveScale = scale; node.waterChoppiness = chop;
                node.waterSpecularIntensity = spec;
                float flow[3], foam = 0, density = 0;
                bool ok2 = true;
                for (float& v : flow) ok2 = ok2 && ReadFloat(row, v);
                ok2 = ok2 && ReadFloat(row, foam) && ReadFloat(row, density);
                if (ok2) {
                    for (int i = 0; i < 3; ++i) node.waterFlow[i] = flow[i];
                    node.waterFoamIntensity = foam; node.waterDensity = density;
                    int fx = 2; bool rays = true, caustics = true;
                    if ((row >> fx) && ReadFlag(row, rays) && ReadFlag(row, caustics)) {
                        node.waterFxQuality = std::clamp(fx, 0, 3);
                        node.waterRays = rays; node.waterCaustics = caustics;
                    }
                }
            }
        } else if (tag == "LIGHT") {
            valid = static_cast<bool>(row >> node.lightType) &&
                    ReadFloat(row, node.lightIntensity);
            for (float& v : node.lightColor) valid = valid && ReadFloat(row, v);
            valid = valid && ReadFloat(row, node.lightRange) &&
                    ReadFloat(row, node.lightConeAngle);
            node.lightType = std::clamp(node.lightType, 0, 1);
        } else if (tag == "ANIMACAO") {
            valid = ReadFloat(row, node.animDuration) &&
                    ReadFlag(row, node.animLoop) && ReadFlag(row, node.animAutoplay);
        } else if (tag == "KEYFRAME") {
            SceneNodeData::Keyframe key;
            valid = ReadFloat(row, key.time);
            for (float& v : key.position) valid = valid && ReadFloat(row, v);
            for (float& v : key.rotation) valid = valid && ReadFloat(row, v);
            for (float& v : key.scale) valid = valid && ReadFloat(row, v);
            if (valid) node.animKeyframes.push_back(key);
        } else if (tag == "MESHPART") {
            // Ja tratado acima; mantido para compatibilidade.
        } else {
            error = "Registro de cena desconhecido: " + tag;
            return false;
        }
        if (!valid) {
            error = "Registro " + tag + " inválido no nó " + std::to_string(node.id) + ".";
            return false;
        }
    }

    if (scene.nodes.empty()) {
        error = "A cena não contém nós.";
        return false;
    }

    std::unordered_set<uint32_t> removedNodeIds;
    bool removedAnyNode = true;
    while (removedAnyNode) {
        removedAnyNode = false;
        for (const auto& node : scene.nodes) {
            if (node.type == "CloudVolume3D" || node.type == "Clouds3D" ||
                removedNodeIds.count(node.parentId) != 0) {
                removedAnyNode |= removedNodeIds.insert(node.id).second;
            }
        }
    }
    if (!removedNodeIds.empty()) {
        scene.nodes.erase(
            std::remove_if(scene.nodes.begin(), scene.nodes.end(),
                           [&removedNodeIds](const SceneNodeData& node) {
                               return removedNodeIds.count(node.id) != 0;
                           }),
            scene.nodes.end());
        nodeIndices.clear();
        for (std::size_t i = 0; i < scene.nodes.size(); ++i) {
            nodeIndices.emplace(scene.nodes[i].id, i);
        }
    }
    if (scene.nodes.empty()) {
        error = "A cena não contém nós válidos.";
        return false;
    }

    std::size_t rootCount = 0;
    std::unordered_map<uint32_t, std::vector<std::size_t>> children;
    for (std::size_t i = 0; i < scene.nodes.size(); ++i) {
        const auto parentId = scene.nodes[i].parentId;
        if (parentId == 0) {
            scene.rootIndex = i;
            ++rootCount;
        } else if (nodeIndices.find(parentId) == nodeIndices.end()) {
            error = "A cena referencia um nó pai inexistente.";
            return false;
        } else {
            children[parentId].push_back(i);
        }
    }
    if (rootCount != 1) {
        error = "A cena precisa ter exatamente um nó raiz.";
        return false;
    }

    std::vector<bool> visited(scene.nodes.size(), false);
    std::vector<std::size_t> pending{scene.rootIndex};
    std::size_t reached = 0;
    while (!pending.empty()) {
        const std::size_t index = pending.back();
        pending.pop_back();
        if (visited[index]) continue;
        visited[index] = true;
        ++reached;
        const auto childNodes = children.find(scene.nodes[index].id);
        if (childNodes != children.end()) {
            pending.insert(pending.end(), childNodes->second.begin(), childNodes->second.end());
        }
    }
    if (reached != scene.nodes.size()) {
        error = "A hierarquia da cena contém ciclos ou nós desconectados.";
        return false;
    }
    return true;
}

} // namespace Sharp::Engine::Scene
