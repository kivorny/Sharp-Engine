#pragma once

#include "Functions/Main/ProjectData.hpp"
#include "Functions/Main/MainFunctions.hpp"
#include "Engine/2D/Renderer/Texture2D.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include <vector>
#include <string>
#include <memory>
#include <unordered_map>

namespace Sharp::Interface {

enum class HubIntroState {
    InitialEmpty,
    HeaderEnter,
    LoadingSpinner,
    CardsStaggerEnter,
    Completed
};

enum class ProjectSortMode {
    LastModified,
    Name
};

class MainView {
public:
    MainView();
    ~MainView();

    // Initializes MainView and loads projects from the given config path
    void Initialize(const std::string& savesPath = "Saves/projects.cfg");

    // Resets intro animation choreography
    void ResetIntroAnimation();

    // Advances animation timers by deltaTime
    void Update(float deltaTime);

    // Renders the entire Project Hub UI using Dear ImGui
    void UpdateAndRender();
    void UpdateAndRender(float deltaTime);

    // Intro choreography getters and setters
    [[nodiscard]] HubIntroState GetIntroState() const noexcept { return m_IntroState; }
    [[nodiscard]] float GetIntroTimer() const noexcept { return m_IntroTimer; }
    [[nodiscard]] float GetHeaderAlpha() const noexcept { return m_HeaderAlpha; }
    [[nodiscard]] float GetHeaderOffsetY() const noexcept { return m_HeaderOffsetY; }
    [[nodiscard]] float GetSpinnerAngle() const noexcept { return m_SpinnerAngle; }
    [[nodiscard]] float GetSpinnerAlpha() const noexcept { return m_SpinnerAlpha; }
    [[nodiscard]] float GetSpinnerScale() const noexcept { return m_SpinnerScale; }
    [[nodiscard]] bool IsIntroCompleted() const noexcept { return m_IntroState == HubIntroState::Completed; }
    void SkipIntroAnimation() noexcept;

    // Accessors for state / testing
    [[nodiscard]] const std::vector<Functions::ProjectInfo>& GetProjects() const noexcept { return m_Projects; }
    [[nodiscard]] int GetSelectedIndex() const noexcept { return m_SelectedIndex; }
    void SetSelectedIndex(int index) { m_SelectedIndex = index; }
    [[nodiscard]] const std::string& GetSearchFilter() const noexcept { return m_SearchFilter; }
    void SetSearchFilter(const std::string& filter) { m_SearchFilter = filter; }
    [[nodiscard]] ProjectSortMode GetSortMode() const noexcept { return m_SortMode; }
    void SetSortMode(ProjectSortMode mode) noexcept { m_SortMode = mode; }
    void ToggleFavorite(const std::string& projectPath);
    [[nodiscard]] bool IsFavorite(const std::string& projectPath) const;

    // Modal state accessors
    [[nodiscard]] bool IsCreateModalOpen() const noexcept { return m_ShowCreateModal; }
    void OpenCreateModal(bool open = true) { m_ShowCreateModal = open; }
    [[nodiscard]] bool IsImportModalOpen() const noexcept { return m_ShowImportModal; }
    void OpenImportModal(bool open = true) { m_ShowImportModal = open; }
    [[nodiscard]] bool IsDeleteModalOpen() const noexcept { return m_ShowDeleteModal; }
    void OpenDeleteModal(bool open = true) { m_ShowDeleteModal = open; }
    [[nodiscard]] bool IsRenameModalOpen() const noexcept { return m_ShowRenameModal; }
    void OpenRenameModal(bool open = true);

    // Action handlers (also accessible directly for testing)
    bool TriggerCreateProject(const std::string& name, const std::string& dir);
    bool TriggerCreateProject(const std::string& name, const std::string& dir, const std::string& templateType);
    bool TriggerImportProject(const std::string& path);
    bool TriggerRenameProject(const std::string& newName);
    bool TriggerRemoveProject(bool deleteFromDisk = false);
    bool TriggerOpenProject(int index = -1);
    bool TriggerRunProject(int index = -1);
    size_t TriggerScanProjects();

