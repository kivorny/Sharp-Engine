#include "Functions/Editor/EditorFunctions.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <chrono>

namespace fs = std::filesystem;

namespace Sharp::Functions {

EditorFunctions::EditorFunctions() {
    CreateDefaultScene();
}

void EditorFunctions::CreateDefaultScene() {
    m_NextNodeId = 1;
    m_RootNode = std::make_shared<SceneNode>(m_NextNodeId++, "SceneRoot", "Node2D");
    auto camera = std::make_shared<SceneNode>(m_NextNodeId++, "Camera2D", "Camera2D");
    auto sprite = std::make_shared<SceneNode>(m_NextNodeId++, "PlayerSprite", "Sprite2D");

    m_RootNode->AddChild(camera);
    m_RootNode->AddChild(sprite);

    m_SelectedNode = sprite;
    m_SelectedNodeId = sprite->id;
}

bool EditorFunctions::LoadProject(const std::string& projectPath) {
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

    // Reset default scene and state
    CreateDefaultScene();
    m_PlayState = EditorPlayState::Stopped;

    AddLog("[INFO] Projeto '" + m_CurrentProject.name + "' carregado com sucesso.");
    AddLog("[INFO] Caminho: " + m_ProjectPath);
    AddLog("[INFO] Renderizador 2D/3D pronto.");

    return true;
}

void EditorFunctions::CloseProject() {
    m_IsProjectLoaded = false;
    m_ProjectPath.clear();
    m_CurrentProject = ProjectInfo{};
    m_PlayState = EditorPlayState::Stopped;
    m_SelectedNode.reset();
    m_SelectedNodeId = 0;
    CreateDefaultScene();
    AddLog("[INFO] Projeto fechado.");
}

void EditorFunctions::SaveProject() {
    if (!m_IsProjectLoaded || m_ProjectPath.empty()) {
        AddLog("[WARN] Nenhum projeto ativo para salvar.");
        return;
    }

    fs::path pSharp = fs::path(m_ProjectPath) / "project.sharp";
    std::ofstream file(pSharp, std::ios::trunc);
    if (file.is_open()) {
        file << m_CurrentProject.Serialize();
        file.close();
        AddLog("[INFO] Projeto e cena salvos com sucesso.");
    } else {
        AddLog("[ERROR] Falha ao salvar project.sharp.");
    }
}

std::shared_ptr<SceneNode> EditorFunctions::AddNode(
    const std::shared_ptr<SceneNode>& parentNode,
    const std::string& name,
    const std::string& type
) {
    auto parent = parentNode ? parentNode : m_RootNode;
    if (!parent) return nullptr;

    auto newNode = std::make_shared<SceneNode>(m_NextNodeId++, name, type);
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
        if (m_SelectedNodeId == nodeId) {
            m_SelectedNode = m_RootNode;
            m_SelectedNodeId = m_RootNode->id;
        }
        AddLog("[INFO] Nó ID " + std::to_string(nodeId) + " removido.");
    }
    return removed;
}

void EditorFunctions::SelectNode(uint32_t nodeId) {
    if (!m_RootNode) {
        m_SelectedNode.reset();
        m_SelectedNodeId = 0;
        return;
    }

    auto found = m_RootNode->FindById(nodeId);
    if (found) {
        m_SelectedNode = found;
        m_SelectedNodeId = nodeId;
    }
}

void EditorFunctions::SetPlayState(EditorPlayState state) noexcept {
    m_PlayState = state;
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

} // namespace Sharp::Functions
