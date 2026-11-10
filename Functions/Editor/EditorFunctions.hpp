#pragma once

#include "Functions/Editor/EditorProject.hpp"
#include "Functions/Main/ProjectData.hpp"
#include <string>
#include <vector>
#include <memory>

namespace Sharp::Functions {

class EditorFunctions {
public:
    EditorFunctions();
    ~EditorFunctions() = default;

    // Project lifecycle
    bool LoadProject(const std::string& projectPath);
    void CloseProject();
    bool SaveProject();
    [[nodiscard]] bool IsProjectLoaded() const noexcept { return m_IsProjectLoaded; }
    [[nodiscard]] const ProjectInfo& GetCurrentProject() const noexcept { return m_CurrentProject; }
    [[nodiscard]] const std::string& GetProjectPath() const noexcept { return m_ProjectPath; }

    // Scene & Node Management
    std::shared_ptr<SceneNode> GetRootNode() const noexcept { return m_RootNode; }
    std::shared_ptr<SceneNode> AddNode(const std::shared_ptr<SceneNode>& parentNode, const std::string& name, const std::string& type);
    bool RemoveNode(uint32_t nodeId);
    bool RenameNode(uint32_t nodeId, const std::string& newName);
    std::shared_ptr<SceneNode> DuplicateNode(uint32_t nodeId);
    void SelectNode(uint32_t nodeId);
    std::shared_ptr<SceneNode> GetSelectedNode() const noexcept { return m_SelectedNode; }
    [[nodiscard]] uint32_t GetSelectedNodeId() const noexcept { return m_SelectedNodeId; }

    // View & Play State
    [[nodiscard]] EditorViewMode GetViewMode() const noexcept { return m_ViewMode; }
    void SetViewMode(EditorViewMode mode) noexcept { m_ViewMode = mode; }
    [[nodiscard]] EditorPlayState GetPlayState() const noexcept { return m_PlayState; }
    void SetPlayState(EditorPlayState state) noexcept;

    // Script Management on Disk
    bool CreateScriptFile(const std::string& relativePath, const std::string& initialContent = "");
    bool SaveScriptFile(const std::string& relativePath, const std::string& content);
    bool LoadScriptFile(const std::string& relativePath, std::string& outContent) const;
    std::vector<std::string> GetProjectScripts() const;

    // Asset Management
    std::vector<std::string> GetAssetFiles(const std::string& subfolder) const;

    // Console Logs
    void AddLog(const std::string& message);
    [[nodiscard]] const std::vector<std::string>& GetLogs() const noexcept { return m_ConsoleLogs; }
    void ClearLogs() noexcept { m_ConsoleLogs.clear(); }

private:
    bool m_IsProjectLoaded = false;
    std::string m_ProjectPath;
    ProjectInfo m_CurrentProject;

    std::shared_ptr<SceneNode> m_RootNode;
    std::shared_ptr<SceneNode> m_SelectedNode;
    uint32_t m_SelectedNodeId = 0;
    uint32_t m_NextNodeId = 1;

    EditorViewMode m_ViewMode = EditorViewMode::Mode2D;
    EditorPlayState m_PlayState = EditorPlayState::Stopped;

    std::vector<std::string> m_ConsoleLogs;

    void CreateDefaultScene();
    bool SaveSceneToFile(const std::string& filePath) const;
    bool LoadSceneFromFile(const std::string& filePath);
};

} // namespace Sharp::Functions