    // Filter projects matching search filter
    [[nodiscard]] std::vector<size_t> GetFilteredProjectIndices() const;

    // Project transition to Editor accessors
    [[nodiscard]] bool HasProjectToOpen() const noexcept { return m_HasProjectToOpen; }
    [[nodiscard]] std::string GetProjectToOpenPath() const noexcept { return m_ProjectToOpenPath; }
    void ClearProjectToOpen() noexcept { m_HasProjectToOpen = false; m_ProjectToOpenPath.clear(); }

    [[nodiscard]] const std::string& GetErrorMessage() const noexcept { return m_ErrorMessage; }
    [[nodiscard]] const std::string& GetStatusMessage() const noexcept { return m_StatusMessage; }

private:
    void RenderTopHeader(float windowWidth, bool isUltraCompact, bool isCompact);
    void RenderProjectList(float listWidth, float availableHeight, bool isUltraCompact, bool isCompact);
    void RenderRightActionSidebar(float sidebarWidth, float availableHeight, float fontScale, bool isUltraCompact = false);
    void RenderOrbitingDotsSpinner(const ImVec2& center, float radius, float alpha, float scale);
    void RenderEmptyState(bool isUltraCompact);
    void RenderBottomStatusBar(bool isUltraCompact, bool isCompact);
    void RenderCreateProjectModal();
    void RenderImportProjectModal();
    void RenderRenameProjectModal();
    void RenderDeleteConfirmModal();
    void RenderSettingsModal();
    void LoadHubSettings();
    void SaveHubSettings() const;

    std::string m_SavesPath = "Saves/projects.cfg";
    std::vector<Functions::ProjectInfo> m_Projects;
    int m_SelectedIndex = -1;
    std::string m_SearchFilter;
    ProjectSortMode m_SortMode = ProjectSortMode::LastModified;
    std::vector<std::string> m_FavoritePaths;

    // Modals visibility
    bool m_ShowCreateModal = false;
    bool m_ShowImportModal = false;
    bool m_ShowRenameModal = false;
    bool m_ShowDeleteModal = false;
    bool m_ShowSettingsModal = false;
    float m_UiScale = 1.0f;

    // Create Modal fields
    char m_NewProjectName[256] = "MyGame";
    char m_NewProjectDir[512] = "";
    bool m_CreateFolder = true;
    std::string m_NewProjectLogoPath; // picked logo file, empty = Sharp logo
    bool m_WaitingLogoPick = false;
    std::shared_ptr<Renderer::Texture2D> m_NewProjectLogoTexture;
    ImTextureID m_NewProjectLogoID = 0;

    // Import Modal fields
    char m_ImportPath[512] = "";

    // Rename Modal fields
    char m_RenameProjectName[256] = "";

    // Delete Modal field
    bool m_DeleteFromDisk = false;

    // Project Icon Cache
    std::unordered_map<std::string, std::shared_ptr<Renderer::Texture2D>> m_ProjectIconTextures;
    std::unordered_map<std::string, ImTextureID> m_ProjectIconIDs;

    ImTextureID GetOrLoadProjectIconID(const std::string& projectPath);
    void ClearProjectIconCache();

    // Transition to Editor flags
    bool m_HasProjectToOpen = false;
    std::string m_ProjectToOpenPath;

    // Feedback messages
    std::string m_ErrorMessage;
    std::string m_StatusMessage;

    // Animated Project Hub Choreography
    HubIntroState m_IntroState = HubIntroState::InitialEmpty;
    float m_IntroTimer = 0.0f;
    float m_StateTimer = 0.0f;

    // Header animation properties
    float m_HeaderAlpha = 0.0f;
    float m_HeaderOffsetY = -30.0f;

    // Spinner animation properties
    float m_SpinnerAngle = 0.0f;
    float m_SpinnerAlpha = 0.0f;
    float m_SpinnerScale = 0.0f;

    // Card stagger animation properties
    float m_CardsTimer = 0.0f;

    // Hub mini logo
    std::shared_ptr<Renderer::Texture2D> m_HubLogo;
    ImTextureID m_HubLogoID = 0;
};

} // namespace Sharp::Interface
