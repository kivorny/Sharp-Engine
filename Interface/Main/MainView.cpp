#include "Interface/Main/MainView.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include "Engine/2D/Core/Easing.hpp"
#include <filesystem>
#include <algorithm>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <cstring>
#include <cmath>

namespace fs = std::filesystem;

namespace Sharp::Interface {

namespace {
    constexpr float TWO_PI = 6.28318530717958647692f;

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

MainView::MainView() {
    ResetIntroAnimation();
}

MainView::~MainView() {
    if (m_HubLogoID != 0) {
        ImGuiSoftwareRenderer::UnregisterTexture(m_HubLogoID);
        m_HubLogoID = 0;
    }
}

void MainView::ResetIntroAnimation() {
    m_IntroState = HubIntroState::InitialEmpty;
    m_IntroTimer = 0.0f;
    m_StateTimer = 0.0f;
    m_HeaderAlpha = 0.0f;
    m_HeaderOffsetY = -30.0f;
    m_SpinnerAngle = 0.0f;
    m_SpinnerAlpha = 0.0f;
    m_SpinnerScale = 0.0f;
    m_CardsTimer = 0.0f;
}

void MainView::SkipIntroAnimation() noexcept {
    m_IntroState = HubIntroState::Completed;
    m_HeaderAlpha = 1.0f;
    m_HeaderOffsetY = 0.0f;
    m_SpinnerAlpha = 0.0f;
    m_SpinnerScale = 0.0f;
    m_CardsTimer = 100.0f;
}

void MainView::Initialize(const std::string& savesPath) {
    m_SavesPath = savesPath;
    m_Projects = Functions::MainFunctions::LoadProjectList(m_SavesPath);
    m_SelectedIndex = m_Projects.empty() ? -1 : 0;
    m_ErrorMessage.clear();
    m_StatusMessage = "Carregados " + std::to_string(m_Projects.size()) + " projeto(s).";

    // Try loading logo for Hub header
    if (!m_HubLogo) {
        m_HubLogo = Renderer::Texture2D::LoadFromFile("Logo/logo.png");
        if (m_HubLogo && m_HubLogo->IsValid()) {
            m_HubLogoID = ImGuiSoftwareRenderer::RegisterTexture(m_HubLogo);
        }
    }

    // Default target dir: safely obtain current working directory or fallback
    std::string defaultPath = "Projects";
    std::error_code ec;
    fs::path current = fs::current_path(ec);
    if (!ec) {
        defaultPath = (current / "Projects").string();
    }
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

void MainView::Update(float deltaTime) {
    if (deltaTime < 0.0f) deltaTime = 0.0f;
    m_IntroTimer += deltaTime;
    m_StateTimer += deltaTime;

    const float headerDuration = 0.5f;
    const float spinnerDuration = 0.6f;

    switch (m_IntroState) {
        case HubIntroState::InitialEmpty: {
            m_HeaderAlpha = 0.0f;
            m_HeaderOffsetY = -30.0f;
            m_SpinnerAlpha = 0.0f;
            m_SpinnerScale = 0.0f;
            if (m_StateTimer >= 0.1f) {
                m_IntroState = HubIntroState::HeaderEnter;
                m_StateTimer = 0.0f;
            }
            break;
        }

        case HubIntroState::HeaderEnter: {
            float t = std::clamp(m_StateTimer / headerDuration, 0.0f, 1.0f);
            float ease = Core::Easing::EaseOutQuad(t);
            m_HeaderAlpha = ease;
            m_HeaderOffsetY = -30.0f * (1.0f - ease);

            if (m_StateTimer >= headerDuration) {
                m_HeaderAlpha = 1.0f;
                m_HeaderOffsetY = 0.0f;
                m_IntroState = HubIntroState::LoadingSpinner;
                m_StateTimer = 0.0f;
            }
            break;
        }

        case HubIntroState::LoadingSpinner: {
            m_HeaderAlpha = 1.0f;
            m_HeaderOffsetY = 0.0f;

            // Animate continuous rotation
            m_SpinnerAngle += deltaTime * 5.0f;
            if (m_SpinnerAngle >= TWO_PI) m_SpinnerAngle -= TWO_PI;

            // Fade in first half, fade out second half
            float halfDur = spinnerDuration * 0.5f;
            if (m_StateTimer < halfDur) {
                float t = std::clamp(m_StateTimer / halfDur, 0.0f, 1.0f);
                m_SpinnerAlpha = Core::Easing::EaseOutQuad(t);
                m_SpinnerScale = Core::Easing::EaseOutQuad(t);
            } else {
                float t = std::clamp((m_StateTimer - halfDur) / halfDur, 0.0f, 1.0f);
                m_SpinnerAlpha = 1.0f - Core::Easing::EaseOutQuad(t);
                m_SpinnerScale = 1.0f - 0.3f * Core::Easing::EaseOutQuad(t);
            }

            if (m_StateTimer >= spinnerDuration) {
                m_SpinnerAlpha = 0.0f;
                m_SpinnerScale = 0.0f;
                m_IntroState = HubIntroState::CardsStaggerEnter;
                m_StateTimer = 0.0f;
                m_CardsTimer = 0.0f;
            }
            break;
        }

        case HubIntroState::CardsStaggerEnter: {
            m_HeaderAlpha = 1.0f;
            m_HeaderOffsetY = 0.0f;
            m_SpinnerAlpha = 0.0f;
            m_SpinnerScale = 0.0f;

            m_CardsTimer += deltaTime;
            size_t count = m_Projects.size();
            float totalStaggerDuration = (count > 0 ? (count - 1) * 0.08f : 0.0f) + 0.45f;

            if (m_CardsTimer >= totalStaggerDuration) {
                m_IntroState = HubIntroState::Completed;
            }
            break;
        }

        case HubIntroState::Completed: {
            m_HeaderAlpha = 1.0f;
            m_HeaderOffsetY = 0.0f;
            m_SpinnerAlpha = 0.0f;
            m_SpinnerScale = 0.0f;
            m_CardsTimer += deltaTime;
            break;
        }
    }
}

void MainView::UpdateAndRender() {
    ImGuiIO& io = ImGui::GetIO();
    UpdateAndRender(io.DeltaTime > 0.0f ? io.DeltaTime : (1.0f / 60.0f));
}

void MainView::UpdateAndRender(float deltaTime) {
    Update(deltaTime);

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

void MainView::RenderOrbitingDotsSpinner(const ImVec2& center, float radius, float alpha, float scale) {
    if (alpha <= 0.001f || scale <= 0.001f) return;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const int numDots = 8;
    float currentRadius = radius * scale;

    for (int i = 0; i < numDots; ++i) {
        float angle = m_SpinnerAngle + static_cast<float>(i) * (TWO_PI / static_cast<float>(numDots));
        float x = center.x + currentRadius * std::cos(angle);
        float y = center.y + currentRadius * std::sin(angle);

        // Dot fade variation along orbit
        float trailFade = 0.35f + 0.65f * (static_cast<float>(i + 1) / static_cast<float>(numDots));
        float dotAlpha = alpha * trailFade;
        float dotRadius = 3.5f * scale;

        ImU32 dotColor = IM_COL32(50, 180, 255, static_cast<int>(dotAlpha * 255.0f));
        drawList->AddCircleFilled(ImVec2(x, y), dotRadius, dotColor, 12);
    }
}

void MainView::RenderHeader() {
    float alpha = m_HeaderAlpha;
    float offsetY = m_HeaderOffsetY;

    // Apply animated header offset
    ImVec2 currentCursor = ImGui::GetCursorPos();
    ImGui::SetCursorPos(ImVec2(currentCursor.x, currentCursor.y + offsetY));

    // Optional mini mascot logo
    if (m_HubLogoID != 0) {
        ImGui::Image(m_HubLogoID, ImVec2(24, 24), ImVec2(0, 0), ImVec2(1, 1), ImVec4(1.0f, 1.0f, 1.0f, alpha));
        ImGui::SameLine();
    }

    // Title / Logo
    ImGui::TextColored(ImVec4(0.2f, 0.8f, 1.0f, alpha), "⚡ Sharp Engine");
    ImGui::SameLine();
    ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.65f, alpha), "|  Gerenciador de Projetos (Project Hub)");

    ImGui::Spacing();

    // Buttons: + Novo Projeto, Importar
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);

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

