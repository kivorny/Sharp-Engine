#pragma once

#include "Functions/Editor/EditorFunctions.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"

#include <string>

namespace Sharp::Interface {

enum class WorkspaceMode {
    Mode2D,
    Mode3D,
    Scripts,
    Plugins,
    AIAssistant,
    // Aliases for backwards compatibility with existing tests
    Script = Scripts,
    AssetLib = Plugins
};

class EditorView {
public:
    EditorView();
    ~EditorView();

    // Project lifecycle
    bool OpenProject(const std::string& projectPath);
    void CloseProject(bool saveModifications = false);
    void RestartEditor(bool saveModifications = false);

    // Loop
    void Update(float deltaTime);
    void UpdateAndRender();
    void UpdateAndRender(float deltaTime);

    // Flow control back to Project Hub
    [[nodiscard]] bool ShouldReturnToHub() const noexcept { return m_ShouldReturnToHub; }
    void ClearReturnToHub() noexcept { m_ShouldReturnToHub = false; }

    // Direct access for testing
    Functions::EditorFunctions& GetFunctions() noexcept { return m_Functions; }
    const Functions::EditorFunctions& GetFunctions() const noexcept { return m_Functions; }

    // Workspace modes
    [[nodiscard]] WorkspaceMode GetWorkspaceMode() const noexcept { return m_WorkspaceMode; }
    void SetWorkspaceMode(WorkspaceMode mode);

    // Unsaved changes / dirty state
    // True when there are new or modified files (scene, scripts, ...) that are not
    // yet saved in the project folder inside Sharp Projects.
    [[nodiscard]] bool IsModified() const { return m_IsModified || m_Functions.HasUnsavedChanges(); }
    void SetModified(bool modified = true) noexcept { m_IsModified = modified; }

    // Floating Hubs / Modals state
    [[nodiscard]] bool IsHamburgerMenuOpen() const noexcept { return m_ShowHamburgerMenu; }
    void SetHamburgerMenuOpen(bool open) noexcept;

    [[nodiscard]] bool IsProjectHubOpen() const noexcept { return m_ShowProjectHub; }
    void SetProjectHubOpen(bool open) noexcept { m_ShowProjectHub = open; }

    [[nodiscard]] bool IsExportHubOpen() const noexcept { return m_ShowExportHub; }
    void SetExportHubOpen(bool open) noexcept { m_ShowExportHub = open; }

    [[nodiscard]] bool IsRestartConfirmModalOpen() const noexcept { return m_ShowRestartConfirmModal; }
    void SetRestartConfirmModalOpen(bool open) noexcept { m_ShowRestartConfirmModal = open; }

    [[nodiscard]] bool IsExitConfirmModalOpen() const noexcept { return m_ShowExitConfirmModal; }
    void SetExitConfirmModalOpen(bool open) noexcept { m_ShowExitConfirmModal = open; }

    // Menu Actions
    void TriggerMenuOption(const std::string& option);

    // Playback control
    [[nodiscard]] bool IsPlaying() const noexcept;
    void TriggerPlayToggle();
    void TriggerRestartPlay();

    // Project path
    [[nodiscard]] const std::string& GetCurrentProjectPath() const noexcept { return m_CurrentProjectPath; }

private:
    void RenderTopBar(float scale);
    void RenderHamburgerMenuModal(float scale);
    void RenderProjectHub(float scale);
    void RenderExportHub(float scale);
    void RenderRestartConfirmModal(float scale);
    void RenderExitConfirmModal(float scale);
    void RenderUnsavedFilesList(float scale);

    Functions::EditorFunctions m_Functions;
    std::string m_CurrentProjectPath;
    bool m_ShouldReturnToHub = false;
    WorkspaceMode m_WorkspaceMode = WorkspaceMode::Mode2D;
    bool m_IsModified = false;

    // UI state
    bool m_ShowHamburgerMenu = false;
    bool m_OpenHamburgerMenuRequested = false;
    bool m_ShowProjectHub = false;
    bool m_ShowExportHub = false;
    bool m_ShowRestartConfirmModal = false;
    bool m_ShowExitConfirmModal = false;
    std::string m_SaveError;
};

} // namespace Sharp::Interface
