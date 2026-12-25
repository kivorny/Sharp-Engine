#include "Functions/Editor/EditorFunctions.hpp"
#include "Functions/Editor/Tools/2D/Scene2D.hpp"
#include "Functions/Editor/Tools/3D/SceneTools.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <iostream>
#include <cctype>
#include <chrono>
#include <unordered_map>
#include <functional>
#include <algorithm>
#include <utility>
#include <unordered_set>
#include <cmath>
#include <iomanip>
#include <limits>

namespace fs = std::filesystem;

namespace Sharp::Functions {

EditorFunctions::EditorFunctions() {
    CreateDefaultScene();
}

void EditorFunctions::CreateDefaultScene() {
    m_NextNodeId = 1;
    m_RootNode = std::make_shared<SceneNode>(m_NextNodeId++, "SceneRoot", "Node2D");
    ClearSelection();

    auto sprite = std::make_shared<SceneNode>(m_NextNodeId++, "Sprite2D", "Sprite2D");
    sprite->position[0] = 0.0f;
    sprite->position[1] = 0.0f;
    sprite->position[2] = 0.0f;
    sprite->color[0] = 0.0f;
    sprite->color[1] = 0.706f;
    sprite->color[2] = 0.847f;
    sprite->color[3] = 1.0f;

    auto cena3D = EditorTools::CreateCena3DScene(m_NextNodeId);

    m_RootNode->AddChild(sprite);
    m_RootNode->AddChild(cena3D);
}

void EditorFunctions::CreateNewScene2D(const std::string& sceneName) {
    StageCurrentScene();
    m_NextNodeId = 1;
    m_RootNode = EditorTools::CreateScene2DRoot(m_NextNodeId, "Cena 2D");
    ClearSelection();

    auto sprite = std::make_shared<SceneNode>(m_NextNodeId++, "Sprite2D", "Sprite2D");
    sprite->position[0] = 0.0f;
    sprite->position[1] = 0.0f;
    sprite->position[2] = 0.0f;
    sprite->color[0] = 0.0f;
    sprite->color[1] = 0.706f;
    sprite->color[2] = 0.847f;
    sprite->color[3] = 1.0f;
    m_RootNode->AddChild(sprite);

    m_CurrentScenePath = "Scenes/" + sceneName;
    m_IsCurrentSceneUnsaved = true;
    StageFile(m_CurrentScenePath, SerializeScene());
    AddLog("[INFO] Cena 2D criada em memória: " + m_CurrentScenePath);
}

void EditorFunctions::CreateNewScene3D(const std::string& sceneName) {
    StageCurrentScene();
    m_NextNodeId = 1;
    m_RootNode = EditorTools::CreateCena3DScene(m_NextNodeId);
    ClearSelection();

    m_CurrentScenePath = "Scenes/" + sceneName;
    m_IsCurrentSceneUnsaved = true;
    StageFile(m_CurrentScenePath, SerializeScene());
    AddLog("[INFO] Cena 3D criada em memória: " + m_CurrentScenePath);
}

namespace {

// Nome de parte que é esqueleto. O .obj não tem ossos de verdade,
// mas quando o grupo/material do arquivo se chama armature, bone,
// skeleton, esqueleto, rig ou ossos, o filho aparece como
// "Esqueleto" na árvore. Esqueleto de verdade (com animação) só
// virá com um loader de formato que tenha ossos (FBX/GLTF).
bool IsSkeletonPartName(const std::string& name) {
    std::string lower;
    lower.reserve(name.size());
    for (char ch : name) {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    static const char* kSkeletonWords[] = {
        "armature", "bone", "skeleton", "esqueleto", "rig", "ossos"
    };
    for (const char* word : kSkeletonWords) {
        if (lower.find(word) != std::string::npos) return true;
    }
    return false;
}

} // namespace

std::shared_ptr<SceneNode> EditorFunctions::AddModelToScene(
    const std::string& meshPath,
    const std::vector<std::string>& partNames,
    const std::string& baseName
) {
    if (meshPath.empty() || baseName.empty()) return nullptr;

    // Cena 3D atual: a própria raiz, se for Cena3D, ou uma Cena3D
    // aninhada na cena atual (cena 2D com Cena3D dentro, 2.5D).
    auto cena = m_RootNode ? EditorTools::FindCena3DNode(m_RootNode) : nullptr;
    if (!cena) {
        // Sem nenhuma Cena3D: cria uma cena 3D nova e usa ela.
        StageCurrentScene();
        std::string candidate = "Modelo_" + baseName + ".shcn";
        unsigned int suffix = 2;
        const auto scenes = GetAvailableScenes();
        while (std::find(scenes.begin(), scenes.end(), "Scenes/" + candidate) != scenes.end()) {
            candidate = "Modelo_" + baseName + "_" + std::to_string(suffix++) + ".shcn";
        }
        CreateNewScene3D(candidate);
        cena = m_RootNode;
        if (!cena) {
            AddLog("[ERROR] Não foi possível criar a cena 3D para o modelo.");
            return nullptr;
        }
    }

    // Raiz do modelo: MeshInstance3D, exibido como "Objeto 3D" na
    // árvore. Entra na escala original do arquivo, na origem, sem
    // ajuste de altura, sem rotação e sem deslocamento.
    auto root = AddNode(cena, baseName, "MeshInstance3D");
    if (!root) {
        AddLog("[ERROR] Não foi possível adicionar o modelo à cena 3D.");
        return nullptr;
    }
    root->meshPath = meshPath;

    if (partNames.size() <= 1) {
        // Uma única parte: o raiz desenha o mesh inteiro, sem filhos.
        root->meshPartIndex = kMeshPartWhole;
        SelectNode(root->id);
        AddLog("[INFO] Modelo adicionado à cena: " + baseName);
        return root;
    }

    // Várias partes: o raiz só agrupa (não desenha geometria) e cada
    // parte vira um filho MeshInstance3D com o seu trecho do mesh.
    root->meshPartIndex = kMeshPartGroupOnly;
    std::vector<std::string> usedNames;
    for (size_t i = 0; i < partNames.size(); ++i) {
        std::string childName = partNames[i];
        if (IsSkeletonPartName(childName)) childName = "Esqueleto";
        if (childName.empty()) childName = "Parte " + std::to_string(i + 1);
        // Nomes repetidos ganham sufixo ("Esqueleto", "Esqueleto 2"...).
        std::string uniqueName = childName;
        unsigned int dup = 2;
        while (std::find(usedNames.begin(), usedNames.end(), uniqueName) != usedNames.end()) {
            uniqueName = childName + " " + std::to_string(dup++);
        }
        usedNames.push_back(uniqueName);
        auto child = AddNode(root, uniqueName, "MeshInstance3D");
        if (!child) continue;
        child->meshPath = meshPath;
        child->meshPartIndex = static_cast<int>(i);
    }
    SelectNode(root->id);
    AddLog("[INFO] Modelo adicionado à cena: " + baseName +
           " (" + std::to_string(partNames.size()) + " partes)");
    return root;
}

const std::string& EditorFunctions::GetCurrentScenePath() const noexcept {
    return m_CurrentScenePath;
}

bool EditorFunctions::IsCurrentSceneUnsaved() const noexcept {
    return m_IsCurrentSceneUnsaved;
}

bool EditorFunctions::SaveCurrentScene() {
    if (!m_IsProjectLoaded || m_ProjectPath.empty() || m_CurrentScenePath.empty() || !m_RootNode) {
        return false;
    }

    std::error_code ec;
    fs::path scenesDir = fs::path(m_ProjectPath) / "Scenes";
    fs::create_directories(scenesDir, ec);

    fs::path fullPath = fs::path(m_ProjectPath) / m_CurrentScenePath;
    std::ofstream os(fullPath, std::ios::trunc | std::ios::binary);
    if (!os.is_open()) {
        AddLog("[ERROR] Falha ao salvar cena: " + m_CurrentScenePath);
        return false;
    }
    os << SerializeScene();

    m_PendingFiles.erase(m_CurrentScenePath);
    m_IsCurrentSceneUnsaved = false;
    AddLog("[INFO] Cena salva: " + m_CurrentScenePath);
    return true;
}

void EditorFunctions::StageCurrentScene() {
    if (m_IsProjectLoaded && !m_CurrentScenePath.empty() && m_RootNode) {
        StageFile(m_CurrentScenePath, SerializeScene());
    }
}

namespace {
std::string NormalizeRelativePath(std::string path) {
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}

bool HasScnExtension(const std::string& path) {
    if (path.size() < 5) return false;
    return path.compare(path.size() - 5, 5, ".shcn") == 0;
}

bool RenameSerializedSceneRoot(std::string& content, const std::string& newName) {
    size_t lineStart = 0;
    while (lineStart < content.size()) {
        const size_t lineEnd = content.find('\n', lineStart);
        const size_t lineLength = (lineEnd == std::string::npos ? content.size() : lineEnd) - lineStart;
        const std::string line = content.substr(lineStart, lineLength);
        if (!line.empty() && line[0] != '#') {
            const bool hasCarriageReturn = line.back() == '\r';
            std::istringstream input(line);
            std::string marker;
            std::string type;
            uint32_t id = 0;
            uint32_t parentId = 0;
            if (!(input >> marker >> id >> parentId >> type) ||
                marker != "NODE" || parentId != 0) {
                return false;
            }
            std::string renamedLine =
                "NODE " + std::to_string(id) + " 0 " + type + " " + newName;
            if (hasCarriageReturn) renamedLine += '\r';
            content.replace(lineStart, lineLength, renamedLine);
            return true;
        }
        if (lineEnd == std::string::npos) break;
        lineStart = lineEnd + 1;
    }
    return false;
}

bool IsValidSceneRelativePath(const std::string& path) {
    const fs::path relativePath(path);
    return path.compare(0, 7, "Scenes/") == 0 &&
           HasScnExtension(path) &&
           relativePath.is_relative() &&
           relativePath.lexically_normal().generic_string() == path;
}
} // namespace

bool EditorFunctions::RenameScene(
    const std::string& sceneRelativePath,
    const std::string& newName,
    std::string* outError
) {
    const std::string oldPath = NormalizeRelativePath(sceneRelativePath);
    if (!IsValidSceneRelativePath(oldPath)) {
        if (outError) *outError = "Caminho de cena inválido.";
        return false;
    }

    std::string baseName = newName;
    if (HasScnExtension(baseName)) {
        baseName.resize(baseName.size() - 5);
    }
    const bool invalidName = baseName.empty() || baseName == "." || baseName == ".." ||
        baseName.find_first_not_of(" \t\r\n") == std::string::npos ||
        std::any_of(baseName.begin(), baseName.end(), [](unsigned char ch) {
            return ch < 32 || ch == '/' || ch == '\\' || ch == ':' || ch == '*' ||
                   ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|';
        });
    if (invalidName) {
        if (outError) *outError = "Use um nome válido para a cena.";
        return false;
    }

    const fs::path oldRelative(oldPath);
    const std::string newPath =
        (oldRelative.parent_path() / (baseName + ".shcn")).generic_string();
    const bool samePath = newPath == oldPath;
    const auto pendingIt = m_PendingFiles.find(oldPath);
    const bool hasPendingSource = pendingIt != m_PendingFiles.end();
    const bool isCurrentScene = oldPath == NormalizeRelativePath(m_CurrentScenePath);
    const fs::path oldFile = fs::path(m_ProjectPath) / oldRelative;
    const fs::path newFile = fs::path(m_ProjectPath) / fs::path(newPath);
    std::error_code ec;
    const bool hasDiskSource = !m_ProjectPath.empty() && fs::is_regular_file(oldFile, ec);
    if (ec) {
        if (outError) *outError = "Não foi possível verificar o arquivo da cena.";
        return false;
    }

    if (!hasPendingSource && !hasDiskSource && !isCurrentScene) {
        if (outError) *outError = "A cena não existe.";
        return false;
    }

    if (!samePath) {
        if (m_PendingFiles.find(newPath) != m_PendingFiles.end() ||
            fs::exists(newFile, ec)) {
            if (outError) *outError = "Já existe uma cena com esse nome.";
            return false;
        }
        if (ec) {
            if (outError) *outError = "Não foi possível verificar o destino da cena.";
            return false;
        }
    }

    std::string sceneContent;
    if (isCurrentScene && m_RootNode) {
        sceneContent = SerializeScene();
    } else if (hasPendingSource) {
        sceneContent = pendingIt->second;
    } else {
        std::ifstream input(oldFile, std::ios::binary);
        if (!input.is_open()) {
            if (outError) *outError = "Não foi possível abrir o arquivo da cena.";
            return false;
        }
        std::ostringstream contents;
        contents << input.rdbuf();
        sceneContent = contents.str();
    }
    if (!RenameSerializedSceneRoot(sceneContent, baseName)) {
        if (outError) *outError = "Não foi possível renomear o nó raiz da cena.";
        return false;
    }

    std::string diskContent;
    if (hasDiskSource) {
        std::ifstream input(oldFile, std::ios::binary);
        if (!input.is_open()) {
            if (outError) *outError = "Não foi possível abrir o arquivo da cena.";
            return false;
        }
        std::ostringstream contents;
        contents << input.rdbuf();
        diskContent = contents.str();
        if (!RenameSerializedSceneRoot(diskContent, baseName)) {
            if (outError) *outError = "O arquivo da cena não contém um nó raiz válido.";
            return false;
        }
    }

    if (hasDiskSource) {
        std::ofstream output(newFile, std::ios::trunc | std::ios::binary);
        if (!output.is_open()) {
            if (outError) *outError = "Não foi possível gravar o arquivo renomeado.";
            return false;
        }
        output << diskContent;
        output.close();
        if (!output) {
            if (!samePath) fs::remove(newFile, ec);
            if (outError) *outError = "Falha ao gravar o arquivo renomeado.";
            return false;
        }
        if (!samePath) {
            fs::remove(oldFile, ec);
            if (ec) {
                std::error_code cleanupError;
                fs::remove(newFile, cleanupError);
                if (outError) *outError = "Não foi possível remover o arquivo antigo da cena.";
                return false;
            }
        }
    }

    m_PendingFiles.erase(oldPath);
    if (hasPendingSource || isCurrentScene) {
        m_PendingFiles[newPath] = sceneContent;
    }
    if (isCurrentScene && m_RootNode) {
        m_RootNode->name = baseName;
        m_CurrentScenePath = newPath;
        m_IsCurrentSceneUnsaved = !FileExistsOnDisk(newPath);
        StageCurrentScene();
    }
    if (NormalizeRelativePath(m_CurrentProject.mainScene) == oldPath) {
        m_CurrentProject.mainScene = newPath;
        WriteProjectFile();
    }

    AddLog("[INFO] Cena renomeada para: " + newPath);
    return true;
}

bool EditorFunctions::DeleteScene(
    const std::string& sceneRelativePath,
    std::string* outError
) {
    const std::string path = NormalizeRelativePath(sceneRelativePath);
    if (!IsValidSceneRelativePath(path)) {
        if (outError) *outError = "Caminho de cena inválido.";
        return false;
    }

    const bool isCurrentScene = path == NormalizeRelativePath(m_CurrentScenePath);
    const bool hasPendingSource = m_PendingFiles.find(path) != m_PendingFiles.end();
    const fs::path file = fs::path(m_ProjectPath) / fs::path(path);
    std::error_code ec;
    const bool hasDiskSource = !m_ProjectPath.empty() && fs::exists(file, ec);
    if (ec) {
        if (outError) *outError = "Não foi possível verificar o arquivo da cena.";
        return false;
    }
    if (!hasPendingSource && !hasDiskSource && !isCurrentScene) {
        if (outError) *outError = "A cena não existe.";
        return false;
    }
    if (hasDiskSource && !fs::remove(file, ec)) {
        if (outError) *outError = "Não foi possível excluir o arquivo da cena.";
        return false;
    }
    if (ec) {
        if (outError) *outError = "Falha ao excluir o arquivo da cena.";
        return false;
    }

    m_PendingFiles.erase(path);
    if (isCurrentScene) {
        m_CurrentScenePath.clear();
        m_IsCurrentSceneUnsaved = false;
    }
    if (NormalizeRelativePath(m_CurrentProject.mainScene) == path) {
        m_CurrentProject.mainScene.clear();
        WriteProjectFile();
    }
    AddLog("[INFO] Cena excluída: " + path);
    return true;
}

bool EditorFunctions::SaveProjectInfo(const ProjectInfo& info) {
    m_CurrentProject.appName = info.appName;
    m_CurrentProject.packageName = info.packageName;
    m_CurrentProject.versionName = info.versionName;
    m_CurrentProject.versionCode = info.versionCode;
    m_CurrentProject.permissions = info.permissions;
    m_CurrentProject.worldStreaming = info.worldStreaming;
    m_CurrentProject.worldStreamingDebug = info.worldStreamingDebug;
    if (!info.name.empty()) m_CurrentProject.name = info.name;
    return WriteProjectFile();
}

bool EditorFunctions::WriteProjectFile() {
    if (m_ProjectPath.empty()) return false;

    fs::path pSharp = fs::path(m_ProjectPath) / "project.sharp";
    std::ofstream file(pSharp, std::ios::trunc);
    if (!file.is_open()) {
        AddLog("[ERROR] Falha ao gravar project.sharp.");
        return false;
    }
    file << m_CurrentProject.Serialize();
    file.close();
    AddLog("[INFO] project.sharp atualizado com mainScene: " + m_CurrentProject.mainScene);
    return true;
}

std::string EditorFunctions::GetMainScene() const {
    return m_CurrentProject.mainScene;
}

bool EditorFunctions::HasMainScene() const {
    return !m_CurrentProject.mainScene.empty();
}

void EditorFunctions::SetMainScene(const std::string& sceneRelativePath) {
    m_CurrentProject.mainScene = NormalizeRelativePath(sceneRelativePath);
    WriteProjectFile();
}

std::vector<std::string> EditorFunctions::GetAvailableScenes() const {
    std::vector<std::string> scenes;
    std::vector<std::string> seen;

    auto addScene = [&scenes, &seen](const std::string& relativePath) {
        std::string normalized = NormalizeRelativePath(relativePath);
        if (!HasScnExtension(normalized)) return;
        if (std::find(seen.begin(), seen.end(), normalized) != seen.end()) return;
        seen.push_back(normalized);
        scenes.push_back(std::move(normalized));
    };

    if (!m_ProjectPath.empty()) {
        std::error_code ec;
        fs::path scenesDir = fs::path(m_ProjectPath) / "Scenes";
        if (fs::exists(scenesDir, ec) && fs::is_directory(scenesDir, ec)) {
            for (const auto& entry : fs::directory_iterator(scenesDir, ec)) {
                if (!entry.is_regular_file(ec)) continue;
                if (entry.path().extension() != ".shcn") continue;
                std::string rel = fs::relative(entry.path(), m_ProjectPath, ec).generic_string();
                addScene(rel);
            }
        }
    }

    // Ensure the scene currently open in memory can also be selected, even
    // when it has not been written to disk yet.
    if (!m_CurrentScenePath.empty()) {
        addScene(m_CurrentScenePath);
    }
    for (const auto& pendingFile : m_PendingFiles) {
        addScene(pendingFile.first);
    }

    std::sort(scenes.begin(), scenes.end());
    return scenes;
}

bool EditorFunctions::LoadScene(const std::string& sceneRelativePath) {
    std::string normalized = NormalizeRelativePath(sceneRelativePath);
    const fs::path relativePath(normalized);
    if (normalized.compare(0, 7, "Scenes/") != 0 || !HasScnExtension(normalized) ||
        !relativePath.is_relative() || relativePath.lexically_normal().generic_string() != normalized) {
        AddLog("[ERROR] Caminho de cena inválido: " + normalized);
        return false;
    }
    if (normalized == m_CurrentScenePath) return true;

    StageCurrentScene();
    const auto pending = m_PendingFiles.find(normalized);
    bool loaded = false;
    if (pending != m_PendingFiles.end()) {
        std::istringstream input(pending->second);
        loaded = LoadSceneFromStream(input);
    } else if (!m_ProjectPath.empty()) {
        loaded = LoadSceneFromFile((fs::path(m_ProjectPath) / normalized).string());
    }

    if (!loaded) {
        AddLog("[ERROR] Não foi possível carregar a cena: " + normalized);
        return false;
    }

    m_CurrentScenePath = normalized;
    m_IsCurrentSceneUnsaved = pending != m_PendingFiles.end();
    return true;
}

namespace {
// Caminhos com espaco/% quebrariam os registros VISUAL/SCRIPT
// (campos separados por espaco): grava %25/%20 e decodifica na
// leitura. Cenas antigas sem % continuam iguais.
std::string EncodeScenePath(const std::string& path) {
    std::string out;
    for (char c : path) {
        if (c == '%') out += "%25";
        else if (c == ' ') out += "%20";
        else out += c;
    }
    return out;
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
void SerializeNode(std::ostream& os, const std::shared_ptr<SceneNode>& node, uint32_t parentId) {
    if (!node) return;
    os << "NODE " << node->id << " " << parentId << " " << node->type << " " << node->name << "\n";
    os << "TRANSFORM "
       << node->position[0] << " " << node->position[1] << " " << node->position[2] << " "
       << node->rotation[0] << " " << node->rotation[1] << " " << node->rotation[2] << " "
       << node->scale[0] << " " << node->scale[1] << " " << node->scale[2] << "\n";
    os << "PROPERTIES "
       << (node->visible ? 1 : 0) << " "
       << (node->hasCollision ? 1 : 0) << " "
       << (node->isRigidBody ? 1 : 0) << " "
       << node->color[0] << " " << node->color[1] << " " << node->color[2] << " " << node->color[3] << "\n";
    os << "PHYSICS "
       << static_cast<int>(node->bodyType) << " "
       << node->mass << " "
       << node->friction << " "
       << node->bounce << " "
       << node->collisionShape << "\n";
    os << "VISUAL "
       << (node->texturePath.empty() ? "-" : EncodeScenePath(node->texturePath)) << " "
       << (node->meshPath.empty() ? "-" : EncodeScenePath(node->meshPath)) << "\n";
    // Só grava quando não é o padrão (-1 = mesh inteiro): cenas
    // antigas continuam iguais e continuam carregando.
    if (node->meshPartIndex != kMeshPartWhole) {
        os << "MESHPART " << node->meshPartIndex << "\n";
    }
    os << "SCRIPT " << (node->scriptPath.empty() ? "-" : EncodeScenePath(node->scriptPath)) << "\n";
    if (node->type == EditorTools::kWater3DType) {
        os << "WATER "
           << node->waterColor[0] << " " << node->waterColor[1] << " "
           << node->waterColor[2] << " " << node->waterColor[3] << " "
           << node->waterWaveSpeed << " " << node->waterWaveHeight << " "
           << node->waterWidth << " " << node->waterLength << " "
           << node->waterShallowColor[0] << " " << node->waterShallowColor[1] << " "
           << node->waterShallowColor[2] << " " << node->waterShallowColor[3] << " "
           << node->waterDeepColor[0] << " " << node->waterDeepColor[1] << " "
           << node->waterDeepColor[2] << " " << node->waterDeepColor[3] << " "
           << node->waterWaveScale << " " << node->waterChoppiness << " "
           << node->waterSpecularIntensity << " "
           << node->waterFlow[0] << " " << node->waterFlow[1] << " "
           << node->waterFlow[2] << " " << node->waterFoamIntensity << " "
           << node->waterDensity << " " << node->waterFxQuality << " "
           << (node->waterRays ? 1 : 0) << " " << (node->waterCaustics ? 1 : 0) << "\n";
    }
    if (node->type == "Animacao") {
        os << "ANIMACAO "
           << node->animDuration << " "
           << (node->animLoop ? 1 : 0) << " "
           << (node->animAutoplay ? 1 : 0) << "\n";
        for (const auto& key : node->animKeyframes) {
            os << "KEYFRAME " << key.time
               << " " << key.position[0] << " " << key.position[1] << " " << key.position[2]
               << " " << key.rotation[0] << " " << key.rotation[1] << " " << key.rotation[2]
               << " " << key.scale[0] << " " << key.scale[1] << " " << key.scale[2]
               << "\n";
        }
    }
    if (node->type == "Light3D") {
        os << "LIGHT "
           << node->lightType << " "
           << node->lightIntensity << " "
           << node->lightColor[0] << " " << node->lightColor[1] << " " << node->lightColor[2] << " "
           << node->lightRange << " "
           << node->lightConeAngle << "\n";
    }
    if (node->hasSkySettings || node->type == EditorTools::kSky3DType) {
        os << "SKY2 "
           << (node->skyEnabled ? 1 : 0) << " "
           << node->skySunDirection[0] << " " << node->skySunDirection[1] << " " << node->skySunDirection[2] << " "
           << node->skyTurbidity << " " << node->skyRayleigh << " " << node->skyMie << " " << node->skyMieDirectionalG << " "
           << node->skyExposure << " " << node->skySunIntensity << " " << node->skySunDiscIntensity << " " << node->skyAmbientIntensity << " "
           << (node->skyEnableSunDisc ? 1 : 0) << " "
           << (node->skyEnableStars ? 1 : 0) << " " << node->skyStarIntensity << " "
           << node->skyZenithColor[0] << " " << node->skyZenithColor[1] << " " << node->skyZenithColor[2] << " " << node->skyZenithColor[3] << " "
           << node->skyHorizonColor[0] << " " << node->skyHorizonColor[1] << " " << node->skyHorizonColor[2] << " " << node->skyHorizonColor[3] << " "
           << node->skyGroundColor[0] << " " << node->skyGroundColor[1] << " " << node->skyGroundColor[2] << " " << node->skyGroundColor[3] << " "
           << node->skySunDiscSize << " " << node->skySunGlare << " "
           << (node->skyEnableGodRays ? 1 : 0) << " " << node->skyGodRaysIntensity << " "
           << node->skySunColor[0] << " " << node->skySunColor[1] << " " << node->skySunColor[2] << " "
           << node->skyShadowStrength << " "
           << "\n";
    }

    for (const auto& child : node->children) {
        SerializeNode(os, child, node->id);
    }
}
} // namespace

std::string EditorFunctions::SerializeScene() const {
    std::ostringstream os;
    // 6 digitos (padrao) perdiam precisao de posicao/cor a cada
    // salvar/carregar; max_digits10 faz round-trip exato de float.
    os << std::setprecision(std::numeric_limits<float>::max_digits10);
    os << "# SHARP SCENE FILE\n";
    SerializeNode(os, m_RootNode, 0);
    return os.str();
}

bool EditorFunctions::SaveSceneToFile(const std::string& filePath) const {
    if (!m_RootNode) return false;
    std::ofstream os(filePath, std::ios::trunc);
    if (!os.is_open()) return false;

    os << SerializeScene();
    return true;
}

bool EditorFunctions::IsSceneModified() const {
    if (!m_IsProjectLoaded || m_ProjectPath.empty() || !m_RootNode) return false;
    fs::path sceneFile = fs::path(m_ProjectPath) / "scene.sharp";
    std::ifstream is(sceneFile, std::ios::binary);
    if (!is.is_open()) return true; // scene never saved -> new file
    std::stringstream ss;
    ss << is.rdbuf();
    return ss.str() != SerializeScene();
}

bool EditorFunctions::FileExistsOnDisk(const std::string& relativePath) const {
    if (m_ProjectPath.empty()) return false;
    std::error_code ec;
    return fs::exists(fs::path(m_ProjectPath) / relativePath, ec);
}

void EditorFunctions::StageFile(const std::string& relativePath, const std::string& content) {
    if (relativePath.empty() || m_ProjectPath.empty()) return;
    std::ifstream is(fs::path(m_ProjectPath) / relativePath, std::ios::binary);
    if (is.is_open()) {
        std::stringstream ss;
        ss << is.rdbuf();
        if (ss.str() == content) {
            // Same as what is already saved on disk: nothing pending
            m_PendingFiles.erase(relativePath);
            return;
        }
    }
    m_PendingFiles[relativePath] = content;
}

bool EditorFunctions::HasUnsavedChanges() const {
    if (!m_IsProjectLoaded) return false;
    return !m_PendingFiles.empty() || IsSceneModified();
}

std::vector<std::string> EditorFunctions::GetNewUnsavedFiles() const {
    std::vector<std::string> out;
    if (!m_IsProjectLoaded) return out;
    for (const auto& [path, _] : m_PendingFiles) {
        if (!FileExistsOnDisk(path)) out.push_back(path);
    }
    std::error_code ec;
    if (!fs::exists(fs::path(m_ProjectPath) / "scene.sharp", ec) && m_RootNode) {
        out.push_back("scene.sharp");
    }
    return out;
}

std::vector<std::string> EditorFunctions::GetModifiedUnsavedFiles() const {
    std::vector<std::string> out;
    if (!m_IsProjectLoaded) return out;
    for (const auto& [path, _] : m_PendingFiles) {
        if (FileExistsOnDisk(path)) out.push_back(path);
    }
    std::error_code ec;
    if (fs::exists(fs::path(m_ProjectPath) / "scene.sharp", ec) && IsSceneModified()) {
        out.push_back("scene.sharp");
    }
    return out;
}

void EditorFunctions::DiscardUnsavedChanges() {
    m_PendingFiles.clear();
}

bool EditorFunctions::WritePendingFiles() {
    bool ok = true;
    for (const auto& [rel, content] : m_PendingFiles) {
        std::error_code ec;
        fs::path fullPath = fs::path(m_ProjectPath) / rel;
        if (fullPath.has_parent_path()) {
            fs::create_directories(fullPath.parent_path(), ec);
        }
        std::ofstream os(fullPath, std::ios::trunc | std::ios::binary);
        if (!os.is_open()) {
            AddLog("[ERROR] Falha ao salvar arquivo: " + rel);
            ok = false;
            continue;
        }
        os << content;
        AddLog("[INFO] Arquivo salvo: " + rel);
    }
    if (ok) m_PendingFiles.clear();
    return ok;
}

bool EditorFunctions::LoadSceneFromFile(const std::string& filePath) {
    std::ifstream is(filePath);
    if (!is.is_open()) return false;
    return LoadSceneFromStream(is);
}

bool EditorFunctions::LoadSceneFromStream(std::istream& is) {
    std::string line;
        struct NodeData {
        uint32_t id = 0;
        uint32_t parentId = 0;
        std::string type;
        std::string name;
        float pos[3]{0, 0, 0};
        float rot[3]{0, 0, 0};
        float scl[3]{1, 1, 1};
        bool visible = true;
        bool hasCollision = false;
        bool isRigidBody = false;
        float col[4]{1, 1, 1, 1};
        PhysicsBodyType bodyType = PhysicsBodyType::Dynamic;
        float mass = 1.0f;
        float friction = 0.5f;
        float bounce = 0.0f;
        int collisionShape = 0;
        std::string texturePath;
        std::string meshPath;
        int meshPartIndex = -1;  // -1 = mesh inteiro (padrão)
        std::string script;
        bool hasSky = false;
        bool skyEnabled = true;
        float skySunDirection[3]{0.42f, 0.66f, 0.36f};
        float skyTurbidity = 2.4f, skyRayleigh = 1.8f, skyMie = 0.0045f, skyMieDirectionalG = 0.82f;
        float skyExposure = 0.70f, skySunIntensity = 4.5f, skySunDiscIntensity = 4.0f, skyAmbientIntensity = 0.12f;
        float skySunDiscSize = 0.045f, skySunGlare = 0.60f, skyGodRaysIntensity = 0.45f;
        float skySunColor[3]{1.0f, 1.0f, 1.0f};
        float skyShadowStrength = 1.0f;
        bool skyEnableGodRays = true;
        bool skyEnableSunDisc = true, skyEnableStars = true;
        float skyStarIntensity = 0.0f;
        float skyZenithColor[4]{0.06f, 0.22f, 0.72f, 1.0f};
        float skyHorizonColor[4]{0.66f, 0.80f, 0.94f, 1.0f};
        float skyGroundColor[4]{0.36f, 0.43f, 0.52f, 0.55f};
        float waterColor[4]{0.10f, 0.58f, 0.62f, 0.50f};
        float waterShallowColor[4]{0.14f, 0.77f, 0.73f, 0.38f};
        float waterDeepColor[4]{0.015f, 0.09f, 0.24f, 0.78f};
        float waterWaveSpeed = 1.2f;
        float waterWaveHeight = 0.24f;
        float waterWaveScale = 1.35f;
        float waterChoppiness = 0.48f;
        float waterSpecularIntensity = 2.4f;
        float waterFlow[3]{0.0f, 0.0f, 0.0f};
        float waterFoamIntensity = 1.0f;
        float waterDensity = 1.0f;
        int waterFxQuality = 2;  // 0 desligado, 1 baixa, 2 media, 3 alta
        bool waterRays = true;
        bool waterCaustics = true;
        float waterWidth = 20.0f;
        float waterLength = 20.0f;
        int lightType = 1;
        float lightIntensity = 2.0f;
        float lightColor[3]{1.0f, 0.85f, 0.65f};
        float lightRange = 8.0f;
        float lightConeAngle = 45.0f;
        float animDuration = 5.0f;
        bool animLoop = true;
        bool animAutoplay = false;
        std::vector<AnimKeyframe> animKeyframes;
    };

    std::vector<NodeData> rawNodes;
    uint32_t maxId = 0;

    while (std::getline(is, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::istringstream iss(line);
        std::string tag;
        iss >> tag;
        if (tag == "NODE") {
            NodeData nd;
            iss >> nd.id >> nd.parentId >> nd.type;
            std::string remName;
            std::getline(iss, remName);
            size_t first = remName.find_first_not_of(" \t");
            if (first != std::string::npos) {
                nd.name = remName.substr(first);
            } else {
                nd.name = nd.type;
            }
            if (nd.id > maxId) maxId = nd.id;
            rawNodes.push_back(nd);
        } else if (tag == "TRANSFORM" && !rawNodes.empty()) {
            auto& nd = rawNodes.back();
            iss >> nd.pos[0] >> nd.pos[1] >> nd.pos[2]
                >> nd.rot[0] >> nd.rot[1] >> nd.rot[2]
                >> nd.scl[0] >> nd.scl[1] >> nd.scl[2];
        } else if (tag == "PROPERTIES" && !rawNodes.empty()) {
            auto& nd = rawNodes.back();
            int vis = 1, col = 0, rb = 0;
            iss >> vis >> col >> rb
                >> nd.col[0] >> nd.col[1] >> nd.col[2] >> nd.col[3];
            nd.visible = (vis != 0);
            nd.hasCollision = (col != 0);
            nd.isRigidBody = (rb != 0);
        } else if (tag == "PHYSICS" && !rawNodes.empty()) {
            auto& nd = rawNodes.back();
            int bt = 1;
            iss >> bt >> nd.mass >> nd.friction >> nd.bounce >> nd.collisionShape;
            nd.bodyType = static_cast<PhysicsBodyType>(bt);
        } else if (tag == "VISUAL" && !rawNodes.empty()) {
            auto& nd = rawNodes.back();
            std::string tex, mesh;
            iss >> tex >> mesh;
            if (tex != "-") nd.texturePath = DecodeScenePath(tex);
            if (mesh != "-") nd.meshPath = DecodeScenePath(mesh);
        } else if (tag == "MESHPART" && !rawNodes.empty()) {
            auto& nd = rawNodes.back();
            if (!(iss >> nd.meshPartIndex)) nd.meshPartIndex = -1;
        } else if (tag == "SCRIPT" && !rawNodes.empty()) {
            auto& nd = rawNodes.back();
            std::string sc;
            iss >> sc;
            if (sc != "-") {
                nd.script = DecodeScenePath(sc);
            }
        } else if (tag == "SKY2" && !rawNodes.empty()) {
            auto& nd = rawNodes.back();
            int en = 1, sunDisc = 1, stars = 1, godRays = 1;
            iss >> en
                >> nd.skySunDirection[0] >> nd.skySunDirection[1] >> nd.skySunDirection[2]
                >> nd.skyTurbidity >> nd.skyRayleigh >> nd.skyMie >> nd.skyMieDirectionalG
                >> nd.skyExposure >> nd.skySunIntensity >> nd.skySunDiscIntensity
                >> nd.skyAmbientIntensity >> sunDisc >> stars >> nd.skyStarIntensity
                >> nd.skyZenithColor[0] >> nd.skyZenithColor[1]
                >> nd.skyZenithColor[2] >> nd.skyZenithColor[3]
                >> nd.skyHorizonColor[0] >> nd.skyHorizonColor[1]
                >> nd.skyHorizonColor[2] >> nd.skyHorizonColor[3]
                >> nd.skyGroundColor[0] >> nd.skyGroundColor[1]
                >> nd.skyGroundColor[2] >> nd.skyGroundColor[3]
                >> nd.skySunDiscSize >> nd.skySunGlare >> godRays
                >> nd.skyGodRaysIntensity
                >> nd.skySunColor[0] >> nd.skySunColor[1] >> nd.skySunColor[2]
                >> nd.skyShadowStrength;
            // Campos legados no fim do SKY2 (cenas antigas): le e ignora.
            {
                int legacyFlag = 0;
                float legacyValue = 0.0f;
                int legacyInt = 0;
                if (iss >> legacyFlag) {
                    for (int i = 0; i < 6; ++i) iss >> legacyValue;
                    iss >> legacyInt;
                }
            }
            nd.hasSky = true;
            nd.skyEnabled = (en != 0);
            nd.skyEnableSunDisc = (sunDisc != 0);
            nd.skyEnableStars = (stars != 0);
            nd.skyEnableGodRays = (godRays != 0);
        } else if (tag == "SKY" && !rawNodes.empty()) {
            auto& nd = rawNodes.back();
            int en = 1, sunDisc = 1, unusedFlag = 1, stars = 1;
            float unusedLegacyValues[6]{};
            iss >> en
                >> nd.skySunDirection[0] >> nd.skySunDirection[1] >> nd.skySunDirection[2]
                >> nd.skyTurbidity >> nd.skyRayleigh >> nd.skyMie >> nd.skyMieDirectionalG
                >> nd.skyExposure >> nd.skySunIntensity >> nd.skySunDiscIntensity >> nd.skyAmbientIntensity
                >> sunDisc >> unusedFlag
                >> unusedLegacyValues[0] >> unusedLegacyValues[1] >> unusedLegacyValues[2]
                >> unusedLegacyValues[3] >> unusedLegacyValues[4] >> unusedLegacyValues[5]
                >> stars >> nd.skyStarIntensity
                >> nd.skyZenithColor[0] >> nd.skyZenithColor[1] >> nd.skyZenithColor[2] >> nd.skyZenithColor[3]
                >> nd.skyHorizonColor[0] >> nd.skyHorizonColor[1] >> nd.skyHorizonColor[2] >> nd.skyHorizonColor[3]
                >> nd.skyGroundColor[0] >> nd.skyGroundColor[1] >> nd.skyGroundColor[2] >> nd.skyGroundColor[3];
            int unusedQuality = 1;
            iss >> unusedQuality;
            float unusedTail[4]{};
            int unusedLegacyFlag = 1;
            iss >> unusedTail[0] >> unusedTail[1] >> unusedTail[2] >> unusedTail[3]
                >> unusedLegacyFlag;
            float unusedLegacyTail[6]{};
            iss >> unusedLegacyTail[0] >> unusedLegacyTail[1]
                >> unusedLegacyTail[2] >> unusedLegacyTail[3]
                >> unusedLegacyTail[4] >> unusedLegacyTail[5];
            if (!(iss >> nd.skySunDiscSize)) nd.skySunDiscSize = 0.045f;
            if (!(iss >> nd.skySunGlare)) nd.skySunGlare = 0.60f;
            int godRaysEnabled = 1;
            if (!(iss >> godRaysEnabled)) godRaysEnabled = 1;
            nd.skyEnableGodRays = (godRaysEnabled != 0);
            if (!(iss >> nd.skyGodRaysIntensity)) nd.skyGodRaysIntensity = 0.45f;
            if (!(iss >> nd.skySunColor[0] >> nd.skySunColor[1] >> nd.skySunColor[2])) {
                nd.skySunColor[0] = nd.skySunColor[1] = nd.skySunColor[2] = 1.0f;
            }
            if (!(iss >> nd.skyShadowStrength)) nd.skyShadowStrength = 1.0f;
            nd.hasSky = true;
            nd.skyEnabled = (en != 0);
            nd.skyEnableSunDisc = (sunDisc != 0);
            nd.skyEnableStars = (stars != 0);
        } else if (tag == "WATER" && !rawNodes.empty()) {
            auto& nd = rawNodes.back();
            iss >> nd.waterColor[0] >> nd.waterColor[1]
                >> nd.waterColor[2] >> nd.waterColor[3]
                >> nd.waterWaveSpeed >> nd.waterWaveHeight
                >> nd.waterWidth >> nd.waterLength;
            if (!(iss >> nd.waterShallowColor[0] >> nd.waterShallowColor[1]
                      >> nd.waterShallowColor[2] >> nd.waterShallowColor[3]
                      >> nd.waterDeepColor[0] >> nd.waterDeepColor[1]
                      >> nd.waterDeepColor[2] >> nd.waterDeepColor[3]
                      >> nd.waterWaveScale >> nd.waterChoppiness
                      >> nd.waterSpecularIntensity)) {
                nd.waterShallowColor[0] = nd.waterColor[0];
                nd.waterShallowColor[1] = nd.waterColor[1];
                nd.waterShallowColor[2] = nd.waterColor[2];
                nd.waterShallowColor[3] = nd.waterColor[3];
                nd.waterDeepColor[0] = nd.waterColor[0] * 0.18f;
                nd.waterDeepColor[1] = nd.waterColor[1] * 0.36f;
                nd.waterDeepColor[2] = nd.waterColor[2] * 0.72f;
                nd.waterDeepColor[3] = nd.waterColor[3];
            } else {
                if (!(iss >> nd.waterFlow[0] >> nd.waterFlow[1] >> nd.waterFlow[2]
                          >> nd.waterFoamIntensity >> nd.waterDensity)) {
                    nd.waterFlow[0] = 0.0f;
                    nd.waterFlow[1] = 0.0f;
                    nd.waterFlow[2] = 0.0f;
                    nd.waterFoamIntensity = 1.0f;
                    nd.waterDensity = 1.0f;
                } else {
                    // Efeitos subaquaticos (opcional: cenas antigas nao tem).
                    int rays = 1, caustics = 1;
                    if (iss >> nd.waterFxQuality >> rays >> caustics) {
                        nd.waterFxQuality = std::clamp(nd.waterFxQuality, 0, 3);
                        nd.waterRays = rays != 0;
                        nd.waterCaustics = caustics != 0;
                    }
                }
            }
        } else if (tag == "ANIMACAO" && !rawNodes.empty()) {
            auto& nd = rawNodes.back();
            int loop = 1, autoplay = 0;
            if (iss >> nd.animDuration >> loop >> autoplay) {
                nd.animLoop = (loop != 0);
                nd.animAutoplay = (autoplay != 0);
            }
        } else if (tag == "KEYFRAME" && !rawNodes.empty()) {
            auto& nd = rawNodes.back();
            AnimKeyframe key;
            if (iss >> key.time
                    >> key.position[0] >> key.position[1] >> key.position[2]
                    >> key.rotation[0] >> key.rotation[1] >> key.rotation[2]
                    >> key.scale[0] >> key.scale[1] >> key.scale[2]) {
                nd.animKeyframes.push_back(key);
            }
        } else if (tag == "LIGHT" && !rawNodes.empty()) {
            auto& nd = rawNodes.back();
            if (!(iss >> nd.lightType >> nd.lightIntensity
                      >> nd.lightColor[0] >> nd.lightColor[1] >> nd.lightColor[2]
                      >> nd.lightRange >> nd.lightConeAngle)) {
                nd.lightType = 1;
                nd.lightIntensity = 2.0f;
                nd.lightColor[0] = 1.0f; nd.lightColor[1] = 0.85f; nd.lightColor[2] = 0.65f;
                nd.lightRange = 8.0f;
                nd.lightConeAngle = 45.0f;
            }
        }
    }

    if (rawNodes.empty()) return false;

    std::unordered_set<uint32_t> removedNodeIds;
    bool removedAnyNode = true;
    while (removedAnyNode) {
        removedAnyNode = false;
        for (const auto& node : rawNodes) {
            if (node.type == "CloudVolume3D" || node.type == "Clouds3D" ||
                removedNodeIds.count(node.parentId) != 0) {
                removedAnyNode |= removedNodeIds.insert(node.id).second;
            }
        }
    }
    if (!removedNodeIds.empty()) {
        rawNodes.erase(
            std::remove_if(rawNodes.begin(), rawNodes.end(),
                           [&removedNodeIds](const NodeData& node) {
                               return removedNodeIds.count(node.id) != 0;
                           }),
            rawNodes.end());
    }

    // Validacao igual a do SceneLoader: id duplicado, pai
    // inexistente, ciclo/desconectado e numero nao-finito
    // derrubavam o editor (recursao infinita em FindById/
    // SerializeNode, NaN contaminando fisica/render).
    {
        std::unordered_set<uint32_t> ids;
        int rootCount = 0;
        for (const auto& nd : rawNodes) {
            if (nd.id == 0 || !ids.insert(nd.id).second) return false;
            if (nd.parentId == 0) ++rootCount;
            const float nums[] = {nd.pos[0], nd.pos[1], nd.pos[2],
                nd.rot[0], nd.rot[1], nd.rot[2], nd.scl[0], nd.scl[1], nd.scl[2],
                nd.mass, nd.friction, nd.bounce, nd.animDuration,
                nd.waterWidth, nd.waterLength, nd.lightIntensity, nd.lightRange};
            for (float v : nums) if (!std::isfinite(v)) return false;
        }
        if (rootCount != 1) return false;
        std::unordered_map<uint32_t, uint32_t> parentOf;
        for (const auto& nd : rawNodes) {
            if (nd.parentId != 0 && !ids.count(nd.parentId)) return false;
            parentOf[nd.id] = nd.parentId;
        }
        for (const auto& nd : rawNodes) {
            std::unordered_set<uint32_t> seen;
            uint32_t cur = nd.id;
            while (cur != 0) {
                if (!seen.insert(cur).second) return false; // ciclo
                cur = parentOf[cur];
            }
        }
    }

    std::unordered_map<uint32_t, std::shared_ptr<SceneNode>> nodeMap;
    std::shared_ptr<SceneNode> newRoot = nullptr;

    for (const auto& nd : rawNodes) {
        auto node = std::make_shared<SceneNode>(nd.id, nd.name, nd.type);
        node->position[0] = nd.pos[0]; node->position[1] = nd.pos[1]; node->position[2] = nd.pos[2];
        node->rotation[0] = nd.rot[0]; node->rotation[1] = nd.rot[1]; node->rotation[2] = nd.rot[2];
        node->scale[0] = nd.scl[0]; node->scale[1] = nd.scl[1]; node->scale[2] = nd.scl[2];
        node->visible = nd.visible;
        node->hasCollision = nd.hasCollision;
        node->isRigidBody = nd.isRigidBody;
        node->color[0] = nd.col[0]; node->color[1] = nd.col[1]; node->color[2] = nd.col[2]; node->color[3] = nd.col[3];
        node->bodyType = static_cast<PhysicsBodyType>(std::clamp(static_cast<int>(nd.bodyType), 0, 2));
        node->mass = nd.mass;
        node->friction = nd.friction;
        node->bounce = nd.bounce;
        node->collisionShape = nd.collisionShape;
        node->texturePath = nd.texturePath;
        node->meshPath = nd.meshPath;
        node->meshPartIndex = nd.meshPartIndex;
        node->scriptPath = nd.script;
        for (int i = 0; i < 4; ++i) node->waterColor[i] = nd.waterColor[i];
        for (int i = 0; i < 4; ++i) {
            node->waterShallowColor[i] = nd.waterShallowColor[i];
            node->waterDeepColor[i] = nd.waterDeepColor[i];
        }
        node->waterWaveSpeed = nd.waterWaveSpeed;
        node->waterWaveHeight = nd.waterWaveHeight;
        node->waterWaveScale = nd.waterWaveScale;
        node->waterChoppiness = nd.waterChoppiness;
        node->waterSpecularIntensity = nd.waterSpecularIntensity;
        for (int i = 0; i < 3; ++i) node->waterFlow[i] = nd.waterFlow[i];
        node->waterFoamIntensity = nd.waterFoamIntensity;
        node->waterDensity = nd.waterDensity;
        node->waterFxQuality = nd.waterFxQuality;
        node->waterRays = nd.waterRays;
        node->waterCaustics = nd.waterCaustics;
        node->waterWidth = nd.waterWidth;
        node->waterLength = nd.waterLength;
        node->lightType = std::clamp(nd.lightType, 0, 1);
        node->lightIntensity = nd.lightIntensity;
        for (int i = 0; i < 3; ++i) node->lightColor[i] = nd.lightColor[i];
        node->lightRange = nd.lightRange;
        node->lightConeAngle = nd.lightConeAngle;
        node->animDuration = nd.animDuration;
        node->animLoop = nd.animLoop;
        node->animAutoplay = nd.animAutoplay;
        node->animKeyframes = nd.animKeyframes;
        std::sort(node->animKeyframes.begin(), node->animKeyframes.end(),
                  [](const AnimKeyframe& a, const AnimKeyframe& b) {
                      return a.time < b.time;
                  });
        if (nd.hasSky) {
            node->hasSkySettings = true;
            node->skyEnabled = nd.skyEnabled;
            for (int i = 0; i < 3; ++i) node->skySunDirection[i] = nd.skySunDirection[i];
            node->skyTurbidity = nd.skyTurbidity;
            node->skyRayleigh = nd.skyRayleigh;
            node->skyMie = nd.skyMie;
            node->skyMieDirectionalG = nd.skyMieDirectionalG;
            node->skyExposure = nd.skyExposure;
            node->skySunIntensity = nd.skySunIntensity;
            for (int i = 0; i < 3; ++i) node->skySunColor[i] = nd.skySunColor[i];
            node->skyShadowStrength = nd.skyShadowStrength;
            node->skySunDiscIntensity = nd.skySunDiscIntensity;
            node->skySunDiscSize = nd.skySunDiscSize;
            node->skySunGlare = nd.skySunGlare;
            node->skyEnableGodRays = nd.skyEnableGodRays;
            node->skyGodRaysIntensity = nd.skyGodRaysIntensity;
            node->skyAmbientIntensity = nd.skyAmbientIntensity;
            node->skyEnableSunDisc = nd.skyEnableSunDisc;
            node->skyEnableStars = nd.skyEnableStars;
            node->skyStarIntensity = nd.skyStarIntensity;
            for (int i = 0; i < 4; ++i) {
                node->skyZenithColor[i] = nd.skyZenithColor[i];
                node->skyHorizonColor[i] = nd.skyHorizonColor[i];
                node->skyGroundColor[i] = nd.skyGroundColor[i];
            }
        } else if (nd.type == EditorTools::kSky3DType) {
            EditorTools::ApplySkySettingsToNode(*node, EditorTools::DefaultSkySettings());
        }

        nodeMap[nd.id] = node;
        if (nd.parentId == 0 && !newRoot) {
            newRoot = node;
        }
    }

    for (const auto& nd : rawNodes) {
        if (nd.parentId != 0) {
            auto pIt = nodeMap.find(nd.parentId);
            auto cIt = nodeMap.find(nd.id);
            if (pIt != nodeMap.end() && cIt != nodeMap.end()) {
                pIt->second->AddChild(cIt->second);
            }
        }
    }

    if (!newRoot) return false;

    m_RootNode = newRoot;
    m_NextNodeId = maxId + 1;
    ClearSelection();

    // Ensure a Cena3D has a sky3D child so sky is configurable from nodes
    if (auto cena = EditorTools::FindCena3DNode(m_RootNode)) {
        EditorTools::EnsureSky3DChild(cena, m_NextNodeId);
    }

    return true;
}

bool EditorFunctions::LoadProject(const std::string& projectPath) {
    m_CurrentScenePath.clear();
    m_IsCurrentSceneUnsaved = false;
    std::error_code ec;
    fs::path targetPath(projectPath);

    if (fs::is_directory(targetPath, ec)) {
        targetPath = targetPath / "project.sharp";
    }

    if (!fs::exists(targetPath, ec)) {
        AddLog("[ERROR] project.sharp not found at: " + targetPath.string());
        return false;
    }

    std::ifstream file(targetPath);
    if (!file.is_open()) {
        AddLog("[ERROR] Failed to open project.sharp at: " + targetPath.string());
        return false;
    }

    m_CurrentProject = ProjectInfo::Deserialize(file);
    file.close();

    m_ProjectPath = targetPath.parent_path().string();
    if (m_CurrentProject.name.empty()) {
        m_CurrentProject.name = targetPath.parent_path().filename().string();
    }
    m_CurrentProject.path = m_ProjectPath;
    m_IsProjectLoaded = true;

    // .nomedia: garante em projetos antigos tambem (idempotente).
    {
        std::error_code nomediaEc;
        const fs::path nomediaPath = fs::path(m_ProjectPath) / ".nomedia";
        if (!fs::exists(nomediaPath, nomediaEc)) {
            std::ofstream nomedia(nomediaPath, std::ios::binary | std::ios::trunc);
        }
    }

    // Check if scene.sharp exists
    fs::path sceneFile = fs::path(m_ProjectPath) / "scene.sharp";
    if (fs::exists(sceneFile, ec)) {
        if (LoadSceneFromFile(sceneFile.string())) {
            AddLog("[INFO] Cena carregada de scene.sharp.");
        } else {
            CreateDefaultScene();
            SaveSceneToFile(sceneFile.string());
            AddLog("[WARN] scene.sharp inválido. Cena padrão criada.");
        }
    } else {
        CreateDefaultScene();
        SaveSceneToFile(sceneFile.string());
        AddLog("[INFO] scene.sharp criado com nós padrão.");
    }

    m_PlayState = EditorPlayState::Stopped;

    AddLog("[INFO] Projeto '" + m_CurrentProject.name + "' carregado com sucesso.");
    AddLog("[INFO] Caminho: " + m_ProjectPath);
    AddLog("[INFO] Renderizador 2D/3D pronto.");

    return true;
}

void EditorFunctions::CloseProject() {
    m_PendingFiles.clear();
    m_IsProjectLoaded = false;
    m_ProjectPath.clear();
    m_CurrentProject = ProjectInfo{};
    m_PlayState = EditorPlayState::Stopped;
    m_SelectedNode.reset();
    m_SelectedNodeId = 0;
    m_CurrentScenePath.clear();
    m_IsCurrentSceneUnsaved = false;
    CreateDefaultScene();
    AddLog("[INFO] Projeto fechado.");
}

bool EditorFunctions::SaveProject() {
    if (!m_IsProjectLoaded || m_ProjectPath.empty()) {
        AddLog("[WARN] Nenhum projeto ativo para salvar.");
        return false;
    }

    StageCurrentScene();
    bool success = WritePendingFiles();
    fs::path pSharp = fs::path(m_ProjectPath) / "project.sharp";
    std::ofstream file(pSharp, std::ios::trunc);
    if (file.is_open()) {
        file << m_CurrentProject.Serialize();
        file.close();
    } else {
        AddLog("[ERROR] Falha ao salvar project.sharp.");
        success = false;
    }

    fs::path sceneFile = fs::path(m_ProjectPath) / "scene.sharp";
    if (SaveSceneToFile(sceneFile.string())) {
        AddLog("[INFO] Projeto e cena salvos com sucesso.");
    } else {
        AddLog("[ERROR] Falha ao salvar scene.sharp.");
        success = false;
    }

    if (success) m_IsCurrentSceneUnsaved = false;

    return success;
}

std::shared_ptr<SceneNode> EditorFunctions::AddNode(
    const std::shared_ptr<SceneNode>& parentNode,
    const std::string& name,
    const std::string& type
) {
    auto parent = parentNode ? parentNode : m_RootNode;
    if (!parent) return nullptr;

    // Agua/Ceu/Sol: a lista mostra sempre, e aqui cada um vai para
    // o pai certo mesmo se o usuario abriu as opcoes pelo sky3D,
    // sun3D, camera etc. (antes a Agua sumia da lista nesses pais
    // e o Ceu era recusado na Scene3D).
    auto findSceneRoot = [&]() -> std::shared_ptr<SceneNode> {
        for (auto n = parent; n; n = n->parent.lock())
            if (n->type == EditorTools::kCena3DType || n->type == "Scene3D")
                return n;
        if (auto cena = EditorTools::FindNodeByType(m_RootNode, EditorTools::kCena3DType))
            return cena;
        return EditorTools::FindNodeByType(m_RootNode, "Scene3D");
    };
    if (type == EditorTools::kWater3DType &&
        parent->type != EditorTools::kCena3DType &&
        parent->type != "Scene3D" && parent->type != "Node3D") {
        if (auto scene = findSceneRoot()) parent = scene;
    }
    if (type == EditorTools::kSky3DType) {
        if (EditorTools::FindNodeByType(m_RootNode, EditorTools::kSky3DType)) {
            AddLog("[WARN] A cena já tem um Sky3D.");
            return nullptr;
        }
        if (auto scene = findSceneRoot()) parent = scene;
    }
    if (type == EditorTools::kSun3DType &&
        parent->type != EditorTools::kSky3DType) {
        auto sky = EditorTools::FindNodeByType(m_RootNode, EditorTools::kSky3DType);
        if (!sky) {
            if (auto scene = findSceneRoot())
                sky = AddNode(scene, "sky3D", EditorTools::kSky3DType);
        }
        if (sky) parent = sky;
    }
    if (type == EditorTools::kSun3DType &&
        EditorTools::FindNodeByType(parent, EditorTools::kSun3DType)) {
        AddLog("[WARN] O céu já tem um Sun3D.");
        return nullptr;
    }

    const bool isManaged3DParent =
        parent->type == EditorTools::kCena3DType || parent->type == "Scene3D" ||
        parent->type == EditorTools::kSky3DType || parent->type == EditorTools::kWater3DType ||
        parent->type == "Node3D" || parent->type == "MeshInstance3D" ||
        parent->type == "Camera3D" || parent->type == "Light3D" ||
        parent->type == "Animacao" ||
        parent->type == EditorTools::kSun3DType;
    if (isManaged3DParent &&
        !EditorTools::CanAddEditorNode3D(parent, type)) {
        AddLog("[WARN] Tipo de nó incompatível com o pai selecionado.");
        return nullptr;
    }

    if (type == "Clouds3D" || type == "CloudVolume3D") {
        AddLog("[WARN] Tipos de nuvem não estão mais disponíveis na Engine.");
        return nullptr;
    }
    auto newNode = EditorTools::CreateEditorNode2D(m_NextNodeId, name, type);
    if (!newNode) {
        newNode = EditorTools::CreateEditorNode3D(m_NextNodeId, name, type);
    }

    if (newNode) {
        parent->AddChild(newNode);
        SelectNode(newNode->id);
        AddLog("[INFO] Nó adicionado: " + name + " (" + newNode->type + ")");
        return newNode;
    }

    newNode = std::make_shared<SceneNode>(m_NextNodeId++, name, type);
    parent->AddChild(newNode);
    SelectNode(newNode->id);

    AddLog("[INFO] Nó adicionado: " + name + " (" + type + ")");
    return newNode;
}

bool EditorFunctions::RemoveNode(uint32_t nodeId) {
    if (!m_RootNode) return false;
    if (m_RootNode->id == nodeId) {
        AddLog("[WARN] Não é possível remover o nó raiz da cena.");
        return false;
    }

    bool removed = m_RootNode->RemoveChild(nodeId);
    if (removed) {
        if (!m_RootNode->FindById(m_SelectedNodeId)) {
            ClearSelection();
        }
        AddLog("[INFO] Nó ID " + std::to_string(nodeId) + " removido.");
    }
    return removed;
}

std::shared_ptr<SceneNode> EditorFunctions::CutNode(uint32_t nodeId) {
    if (!m_RootNode || m_RootNode->id == nodeId) {
        AddLog("[WARN] Não é possível recortar o nó raiz da cena.");
        return nullptr;
    }

    auto node = m_RootNode->FindById(nodeId);
    auto parent = node ? node->parent.lock() : nullptr;
    if (!node || !parent || !parent->RemoveChild(nodeId)) {
        return nullptr;
    }

    node->parent.reset();
    if (!m_RootNode->FindById(m_SelectedNodeId)) {
        ClearSelection();
    }
    AddLog("[INFO] Nó recortado: " + node->name);
    return node;
}

std::shared_ptr<SceneNode> EditorFunctions::PasteNode(
    const std::shared_ptr<SceneNode>& parentNode,
    const std::shared_ptr<SceneNode>& node
) {
    if (!m_RootNode || !node) return nullptr;

    auto parent = parentNode ? parentNode : m_RootNode;
    if (m_RootNode->FindById(parent->id) != parent) {
        AddLog("[WARN] O destino da colagem não pertence à cena atual.");
        return nullptr;
    }
    if (!node->parent.expired()) {
        AddLog("[WARN] O nó precisa ser recortado antes de ser colado.");
        return nullptr;
    }
    if (node->type == "Clouds3D" || node->type == "CloudVolume3D") {
        AddLog("[WARN] Tipos de nuvem não estão mais disponíveis na Engine.");
        return nullptr;
    }
    if (node->type == EditorTools::kSky3DType &&
        parent->type != EditorTools::kCena3DType) {
        AddLog("[WARN] Sky3D só pode ser filho de Cena3D.");
        return nullptr;
    }
    if (node->type == EditorTools::kSun3DType &&
        parent->type != EditorTools::kSky3DType) {
        AddLog("[WARN] Sun3D só pode ser filho de Sky3D.");
        return nullptr;
    }
    std::function<bool(const std::shared_ptr<SceneNode>&)> containsParent;
    containsParent = [&](const std::shared_ptr<SceneNode>& current) {
        if (current == parent) return true;
        for (const auto& child : current->children) {
            if (containsParent(child)) return true;
        }
        return false;
    };
    if (containsParent(node)) {
        AddLog("[WARN] Não é possível colar um nó dentro da própria subárvore.");
        return nullptr;
    }

    std::function<void(const std::shared_ptr<SceneNode>&)> assignFreshIds;
    assignFreshIds = [&](const std::shared_ptr<SceneNode>& current) {
        current->id = m_NextNodeId++;
        for (const auto& child : current->children) {
            assignFreshIds(child);
        }
    };
    assignFreshIds(node);
    parent->AddChild(node);
    SelectNode(node->id);
    AddLog("[INFO] Nó colado: " + node->name);
    return node;
}

bool EditorFunctions::RenameNode(uint32_t nodeId, const std::string& newName) {
    if (newName.empty() || !m_RootNode) return false;
    auto node = m_RootNode->FindById(nodeId);
    if (!node) return false;
    node->name = newName;
    AddLog("[INFO] Nó renomeado para: " + newName);
    return true;
}

std::shared_ptr<SceneNode> EditorFunctions::DuplicateNode(uint32_t nodeId) {
    if (!m_RootNode || m_RootNode->id == nodeId) return nullptr;
    auto node = m_RootNode->FindById(nodeId);
    if (!node) return nullptr;

    auto parent = node->parent.lock();
    if (!parent) parent = m_RootNode;

    auto copy = AddNode(parent, node->name + "_Copia", node->type);
    if (copy) {
        for (int i = 0; i < 3; ++i) {
            copy->position[i] = node->position[i] + 10.0f;
            copy->rotation[i] = node->rotation[i];
            copy->scale[i] = node->scale[i];
        }
        for (int i = 0; i < 4; ++i) {
            copy->color[i] = node->color[i];
        }
        copy->visible = node->visible;
        copy->hasCollision = node->hasCollision;
        copy->isRigidBody = node->isRigidBody;
        copy->bodyType = node->bodyType;
        copy->mass = node->mass;
        copy->friction = node->friction;
        copy->bounce = node->bounce;
        copy->collisionShape = node->collisionShape;
        copy->texturePath = node->texturePath;
        copy->meshPath = node->meshPath;
        copy->meshPartIndex = node->meshPartIndex;
        copy->scriptPath = node->scriptPath;
        for (int i = 0; i < 4; ++i) {
            copy->waterColor[i] = node->waterColor[i];
            copy->waterShallowColor[i] = node->waterShallowColor[i];
            copy->waterDeepColor[i] = node->waterDeepColor[i];
        }
        copy->waterWaveSpeed = node->waterWaveSpeed;
        copy->waterWaveHeight = node->waterWaveHeight;
        copy->waterWaveScale = node->waterWaveScale;
        copy->waterChoppiness = node->waterChoppiness;
        copy->waterSpecularIntensity = node->waterSpecularIntensity;
        for (int i = 0; i < 3; ++i) copy->waterFlow[i] = node->waterFlow[i];
        copy->waterFoamIntensity = node->waterFoamIntensity;
        copy->waterDensity = node->waterDensity;
        copy->waterFxQuality = node->waterFxQuality;
        copy->waterRays = node->waterRays;
        copy->waterCaustics = node->waterCaustics;
        copy->waterWidth = node->waterWidth;
        copy->waterLength = node->waterLength;
        copy->lightType = node->lightType;
        copy->lightIntensity = node->lightIntensity;
        for (int i = 0; i < 3; ++i) copy->lightColor[i] = node->lightColor[i];
        copy->lightRange = node->lightRange;
        copy->lightConeAngle = node->lightConeAngle;
        copy->animDuration = node->animDuration;
        copy->animLoop = node->animLoop;
        copy->animAutoplay = node->animAutoplay;
        copy->animKeyframes = node->animKeyframes;
        copy->hasSkySettings = node->hasSkySettings;
        copy->skyEnabled = node->skyEnabled;
        for (int i = 0; i < 3; ++i) copy->skySunDirection[i] = node->skySunDirection[i];
        copy->skyTurbidity = node->skyTurbidity;
        copy->skyRayleigh = node->skyRayleigh;
        copy->skyMie = node->skyMie;
        copy->skyMieDirectionalG = node->skyMieDirectionalG;
        copy->skyExposure = node->skyExposure;
        copy->skySunIntensity = node->skySunIntensity;
        for (int i = 0; i < 3; ++i) copy->skySunColor[i] = node->skySunColor[i];
        copy->skyShadowStrength = node->skyShadowStrength;
        copy->skySunDiscIntensity = node->skySunDiscIntensity;
        copy->skySunDiscSize = node->skySunDiscSize;
        copy->skySunGlare = node->skySunGlare;
        copy->skyEnableGodRays = node->skyEnableGodRays;
        copy->skyGodRaysIntensity = node->skyGodRaysIntensity;
        copy->skyAmbientIntensity = node->skyAmbientIntensity;
        copy->skyEnableSunDisc = node->skyEnableSunDisc;
        copy->skyEnableStars = node->skyEnableStars;
        copy->skyStarIntensity = node->skyStarIntensity;
        for (int i = 0; i < 4; ++i) {
            copy->skyZenithColor[i] = node->skyZenithColor[i];
            copy->skyHorizonColor[i] = node->skyHorizonColor[i];
            copy->skyGroundColor[i] = node->skyGroundColor[i];
        }
        // Filhos tambem: duplicar o "Objeto 3D" de um modelo
        // importado perdia todas as partes (so o grupo vinha).
        const auto originalChildren = node->children; // snapshot: duplicar adiciona irmaos
        for (const auto& child : originalChildren) {
            if (!child) continue;
            auto childCopy = DuplicateNode(child->id);
            if (!childCopy) continue;
            if (auto oldParent = childCopy->parent.lock())
                oldParent->RemoveChild(childCopy->id);
            childCopy->name = child->name;
            for (int i = 0; i < 3; ++i)
                childCopy->position[i] = child->position[i];
            copy->AddChild(childCopy);
        }
        AddLog("[INFO] Nó duplicado: " + copy->name);
    }
    return copy;
}

void EditorFunctions::ClearSelection() noexcept {
    m_SelectedNode.reset();
    m_SelectedNodeId = 0;
}

void EditorFunctions::SelectNode(uint32_t nodeId) {
    if (!m_RootNode || nodeId == 0) {
        ClearSelection();
        return;
    }

    auto found = m_RootNode->FindById(nodeId);
    if (found) {
        m_SelectedNode = found;
        m_SelectedNodeId = nodeId;
    }
}

void EditorFunctions::SetPlayState(EditorPlayState state) noexcept {
    const bool enteringPlay =
        state == EditorPlayState::Playing && m_PlayState != EditorPlayState::Playing;
    m_PlayState = state;
    if (enteringPlay) {
        // Autoplay: animacoes com autoplay comecam do zero no Play
        // e no jogo exportado (player usa o mesmo caminho).
        UpdateAnimations(m_RootNode, 0.0f, true);
    }
    switch (m_PlayState) {
        case EditorPlayState::Playing:
            AddLog("[PLAY] Execução iniciada.");
            break;
        case EditorPlayState::Paused:
            AddLog("[PAUSE] Execução pausada.");
            break;
        case EditorPlayState::Stopped:
            AddLog("[STOP] Execução parada.");
            break;
    }
}

bool EditorFunctions::CreateScriptFile(const std::string& relativePath, const std::string& initialContent) {
    if (m_ProjectPath.empty()) return false;
    std::error_code ec;
    fs::path fullPath = fs::path(m_ProjectPath) / relativePath;
    if (fullPath.has_parent_path()) {
        fs::create_directories(fullPath.parent_path(), ec);
    }

    std::string content = initialContent;
    if (content.empty()) {
        std::string className = fullPath.stem().string();
        if (fullPath.extension() == ".sharp" || fullPath.extension() == ".shscripts") {
            content =
                "# Script Sharp Engine\n"
                "fun OnReady() {\n"
                "    print(\"Script inicializado!\");\n"
                "}\n\n"
                "fun OnUpdate(deltaTime) {\n"
                "}\n";
        } else {
            content =
                "// Script Sharp Engine\n"
                "using Sharp.Engine;\n\n"
                "class " + className + " : Node2D {\n"
                "    void OnReady() {\n"
                "        Print(\"" + className + " inicializado!\");\n"
                "    }\n\n"
                "    void OnUpdate(float deltaTime) {\n"
                "        // Atualização de frame\n"
                "    }\n"
                "}\n";
        }
    }

    std::ofstream os(fullPath, std::ios::trunc);
    if (!os.is_open()) {
        AddLog("[ERROR] Falha ao criar arquivo de script: " + relativePath);
        return false;
    }
    os << content;
    os.close();
    AddLog("[INFO] Script criado: " + relativePath);
    return true;
}

bool EditorFunctions::SaveScriptFile(const std::string& relativePath, const std::string& content) {
    if (m_ProjectPath.empty()) return false;
    std::error_code ec;
    fs::path fullPath = fs::path(m_ProjectPath) / relativePath;
    if (fullPath.has_parent_path()) {
        fs::create_directories(fullPath.parent_path(), ec);
    }
    std::ofstream os(fullPath, std::ios::trunc);
    if (!os.is_open()) {
        AddLog("[ERROR] Falha ao salvar script: " + relativePath);
        return false;
    }
    os << content;
    os.close();
    m_PendingFiles.erase(relativePath);
    AddLog("[INFO] Script salvo com sucesso: " + relativePath);
    return true;
}

bool EditorFunctions::LoadScriptFile(const std::string& relativePath, std::string& outContent) const {
    if (m_ProjectPath.empty()) return false;
    if (auto it = m_PendingFiles.find(relativePath); it != m_PendingFiles.end()) {
        outContent = it->second;
        return true;
    }
    fs::path fullPath = fs::path(m_ProjectPath) / relativePath;
    std::ifstream is(fullPath);
    if (!is.is_open()) {
        return false;
    }
    std::stringstream ss;
    ss << is.rdbuf();
    outContent = ss.str();
    return true;
}

std::vector<std::string> EditorFunctions::GetProjectScripts() const {
    std::vector<std::string> scripts;
    if (m_ProjectPath.empty()) return scripts;
    std::error_code ec;
    fs::path scriptsDir = fs::path(m_ProjectPath) / "Scripts";
    if (fs::exists(scriptsDir, ec) && fs::is_directory(scriptsDir, ec)) {
        for (const auto& entry : fs::recursive_directory_iterator(scriptsDir, ec)) {
            if (entry.is_regular_file(ec)) {
                std::string ext = entry.path().extension().string();
                if (ext == ".sharp" || ext == ".shscripts" || ext == ".cpp" ||
                    ext == ".h" || ext == ".hpp") {
                    std::string rel = fs::relative(entry.path(), m_ProjectPath, ec).string();
                    scripts.push_back(rel);
                }
            }
        }
    }
    std::sort(scripts.begin(), scripts.end());
    return scripts;
}

std::vector<EditorFunctions::DirectoryItem> EditorFunctions::GetDirectoryEntries(const std::string& relativePath) const {
    std::vector<DirectoryItem> results;
    if (m_ProjectPath.empty()) return results;

    std::error_code ec;
    fs::path target = relativePath.empty() ? fs::path(m_ProjectPath) : (fs::path(m_ProjectPath) / relativePath);
    if (!fs::exists(target, ec) || !fs::is_directory(target, ec)) {
        return results;
    }

    std::vector<DirectoryItem> dirs;
    std::vector<DirectoryItem> files;

    for (const auto& entry : fs::directory_iterator(target, ec)) {
        DirectoryItem item;
        item.name = entry.path().filename().string();
        if (item.name.empty() || item.name[0] == '.') continue; // Skip hidden files

        item.isDirectory = entry.is_directory(ec);
        std::string rel = relativePath.empty() ? item.name : (relativePath + "/" + item.name);
        item.relativePath = rel;
        if (!item.isDirectory) {
            item.sizeBytes = static_cast<size_t>(entry.file_size(ec));
            files.push_back(item);
        } else {
            dirs.push_back(item);
        }
    }

    std::sort(dirs.begin(), dirs.end(), [](const DirectoryItem& a, const DirectoryItem& b) {
        return a.name < b.name;
    });
    std::sort(files.begin(), files.end(), [](const DirectoryItem& a, const DirectoryItem& b) {
        return a.name < b.name;
    });

    results.insert(results.end(), dirs.begin(), dirs.end());
    results.insert(results.end(), files.begin(), files.end());
    return results;
}

std::vector<std::string> EditorFunctions::GetAssetFiles(const std::string& subfolder) const {
    std::vector<std::string> results;
    if (m_ProjectPath.empty()) return results;

    std::error_code ec;
    fs::path target = fs::path(m_ProjectPath) / subfolder;
    if (!fs::exists(target, ec) || !fs::is_directory(target, ec)) {
        return results;
    }

    for (const auto& entry : fs::directory_iterator(target, ec)) {
        results.push_back(entry.path().filename().string());
    }

    std::sort(results.begin(), results.end());
    return results;
}

void EditorFunctions::AddLog(const std::string& message) {
    m_ConsoleLogs.push_back(message);
    if (m_ConsoleLogs.size() > 200) {
        m_ConsoleLogs.erase(m_ConsoleLogs.begin());
    }
}


std::shared_ptr<SceneNode> EditorFunctions::CreateCena3D() {
    if (!m_RootNode) return nullptr;
    if (auto existing = EditorTools::FindCena3DNode(m_RootNode)) {
        EditorTools::EnsureSky3DChild(existing, m_NextNodeId);
        SelectNode(existing->id);
        return existing;
    }
    auto cena = EditorTools::CreateCena3DScene(m_NextNodeId);
    m_RootNode->AddChild(cena);
    SelectNode(cena->id);
    return cena;
}

std::shared_ptr<SceneNode> EditorFunctions::EnsureCena3DSkyNode() {
    if (!m_RootNode) return nullptr;
    auto cena = EditorTools::FindCena3DNode(m_RootNode);
    if (!cena) cena = CreateCena3D();
    return EditorTools::EnsureSky3DChild(cena, m_NextNodeId);
}

std::shared_ptr<SceneNode> EditorFunctions::GetSky3DNode() const {
    return EditorTools::FindSky3DNode(m_RootNode);
}

bool EditorFunctions::HasCena3D() const noexcept {
    return static_cast<bool>(EditorTools::FindCena3DNode(m_RootNode));
}

void EditorFunctions::UpdateSky3DSettings(const Renderer::SkySettings& settings) {
    auto sky = EnsureCena3DSkyNode();
    if (sky) {
        EditorTools::ApplySkySettingsToNode(*sky, settings);
    }
}

Renderer::SkySettings EditorFunctions::GetSky3DSettings() const {
    if (auto sky = GetSky3DNode()) {
        return EditorTools::SkySettingsFromNode(*sky);
    }
    return EditorTools::DefaultSkySettings();
}

} // namespace Sharp::Functions
