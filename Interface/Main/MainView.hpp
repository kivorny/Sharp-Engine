#pragma once

#include "Functions/Main/ProjectData.hpp"
#include "Functions/Main/MainFunctions.hpp"
#include "Engine/2D/Renderer/Texture2D.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include <vector>
#include <string>
#include <memory>

namespace Sharp::Interface {

enum class HubIntroState {
    InitialEmpty,
    HeaderEnter,
    LoadingSpinner,
    CardsStaggerEnter,
    Completed
};

enum class HubTab {
    Projects,
    Templates,
    Documentation,
    Settings
};

enum class ProjectSortMode {
    LastModified,
    Name,
    Template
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

    // Hub Tab Selection
    [[nodiscard]] HubTab GetActiveTab() const noexcept { return m_ActiveTab; }
    void SetActiveTab(HubTab tab) noexcept { m_ActiveTab = tab; }

    // Accessors for state / testing
    [[nodiscard]] const std::vector<Functions::ProjectInfo>& GetProjects() const noexcept { return m_Projects; }
    [[nodiscard]] int GetSelectedIndex() const noexcept { return m_SelectedIndex; }
    void SetSelectedIndex(int index) { m_SelectedIndex = index; }
    [[nodiscard]] const std::string& GetSearchFilter() const noexcept { return m_SearchFilter; }
    void SetSearchFilter(const std::string& filter) { m_SearchFilter = filter; }
    [[nodiscard]] ProjectSortMode GetSortMode() const noexcept { return m_SortMode; }
    void SetSortMode(ProjectSortMode mode) noexcept { m_SortMode = mode; }
    [[nodiscard]] int GetCategoryFilter() const noexcept { return m_CategoryFilter; }
    void SetCategoryFilter(int filter) noexcept { m_CategoryFilter = filter; }
    void ToggleFavorite(const std::string& projectPath);
    [[nodiscard]] bool IsFavorite(const std::string& projectPath) const;

    // Modal state accessors
    [[nodiscard]] bool IsCreateModalOpen() const noexcept { return m_ShowCreateModal; }
    void OpenCreateModal(bool open = true) { m_ShowCreateModal = open; }
    [[nodiscard]] bool IsImportModalOpen() const noexcept { return m_ShowImportModal; }
    void OpenImportModal(bool open = true) { m_ShowImportModal = open; }
    [[nodiscard]] bool IsDeleteModalOpen() const noexcept { return m_ShowDeleteModal; }
    void OpenDeleteModal(bool open = true) { m_ShowDeleteModal = open; }

    // Action handlers (also accessible directly for testing)
    bool TriggerCreateProject(const std::string& name, const std::string& dir, const std::string& templateType);
    bool TriggerImportProject(const std::string& path);
    bool TriggerRemoveProject(bool deleteFromDisk = false);
    bool TriggerOpenProject(int index = -1);
    bool TriggerRunProject(int index = -1);
    size_t TriggerScanProjects();

    // Filter projects matching search filter
    [[nodiscard]] std::vector<size_t> GetFilteredProjectIndices() const;

    [[nodiscard]] const std::string& GetErrorMessage() const noexcept { return m_ErrorMessage; }
    [[nodiscard]] const std::string& GetStatusMessage() const noexcept { return m_StatusMessage; }

private:
    void RenderHeader(bool isUltraCompact, bool isCompact);
    void RenderTopNavBar(float windowWidth, bool isUltraCompact, bool isCompact);
    void RenderActionAndFilterBar(float windowWidth, bool isUltraCompact, bool isCompact);
    void RenderProjectList(bool isUltraCompact, bool isCompact);
    void RenderTemplatesHub(bool isUltraCompact, bool isCompact);
    void RenderDocumentationHub(bool isUltraCompact, bool isCompact);
    void RenderSettingsHub(bool isUltraCompact, bool isCompact);
    void RenderRightActionSidebar(float sidebarWidth, float fontScale);
    void RenderOrbitingDotsSpinner(const ImVec2& center, float radius, float alpha, float scale);
    void RenderEmptyState(bool isUltraCompact);
    void RenderBottomStatusBar(bool isUltraCompact, bool isCompact);
    void RenderCreateProjectModal();
    void RenderImportProjectModal();
    void RenderDeleteConfirmModal();

    std::string m_SavesPath = "Saves/projects.cfg";
    std::vector<Functions::ProjectInfo> m_Projects;
    int m_SelectedIndex = -1;
    std::string m_SearchFilter;
    HubTab m_ActiveTab = HubTab::Projects;
    ProjectSortMode m_SortMode = ProjectSortMode::LastModified;
    int m_CategoryFilter = 0; // 0 = All, 1 = 2D, 2 = 3D, 3 = Favorites
    std::vector<std::string> m_FavoritePaths;

    // Modals visibility
    bool m_ShowCreateModal = false;
    bool m_ShowImportModal = false;
    bool m_ShowDeleteModal = false;

    // Create Modal fields
    char m_NewProjectName[256] = "MyGame";
    char m_NewProjectDir[512] = "";
    int m_NewProjectTemplate = 0; // 0 = Unified 2D + 3D, 1 = 2D Focus, 2 = 3D Focus

    // Import Modal fields
    char m_ImportPath[512] = "";

    // Delete Modal field
    bool m_DeleteFromDisk = false;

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
