#include "Functions/Editor/EditorFunctions.hpp"
#include <filesystem>
#include <fstream>
#include <algorithm>

namespace fs = std::filesystem;

namespace Sharp::Editor {

EditorFunctions::EditorFunctions() {
    CloseProject();
}

bool EditorFunctions::LoadProject(const std::string& projectPath) {
    std::error_code ec;
    fs::path p(projectPath);
    if (!fs::exists(p, ec)) {
        return false;
    }

    fs::path pSharp = p;
    if (fs::is_directory(p, ec)) {
        pSharp = p / "project.sharp";
    } else {
        p = p.parent_path();
    }

    if (fs::exists(pSharp, ec)) {
        std::ifstream file(pSharp);
        if (file.is_open()) {
            m_CurrentProject = Functions::ProjectInfo::Deserialize(file);
        }
    }

    if (m_CurrentProject.name.empty()) {
        m_CurrentProject.name = p.filename().string();
    }
    m_CurrentProject.path = fs::absolute(p).lexically_normal().string();
    m_ProjectPath = m_CurrentProject.path;

    // Ensure standard subdirectories exist
    fs::create_directories(p / "Assets" / "3D", ec);
    fs::create_directories(p / "Assets" / "Images", ec);
    fs::create_directories(p / "Assets" / "Videos", ec);
    fs::create_directories(p / "Assets" / "Audio", ec);
    fs::create_directories(p / "Assets" / "Fonts", ec);
    fs::create_directories(p / "Scenes", ec);
    fs::create_directories(p / "Scripts", ec);

    // Initialize default scene root node
    m_NextNodeId = 1;
    m_RootNode = std::make_shared<SceneNode>(m_NextNodeId++, "Root", "Node2D");
    m_SelectedNodeId = m_RootNode->id;

    // Add standard sample node
    auto defaultCam = AddNode(m_RootNode, "MainCamera", "Camera2D");
    if (defaultCam) {
        defaultCam->position = Math::Vector3(0.0f, 0.0f, -10.0f);
    }

    m_IsLoaded = true;
    m_PlayState = EditorPlayState::Stopped;
    m_ViewMode = EditorViewMode::Mode2D;
    return true;
}

void EditorFunctions::CloseProject() {
    m_IsLoaded = false;
    m_ProjectPath.clear();
    m_CurrentProject = Functions::ProjectInfo{};
    m_RootNode = nullptr;
    m_SelectedNodeId = 0;
    m_NextNodeId = 1;
    m_PlayState = EditorPlayState::Stopped;
    m_ViewMode = EditorViewMode::Mode2D;
}

void EditorFunctions::SaveProject() {
    if (!m_IsLoaded || m_ProjectPath.empty()) {
        return;
    }

    fs::path p(m_ProjectPath);
    fs::path pSharp = p / "project.sharp";
    std::ofstream pf(pSharp, std::ios::trunc);
    if (pf.is_open()) {
        pf << m_CurrentProject.Serialize();
        pf.close();
    }
}

std::shared_ptr<SceneNode> EditorFunctions::AddNode(
    const std::shared_ptr<SceneNode>& parent,
    const std::string& name,
    const std::string& type
) {
    auto targetParent = parent ? parent : m_RootNode;
    if (!targetParent) {
        m_RootNode = std::make_shared<SceneNode>(m_NextNodeId++, name.empty() ? "Root" : name, type);
        m_SelectedNodeId = m_RootNode->id;
        return m_RootNode;
    }

    std::string nodeName = name.empty() ? type : name;
    auto newNode = std::make_shared<SceneNode>(m_NextNodeId++, nodeName, type);
    newNode->parent = targetParent;
    targetParent->children.push_back(newNode);
    m_SelectedNodeId = newNode->id;
    return newNode;
}

bool EditorFunctions::RemoveNode(uint32_t nodeId) {
    if (!m_RootNode || nodeId == 0) {
        return false;
    }

    // Root node cannot be deleted
    if (m_RootNode->id == nodeId) {
        return false;
    }

    bool removed = RemoveNodeRecursive(m_RootNode, nodeId);
    if (removed && m_SelectedNodeId == nodeId) {
        m_SelectedNodeId = m_RootNode->id;
    }
    return removed;
}

bool EditorFunctions::RemoveNodeRecursive(const std::shared_ptr<SceneNode>& current, uint32_t nodeId) {
    if (!current) return false;

    auto it = std::remove_if(current->children.begin(), current->children.end(), [&](const std::shared_ptr<SceneNode>& child) {
        return child && child->id == nodeId;
    });

    if (it != current->children.end()) {
        current->children.erase(it, current->children.end());
        return true;
    }

    for (const auto& child : current->children) {
        if (RemoveNodeRecursive(child, nodeId)) {
            return true;
        }
    }

    return false;
}

void EditorFunctions::SelectNode(uint32_t nodeId) {
    m_SelectedNodeId = nodeId;
}

void EditorFunctions::ClearSelection() {
    m_SelectedNodeId = 0;
}

std::shared_ptr<SceneNode> EditorFunctions::GetSelectedNode() const {
    if (m_SelectedNodeId == 0) {
        return nullptr;
    }
    return FindNodeById(m_SelectedNodeId);
}

std::shared_ptr<SceneNode> EditorFunctions::FindNodeById(uint32_t nodeId) const {
    if (!m_RootNode || nodeId == 0) {
        return nullptr;
    }
    return FindNodeRecursive(m_RootNode, nodeId);
}

std::shared_ptr<SceneNode> EditorFunctions::FindNodeRecursive(const std::shared_ptr<SceneNode>& current, uint32_t nodeId) const {
    if (!current) return nullptr;
    if (current->id == nodeId) return current;

    for (const auto& child : current->children) {
        auto found = FindNodeRecursive(child, nodeId);
        if (found) return found;
    }
    return nullptr;
}

std::vector<std::string> EditorFunctions::GetAssetFiles(const std::string& subfolder) const {
    std::vector<std::string> files;
    if (!m_IsLoaded || m_ProjectPath.empty()) {
        return files;
    }

    std::error_code ec;
    fs::path target = fs::path(m_ProjectPath) / "Assets";
    if (!subfolder.empty()) {
        target = target / subfolder;
    }

    if (!fs::exists(target, ec) || !fs::is_directory(target, ec)) {
        return files;
    }

    for (const auto& entry : fs::directory_iterator(target, ec)) {
        if (entry.is_regular_file(ec)) {
            files.push_back(entry.path().filename().string());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

std::vector<std::string> EditorFunctions::GetScenes() const {
    std::vector<std::string> scenes;
    if (!m_IsLoaded || m_ProjectPath.empty()) return scenes;

    std::error_code ec;
    fs::path target = fs::path(m_ProjectPath) / "Scenes";
    if (!fs::exists(target, ec) || !fs::is_directory(target, ec)) return scenes;

    for (const auto& entry : fs::directory_iterator(target, ec)) {
        if (entry.is_regular_file(ec)) {
            scenes.push_back(entry.path().filename().string());
        }
    }
    std::sort(scenes.begin(), scenes.end());
    return scenes;
}

std::vector<std::string> EditorFunctions::GetScripts() const {
    std::vector<std::string> scripts;
    if (!m_IsLoaded || m_ProjectPath.empty()) return scripts;

    std::error_code ec;
    fs::path target = fs::path(m_ProjectPath) / "Scripts";
    if (!fs::exists(target, ec) || !fs::is_directory(target, ec)) return scripts;

    for (const auto& entry : fs::directory_iterator(target, ec)) {
        if (entry.is_regular_file(ec)) {
            scripts.push_back(entry.path().filename().string());
        }
    }
    std::sort(scripts.begin(), scripts.end());
    return scripts;
}

} // namespace Sharp::Editor
