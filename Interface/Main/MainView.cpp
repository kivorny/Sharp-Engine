#include "Interface/Main/MainView.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include <filesystem>
#include <algorithm>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <cstring>

namespace fs = std::filesystem;

namespace Sharp::Interface {

namespace {
    std::string FormatTimestamp(uint64_t timestamp) {
        if (timestamp == 0) return "Desconhecido";
        std::time_t t = static_cast<std::time_t>(timestamp);
        std::tm tm{};
#if defined(_WIN32)
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        std::ostringstream ss;
        ss << std::put_time(&tm, "%Y-%m-%d %H:%M:%S");
        return ss.str();
    }
}

void MainView::Initialize(const std::string& savesPath) {
    m_SavesPath = savesPath;
    m_Projects = Functions::MainFunctions::LoadProjectList(m_SavesPath);
    m_SelectedIndex = m_Projects.empty() ? -1 : 0;
    m_ErrorMessage.clear();
    m_StatusMessage = "Carregados " + std::to_string(m_Projects.size()) + " projeto(s).";

    // Default target dir is current working directory / Projects
    fs::path current = fs::current_path() / "Projects";
    std::string defaultPath = current.string();
    std::strncpy(m_NewProjectDir, defaultPath.c_str(), sizeof(m_NewProjectDir) - 1);
    m_NewProjectDir[sizeof(m_NewProjectDir) - 1] = '\0';
}

std::vector<size_t> MainView::GetFilteredProjectIndices() const {
    std::vector<size_t> indices;
    std::string lowerFilter = m_SearchFilter;
    std::transform(lowerFilter.begin(), lowerFilter.end(), lowerFilter.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    for (size_t i = 0; i < m_Projects.size(); ++i) {
        if (lowerFilter.empty()) {
            indices.push_back(i);
            continue;
        }

        std::string nameLower = m_Projects[i].name;
        std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });

        std::string pathLower = m_Projects[i].path;
        std::transform(pathLower.begin(), pathLower.end(), pathLower.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });

        if (nameLower.find(lowerFilter) != std::string::npos || pathLower.find(lowerFilter) != std::string::npos) {
            indices.push_back(i);
        }
    }
    return indices;
}

bool MainView::TriggerCreateProject(const std::string& name, const std::string& dir, const std::string& templateType) {
    m_ErrorMessage.clear();
    std::string err;
    bool ok = Functions::MainFunctions::CreateNewProject(name, dir, templateType, &err);
    if (!ok) {
        m_ErrorMessage = err;
        return false;
    }
    m_Projects = Functions::MainFunctions::LoadProjectList(m_SavesPath);
    m_SelectedIndex = 0;
    m_StatusMessage = "Projeto '" + name + "' criado com sucesso!";
    return true;
}

bool MainView::TriggerImportProject(const std::string& path) {
    m_ErrorMessage.clear();
    std::string err;
    bool ok = Functions::MainFunctions::ImportProject(path, m_Projects, &err);
    if (!ok) {
        m_ErrorMessage = err;
        return false;
    }
    m_SelectedIndex = 0;
    m_StatusMessage = "Projeto importado com sucesso!";
    return true;
}

bool MainView::TriggerRemoveProject(bool deleteFromDisk) {
    if (m_SelectedIndex < 0 || m_SelectedIndex >= static_cast<int>(m_Projects.size())) {
        m_ErrorMessage = "Nenhum projeto selecionado para remoção.";
        return false;
    }

    std::string path = m_Projects[m_SelectedIndex].path;
    std::string name = m_Projects[m_SelectedIndex].name;
    bool ok = Functions::MainFunctions::RemoveProjectFromList(path, m_Projects, deleteFromDisk);
    if (!ok) {
        m_ErrorMessage = "Falha ao remover o projeto.";
        return false;
    }

    if (m_SelectedIndex >= static_cast<int>(m_Projects.size())) {
        m_SelectedIndex = static_cast<int>(m_Projects.size()) - 1;
    }

    m_StatusMessage = "Projeto '" + name + "' removido da lista" + (deleteFromDisk ? " e do disco." : ".");
    return true;
}

void MainView::UpdateAndRender() {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);

    ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoDecoration |
                                   ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoResize |
                                   ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 16));
    ImGui::Begin("Sharp Engine - Project Hub", nullptr, windowFlags);

    RenderHeader();
    ImGui::Separator();
    ImGui::Spacing();

    RenderProjectList();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    RenderFooterActions();

    // Render Modals
    RenderCreateProjectModal();
    RenderImportProjectModal();
    RenderDeleteConfirmModal();

    ImGui::End();
    ImGui::PopStyleVar();
}

