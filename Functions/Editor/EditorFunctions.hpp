#pragma once

#include "Functions/Editor/EditorProject.hpp"
#include "Functions/Main/ProjectData.hpp"
#include <string>
#include <vector>
#include <memory>

namespace Sharp::Editor {

class EditorFunctions {
public:
    EditorFunctions();
    ~EditorFunctions() = default;

    // Project lifecycle
    bool LoadProject(const std::string& projectPath);
    void CloseProject();
    void SaveProject();
    bool IsProjectLoaded() const noexcept { return m_IsLoaded; }
    const Functions::ProjectInfo& GetCurrentProject() const noexcept { return m_CurrentProject; }
    const std::string& GetProjectPath() const noexcept { return m_ProjectPath; }

    // Mode & Execution State
    EditorViewMode GetViewMode() const noexcept { return m_ViewMode; }
    void SetViewMode(EditorViewMode mode) noexcept { m_ViewMode = mode; }
    EditorPlayState GetPlayState() const noexcept { return m_PlayState; }
    void SetPlayState(EditorPlayState state) noexcept { m_PlayState = state; }

    // Scene & Node Graph Management
    std::shared_ptr<SceneNode> GetRootNode() const noexcept { return m_RootNode; }
    std::shared_ptr<SceneNode> AddNode(const std::shared_ptr<SceneNode>& parent, const std::string& name, const std::string& type);
    bool RemoveNode(uint32_t nodeId);
    void SelectNode(uint32_t nodeId);
    void ClearSelection();
    std::shared_ptr<SceneNode> GetSelectedNode() const;
    uint32_t GetSelectedNodeId() const noexcept { return m_SelectedNodeId; }

    // Asset & Filesystem Navigation
    std::vector<std::string> GetAssetFiles(const std::string& subfolder) const;
    std::vector<std::string> GetScenes() const;
    std::vector<std::string> GetScripts() const;

    // Node search
    std::shared_ptr<SceneNode> FindNodeById(uint32_t nodeId) const;

private:
    std::shared_ptr<SceneNode> FindNodeRecursive(const std::shared_ptr<SceneNode>& current, uint32_t nodeId) const;
    bool RemoveNodeRecursive(const std::shared_ptr<SceneNode>& current, uint32_t nodeId);

    bool m_IsLoaded = false;
    std::string m_ProjectPath;
    Functions::ProjectInfo m_CurrentProject;

    EditorViewMode m_ViewMode = EditorViewMode::Mode2D;
    EditorPlayState m_PlayState = EditorPlayState::Stopped;

    std::shared_ptr<SceneNode> m_RootNode;
    uint32_t m_SelectedNodeId = 0;
    uint32_t m_NextNodeId = 1;
};

} // namespace Sharp::Editor