    ImGui::PopStyleVar();
}

void MainView::RenderProjectList() {
    auto filteredIndices = GetFilteredProjectIndices();

    // Calculate height for project list leaving space for footer (~60px)
    float availableHeight = ImGui::GetContentRegionAvail().y - 65.0f;
    if (availableHeight < 100.0f) availableHeight = 100.0f;

    ImGui::BeginChild("ProjectListScroll", ImVec2(0, availableHeight), true);

    // If in LoadingSpinner state or InitialEmpty, render centered spinner
    if (m_IntroState == HubIntroState::InitialEmpty || m_IntroState == HubIntroState::HeaderEnter || m_IntroState == HubIntroState::LoadingSpinner) {
        ImVec2 listCenter(
            ImGui::GetWindowPos().x + ImGui::GetWindowWidth() * 0.5f,
            ImGui::GetWindowPos().y + availableHeight * 0.5f
        );

        if (m_SpinnerAlpha > 0.001f) {
            RenderOrbitingDotsSpinner(listCenter, 22.0f, m_SpinnerAlpha, m_SpinnerScale);
        }
    } else {
        if (filteredIndices.empty()) {
            ImGui::Spacing();
            if (m_Projects.empty()) {
                ImGui::TextDisabled("Nenhum projeto registrado no momento.");
                ImGui::TextDisabled("Clique em '+ Novo Projeto' para criar seu primeiro projeto ou 'Importar Projeto'.");
            } else {
                ImGui::TextDisabled("Nenhum projeto encontrado para o filtro '%s'.", m_SearchFilter.c_str());
            }
        } else {
            for (size_t visualIndex = 0; visualIndex < filteredIndices.size(); ++visualIndex) {
                size_t idx = filteredIndices[visualIndex];
                const auto& proj = m_Projects[idx];
                bool isSelected = (m_SelectedIndex == static_cast<int>(idx));

                // Sequential / Staggered Card Animation:
                // delay = index * 0.08f
                // cardAlpha = EaseOutQuad(progress)
                // cardScale = EaseOutBack(progress) from 0.7 to 1.0
                float delay = static_cast<float>(visualIndex) * 0.08f;
                float cardProgress = 1.0f;
                float cardAlpha = 1.0f;
                float cardScale = 1.0f;

                if (m_IntroState == HubIntroState::CardsStaggerEnter) {
                    if (m_CardsTimer < delay) {
                        continue; // Not yet visible
                    }
                    float cardTime = m_CardsTimer - delay;
                    const float cardAnimDuration = 0.35f;
                    cardProgress = std::clamp(cardTime / cardAnimDuration, 0.0f, 1.0f);
                    cardAlpha = Core::Easing::EaseOutQuad(cardProgress);
                    float easeBack = Core::Easing::EaseOutBack(cardProgress, 1.2f);
                    cardScale = 0.7f + 0.3f * easeBack;
                }

                ImGui::PushID(static_cast<int>(idx));
                ImGui::PushStyleVar(ImGuiStyleVar_Alpha, cardAlpha);

                // Badge color based on template
                ImVec4 badgeColor = (proj.templateType == "3D") ? ImVec4(0.9f, 0.4f, 0.2f, cardAlpha) : ImVec4(0.2f, 0.7f, 0.9f, cardAlpha);

                // Card selectable block
                std::string selectableLabel = "##Card_" + std::to_string(idx);
                ImVec2 cursorPos = ImGui::GetCursorPos();

                // Horizontal shift based on card scale for pop effect
                float indentX = (1.0f - std::min(cardScale, 1.0f)) * 20.0f;
                ImGui::SetCursorPos(ImVec2(cursorPos.x + indentX, cursorPos.y));

                if (ImGui::Selectable(selectableLabel.c_str(), isSelected, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0, 50))) {
                    m_SelectedIndex = static_cast<int>(idx);
                    if (ImGui::IsMouseDoubleClicked(0)) {
                        m_StatusMessage = "Abrindo projeto: " + proj.name;
                    }
                }

                // Draw card contents inside selectable rect
                ImGui::SetCursorPos(ImVec2(cursorPos.x + indentX + 8, cursorPos.y + 6));
                ImGui::TextColored(badgeColor, "[%s]", proj.templateType.c_str());
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, cardAlpha), "%s", proj.name.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("(v%s)", proj.engineVersion.c_str());

                ImGui::SetCursorPos(ImVec2(cursorPos.x + indentX + 8, cursorPos.y + 28));
                ImGui::TextDisabled("%s", proj.path.c_str());
                ImGui::SameLine(ImGui::GetWindowWidth() - 220);
                ImGui::TextDisabled("Modificado: %s", FormatTimestamp(proj.lastModified).c_str());

                ImGui::SetCursorPos(ImVec2(cursorPos.x, cursorPos.y + 54));
                ImGui::Separator();

                ImGui::PopStyleVar();
                ImGui::PopID();
            }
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
