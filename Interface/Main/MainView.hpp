#pragma once

#include "Functions/Main/ProjectData.hpp"
#include "Functions/Main/MainFunctions.hpp"
#include <vector>
#include <string>

namespace Sharp::Interface {

class MainView {
public:
    MainView() = default;
    ~MainView() = default;

    // Initializes MainView and loads projects from the given config path
    void Initialize(const std::string& savesPath = "Saves/projects.cfg");

    // Renders the entire Project Hub UI using Dear ImGui
    void UpdateAndRender();

    // Accessors for state / testing
    [[nodiscard]] const std::vector<Functions::ProjectInfo>& GetProjects() const noexcept { return m_Projects; }
    [[nodiscard]] int GetSelectedIndex() const noexcept { return m_SelectedIndex; }
    void SetSelectedIndex(int index) { m_SelectedIndex = index; }
    [[nodiscard]] const std::string& GetSearchFilter() const noexcept { return m_SearchFilter; }
    void SetSearchFilter(const std::string& filter) { m_SearchFilter = filter; }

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

    // Filter projects matching search filter
    [[nodiscard]] std::vector<size_t> GetFilteredProjectIndices() const;

    [[nodiscard]] const std::string& GetErrorMessage() const noexcept { return m_ErrorMessage; }
    [[nodiscard]] const std::string& GetStatusMessage() const noexcept { return m_StatusMessage; }

private:
    void RenderHeader();
    void RenderProjectList();
    void RenderFooterActions();
    void RenderCreateProjectModal();
    void RenderImportProjectModal();
    void RenderDeleteConfirmModal();

    std::string m_SavesPath = "Saves/projects.cfg";
    std::vector<Functions::ProjectInfo> m_Projects;
    int m_SelectedIndex = -1;
    std::string m_SearchFilter;

    // Modals visibility
    bool m_ShowCreateModal = false;
    bool m_ShowImportModal = false;
    bool m_ShowDeleteModal = false;

    // Create Modal fields
    char m_NewProjectName[256] = "MyGame";
    char m_NewProjectDir[512] = "";
    int m_NewProjectTemplate = 0; // 0 = 2D, 1 = 3D

    // Import Modal fields
    char m_ImportPath[512] = "";

    // Delete Modal field
    bool m_DeleteFromDisk = false;

    // Feedback messages
    std::string m_ErrorMessage;
    std::string m_StatusMessage;
};

} // namespace Sharp::Interface
