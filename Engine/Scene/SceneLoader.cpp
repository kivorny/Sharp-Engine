#include "Engine/Scene/SceneLoader.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>
#include <unordered_map>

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
            if (node.texturePath == "-") node.texturePath.clear();
            if (node.meshPath == "-") node.meshPath.clear();
        } else if (tag == "MESHPART") {
            int partIndex = -1;
            valid = static_cast<bool>(row >> partIndex);
            if (valid) node.meshPartIndex = partIndex;
        } else if (tag == "SCRIPT") {
            valid = static_cast<bool>(row >> node.scriptPath);
            if (node.scriptPath == "-") node.scriptPath.clear();
        } else if (tag == "SKY") {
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
                    ReadFlag(row, node.skyEnableClouds) &&
                    ReadFloat(row, node.skyCloudCoverage) &&
                    ReadFloat(row, node.skyCloudSharpness) &&
                    ReadFloat(row, node.skyCloudAltitude) &&
                    ReadFloat(row, node.skyCloudScale) &&
                    ReadFloat(row, node.skyCloudSpeed) &&
                    ReadFloat(row, node.skyCloudOpacity) &&
                    ReadFlag(row, node.skyEnableStars) &&
                    ReadFloat(row, node.skyStarIntensity);
            for (float& value : node.skyZenithColor) valid = valid && ReadFloat(row, value);
            for (float& value : node.skyHorizonColor) valid = valid && ReadFloat(row, value);
            for (float& value : node.skyGroundColor) valid = valid && ReadFloat(row, value);
            if (valid && !(row >> node.skyCloudQuality)) node.skyCloudQuality = 1;
            node.skyCloudQuality = std::clamp(node.skyCloudQuality, 0, 2);

            // Cloud + cirrus parameters (Sky3D port). Optional so that scene
            // files written before the port still load.
            if (valid) {
                if (!(row >> node.skyCloudWindDirection)) node.skyCloudWindDirection = 0.0f;
                if (!(row >> node.skyCloudThickness)) node.skyCloudThickness = 1.0f;
                if (!(row >> node.skyCloudAbsorption)) node.skyCloudAbsorption = 2.0f;
                if (!(row >> node.skyCloudIntensity)) node.skyCloudIntensity = 1.0f;
                int cirrusEnabled = 1;
                if (!(row >> cirrusEnabled)) cirrusEnabled = 1;
                node.skyEnableCirrus = (cirrusEnabled != 0);
                if (!(row >> node.skyCirrusCoverage)) node.skyCirrusCoverage = 0.45f;
                if (!(row >> node.skyCirrusThickness)) node.skyCirrusThickness = 1.7f;
                if (!(row >> node.skyCirrusAbsorption)) node.skyCirrusAbsorption = 2.0f;
                if (!(row >> node.skyCirrusIntensity)) node.skyCirrusIntensity = 1.6f;
                if (!(row >> node.skyCirrusScale)) node.skyCirrusScale = 0.11f;
                if (!(row >> node.skyCirrusSpeed)) node.skyCirrusSpeed = 0.2f;
                // Campos finais do SKY do editor (tamanho do disco,
                // brilho, raios, cor do sol e força da sombra): opcionais,
                // para cenas salvas antes deles continuarem carregando.
                float skySunDiscSize = 0.045f, skySunGlare = 0.60f;
                float skyGodRaysIntensity = 0.45f;
                int godRaysEnabled = 1;
                if (!(row >> skySunDiscSize)) skySunDiscSize = 0.045f;
                if (!(row >> skySunGlare)) skySunGlare = 0.60f;
                if (!(row >> godRaysEnabled)) godRaysEnabled = 1;
                if (!(row >> skyGodRaysIntensity)) skyGodRaysIntensity = 0.45f;
                (void)skySunDiscSize; (void)skySunGlare;
                (void)godRaysEnabled; (void)skyGodRaysIntensity;
                if (!(row >> node.skySunColor[0] >> node.skySunColor[1] >> node.skySunColor[2])) {
                    node.skySunColor[0] = node.skySunColor[1] = node.skySunColor[2] = 1.0f;
                }
                if (!(row >> node.skyShadowStrength)) node.skyShadowStrength = 1.0f;
            }
            node.hasSky = true;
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