void MainView::RenderHeader() {
    // Title / Logo
    ImGui::TextColored(ImVec4(0.2f, 0.8f, 1.0f, 1.0f), "⚡ Sharp Engine");
    ImGui::SameLine();
    ImGui::TextDisabled("|  Gerenciador de Projetos (Project Hub)");

    ImGui::Spacing();

    // Buttons: + Novo Projeto, Importar
    if (ImGui::Button("+ Novo Projeto", ImVec2(140, 32))) {
        m_ShowCreateModal = true;
        m_ErrorMessage.clear();
    }
    ImGui::SameLine();
    if (ImGui::Button("Importar Projeto", ImVec2(140, 32))) {
        m_ShowImportModal = true;
        m_ErrorMessage.clear();
    }

    // Search bar aligned to right or inline
    ImGui::SameLine(ImGui::GetWindowWidth() - 320);
    ImGui::SetNextItemWidth(300);
    char searchBuf[128];
    std::strncpy(searchBuf, m_SearchFilter.c_str(), sizeof(searchBuf) - 1);
    searchBuf[sizeof(searchBuf) - 1] = '\0';
    if (ImGui::InputTextWithHint("##Search", "Filtrar projetos...", searchBuf, sizeof(searchBuf))) {
        m_SearchFilter = searchBuf;
    }
}

void MainView::RenderProjectList() {
    auto filteredIndices = GetFilteredProjectIndices();

    // Calculate height for project list leaving space for footer (~60px)
    float availableHeight = ImGui::GetContentRegionAvail().y - 65.0f;
    if (availableHeight < 100.0f) availableHeight = 100.0f;

    ImGui::BeginChild("ProjectListScroll", ImVec2(0, availableHeight), true);

    if (filteredIndices.empty()) {
        ImGui::Spacing();
        if (m_Projects.empty()) {
            ImGui::TextDisabled("Nenhum projeto registrado no momento.");
            ImGui::TextDisabled("Clique em '+ Novo Projeto' para criar seu primeiro projeto ou 'Importar Projeto'.");
        } else {
            ImGui::TextDisabled("Nenhum projeto encontrado para o filtro '%s'.", m_SearchFilter.c_str());
        }
    } else {
        for (size_t idx : filteredIndices) {
            const auto& proj = m_Projects[idx];
            bool isSelected = (m_SelectedIndex == static_cast<int>(idx));

            ImGui::PushID(static_cast<int>(idx));

            // Badge color based on template
            ImVec4 badgeColor = (proj.templateType == "3D") ? ImVec4(0.9f, 0.4f, 0.2f, 1.0f) : ImVec4(0.2f, 0.7f, 0.9f, 1.0f);

            // Card selectable block
            std::string selectableLabel = "##Card_" + std::to_string(idx);
            ImVec2 cursorPos = ImGui::GetCursorPos();

            if (ImGui::Selectable(selectableLabel.c_str(), isSelected, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0, 50))) {
                m_SelectedIndex = static_cast<int>(idx);
                if (ImGui::IsMouseDoubleClicked(0)) {
                    m_StatusMessage = "Abrindo projeto: " + proj.name;
                }
            }

            // Draw card contents inside selectable rect
            ImGui::SetCursorPos(ImVec2(cursorPos.x + 8, cursorPos.y + 6));
            ImGui::TextColored(badgeColor, "[%s]", proj.templateType.c_str());
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", proj.name.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("(v%s)", proj.engineVersion.c_str());

            ImGui::SetCursorPos(ImVec2(cursorPos.x + 8, cursorPos.y + 28));
            ImGui::TextDisabled("%s", proj.path.c_str());
            ImGui::SameLine(ImGui::GetWindowWidth() - 220);
            ImGui::TextDisabled("Modificado: %s", FormatTimestamp(proj.lastModified).c_str());

            ImGui::SetCursorPos(ImVec2(cursorPos.x, cursorPos.y + 54));
            ImGui::Separator();

            ImGui::PopID();
        }
    }

    ImGui::EndChild();
}

void MainView::RenderFooterActions() {
    bool hasSelection = (m_SelectedIndex >= 0 && m_SelectedIndex < static_cast<int>(m_Projects.size()));

    if (!hasSelection) {
        ImGui::BeginDisabled();
    }

    if (ImGui::Button("Editar / Abrir", ImVec2(120, 30))) {
        if (hasSelection) {
            m_StatusMessage = "Iniciando editor para o projeto '" + m_Projects[m_SelectedIndex].name + "'...";
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Executar", ImVec2(100, 30))) {
        if (hasSelection) {
            m_StatusMessage = "Executando o projeto '" + m_Projects[m_SelectedIndex].name + "'...";
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Remover da Lista", ImVec2(140, 30))) {
        m_ShowDeleteModal = true;
        m_DeleteFromDisk = false;
    }

    if (!hasSelection) {
        ImGui::EndDisabled();
    }

    // Status / feedback line
    ImGui::SameLine(ImGui::GetWindowWidth() - 400);
    if (!m_ErrorMessage.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Erro: %s", m_ErrorMessage.c_str());
    } else if (!m_StatusMessage.empty()) {
        ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.4f, 1.0f), "%s", m_StatusMessage.c_str());
    }
}

void MainView::RenderCreateProjectModal() {
    if (m_ShowCreateModal) {
        ImGui::OpenPopup("Criar Novo Projeto");
    }

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(520, 340));

    if (ImGui::BeginPopupModal("Criar Novo Projeto", &m_ShowCreateModal, ImGuiWindowFlags_NoResize)) {
        ImGui::Text("Configurações do Novo Projeto:");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Project Name
        ImGui::Text("Nome do Projeto:");
        ImGui::InputText("##ProjName", m_NewProjectName, sizeof(m_NewProjectName));

        ImGui::Spacing();

        // Target Directory
        ImGui::Text("Diretório de Destino:");
        ImGui::InputText("##ProjDir", m_NewProjectDir, sizeof(m_NewProjectDir));

        ImGui::Spacing();

        // Template Selection
        ImGui::Text("Modelo do Projeto (Template):");
        ImGui::RadioButton("2D (Sharp 2D Engine)", &m_NewProjectTemplate, 0);
        ImGui::SameLine();
        ImGui::RadioButton("3D (Sharp 3D Engine)", &m_NewProjectTemplate, 1);

        ImGui::Spacing();
        if (!m_ErrorMessage.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "%s", m_ErrorMessage.c_str());
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Criar & Abrir", ImVec2(130, 32))) {
            std::string tType = (m_NewProjectTemplate == 1) ? "3D" : "2D";
            if (TriggerCreateProject(m_NewProjectName, m_NewProjectDir, tType)) {
                m_ShowCreateModal = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(100, 32))) {
            m_ShowCreateModal = false;
            m_ErrorMessage.clear();
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}

void MainView::RenderImportProjectModal() {
    if (m_ShowImportModal) {
        ImGui::OpenPopup("Importar Projeto");
    }

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(500, 220));

    if (ImGui::BeginPopupModal("Importar Projeto", &m_ShowImportModal, ImGuiWindowFlags_NoResize)) {
        ImGui::Text("Selecione o arquivo 'project.sharp' ou a pasta do projeto:");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::Text("Caminho do Projeto:");
        ImGui::InputText("##ImportPath", m_ImportPath, sizeof(m_ImportPath));

        ImGui::Spacing();
        if (!m_ErrorMessage.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "%s", m_ErrorMessage.c_str());
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Importar", ImVec2(110, 32))) {
            if (TriggerImportProject(m_ImportPath)) {
                m_ShowImportModal = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(100, 32))) {
            m_ShowImportModal = false;
            m_ErrorMessage.clear();
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}

void MainView::RenderDeleteConfirmModal() {
    if (m_ShowDeleteModal) {
        ImGui::OpenPopup("Confirmar Remoção");
    }

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(450, 220));

    if (ImGui::BeginPopupModal("Confirmar Remoção", &m_ShowDeleteModal, ImGuiWindowFlags_NoResize)) {
        if (m_SelectedIndex >= 0 && m_SelectedIndex < static_cast<int>(m_Projects.size())) {
            ImGui::Text("Tem certeza que deseja remover '%s'?", m_Projects[m_SelectedIndex].name.c_str());
            ImGui::TextDisabled("Caminho: %s", m_Projects[m_SelectedIndex].path.c_str());
        } else {
            ImGui::Text("Nenhum projeto selecionado.");
        }

        ImGui::Spacing();
        ImGui::Checkbox("Também excluir arquivos permanentemente do disco", &m_DeleteFromDisk);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Confirmar Remoção", ImVec2(160, 32))) {
            TriggerRemoveProject(m_DeleteFromDisk);
            m_ShowDeleteModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(100, 32))) {
            m_ShowDeleteModal = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}

} // namespace Sharp::Interface
