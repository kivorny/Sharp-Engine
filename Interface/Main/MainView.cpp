#include "Interface/Main/MainView.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include "Engine/2D/Core/Easing.hpp"
#include "Engine/Platform/AndroidAssetManager.hpp"
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <cstring>
#include <cmath>
#include <cfloat>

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
        ss << std::put_time(&tm, "%d/%m/%Y %H:%M");
        return ss.str();
    }
}

MainView::MainView() {
    ResetIntroAnimation();
}

MainView::~MainView() {
    ClearProjectIconCache();
    if (m_HubLogoID != 0) {
        ImGuiSoftwareRenderer::UnregisterTexture(m_HubLogoID);
        m_HubLogoID = 0;
    }
}

void MainView::ClearProjectIconCache() {
    for (const auto& [path, id] : m_ProjectIconIDs) {
        if (id != 0) {
            ImGuiSoftwareRenderer::UnregisterTexture(id);
        }
    }
    m_ProjectIconIDs.clear();
    m_ProjectIconTextures.clear();
}

ImTextureID MainView::GetOrLoadProjectIconID(const std::string& projectPath) {
    auto it = m_ProjectIconIDs.find(projectPath);
    if (it != m_ProjectIconIDs.end()) {
        return it->second;
    }

    std::error_code ec;
    fs::path iconPath = fs::path(projectPath) / "icon.png";
    if (fs::exists(iconPath, ec)) {
        auto texture = Renderer::Texture2D::LoadFromFile(iconPath.string());
        if (texture && texture->IsValid()) {
            ImTextureID id = ImGuiSoftwareRenderer::RegisterTexture(texture);
            m_ProjectIconTextures[projectPath] = texture;
            m_ProjectIconIDs[projectPath] = id;
            return id;
        }
    }

    return m_HubLogoID;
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

void MainView::ToggleFavorite(const std::string& projectPath) {
    auto it = std::find(m_FavoritePaths.begin(), m_FavoritePaths.end(), projectPath);
    if (it != m_FavoritePaths.end()) {
        m_FavoritePaths.erase(it);
    } else {
        m_FavoritePaths.push_back(projectPath);
    }
}

bool MainView::IsFavorite(const std::string& projectPath) const {
    return std::find(m_FavoritePaths.begin(), m_FavoritePaths.end(), projectPath) != m_FavoritePaths.end();
}

void MainView::Initialize(const std::string& savesPath) {
    ClearProjectIconCache();
    m_SavesPath = savesPath;
    m_Projects = Functions::MainFunctions::LoadProjectList(m_SavesPath);
    m_SelectedIndex = m_Projects.empty() ? -1 : 0;
    m_ErrorMessage.clear();
    m_StatusMessage = "Carregados " + std::to_string(m_Projects.size()) + " projeto(s).";
    LoadHubSettings();

    // Hub logo: transparent cut-out (only the S with the panther inside),
    // falling back to the boxed logo when it is unavailable.
    if (!m_HubLogo) {
        const char* logoCandidates[] = {
            "Logo/logo-transparent.png", "logo-transparent.png", "Logo/logo.png",
        };
        for (const char* path : logoCandidates) {
            m_HubLogo = Renderer::Texture2D::LoadFromFile(path);
            if (m_HubLogo && m_HubLogo->IsValid()) break;
        }
        if (m_HubLogo && m_HubLogo->IsValid()) {
            m_HubLogoID = ImGuiSoftwareRenderer::RegisterTexture(m_HubLogo);
        }
    }

    // Default target dir: Documents/Sharp Projects
    std::string defaultPath = Functions::MainFunctions::GetDefaultProjectsDirectory();
    std::strncpy(m_NewProjectDir, defaultPath.c_str(), sizeof(m_NewProjectDir) - 1);
    m_NewProjectDir[sizeof(m_NewProjectDir) - 1] = '\0';
}

void MainView::OpenRenameModal(bool open) {
    m_ShowRenameModal = open;
    if (open && m_SelectedIndex >= 0 && m_SelectedIndex < static_cast<int>(m_Projects.size())) {
        std::strncpy(m_RenameProjectName, m_Projects[m_SelectedIndex].name.c_str(), sizeof(m_RenameProjectName) - 1);
        m_RenameProjectName[sizeof(m_RenameProjectName) - 1] = '\0';
    }
}

std::vector<size_t> MainView::GetFilteredProjectIndices() const {
    std::vector<size_t> indices;
    std::string lowerFilter = m_SearchFilter;
    std::transform(lowerFilter.begin(), lowerFilter.end(), lowerFilter.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    for (size_t i = 0; i < m_Projects.size(); ++i) {
        const auto& proj = m_Projects[i];

        if (lowerFilter.empty()) {
            indices.push_back(i);
            continue;
        }

        std::string nameLower = proj.name;
        std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });

        std::string pathLower = proj.path;
        std::transform(pathLower.begin(), pathLower.end(), pathLower.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });

        if (nameLower.find(lowerFilter) != std::string::npos || pathLower.find(lowerFilter) != std::string::npos) {
            indices.push_back(i);
        }
    }

    // Sort indices according to m_SortMode
    std::sort(indices.begin(), indices.end(), [&](size_t a, size_t b) {
        const auto& projA = m_Projects[a];
        const auto& projB = m_Projects[b];

        // Favorite items always prioritized at the top
        bool favA = IsFavorite(projA.path);
        bool favB = IsFavorite(projB.path);
        if (favA != favB) {
            return favA > favB;
        }

        if (m_SortMode == ProjectSortMode::Name) {
            return projA.name < projB.name;
        }
        // Default: ProjectSortMode::LastModified
        return projA.lastModified > projB.lastModified;
    });

    return indices;
}

bool MainView::TriggerCreateProject(const std::string& name, const std::string& dir) {
    return TriggerCreateProject(name, dir, "2D + 3D");
}

bool MainView::TriggerCreateProject(const std::string& name, const std::string& dir, const std::string& templateType) {
    m_ErrorMessage.clear();
    std::string err;
    bool ok = Functions::MainFunctions::CreateNewProject(name, dir, templateType, &err);
    if (!ok) {
        m_ErrorMessage = err;
        return false;
    }
    ClearProjectIconCache();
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
    ClearProjectIconCache();
    m_SelectedIndex = 0;
    m_StatusMessage = "Projeto importado com sucesso!";
    return true;
}

bool MainView::TriggerRenameProject(const std::string& newName) {
    if (m_SelectedIndex < 0 || m_SelectedIndex >= static_cast<int>(m_Projects.size())) {
        m_ErrorMessage = "Nenhum projeto selecionado para renomear.";
        return false;
    }

    std::string err;
    if (!Functions::MainFunctions::ValidateProjectName(newName, &err)) {
        m_ErrorMessage = err;
        return false;
    }

    auto& proj = m_Projects[m_SelectedIndex];
    proj.name = newName;
    proj.lastModified = Functions::MainFunctions::GetCurrentTimestamp();

    // Update project.sharp on disk if present
    std::error_code ec;
    fs::path pSharp = fs::path(proj.path) / "project.sharp";
    if (fs::exists(pSharp, ec)) {
        std::ofstream pf(pSharp, std::ios::trunc);
        if (pf.is_open()) {
            pf << proj.Serialize();
            pf.close();
        }
    }

    Functions::MainFunctions::SaveProjectList(m_Projects, m_SavesPath);
    m_StatusMessage = "Projeto renomeado com sucesso para '" + newName + "'.";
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

    ClearProjectIconCache();
    if (m_SelectedIndex >= static_cast<int>(m_Projects.size())) {
        m_SelectedIndex = static_cast<int>(m_Projects.size()) - 1;
    }

    m_StatusMessage = "Projeto '" + name + "' removido da lista" + (deleteFromDisk ? " e do disco." : ".");
    return true;
}

bool MainView::TriggerOpenProject(int index) {
    int target = (index >= 0) ? index : m_SelectedIndex;
    if (target == -1 && !m_Projects.empty()) {
        target = 0;
    }
    if (target < 0 || target >= static_cast<int>(m_Projects.size())) {
        m_ErrorMessage = "Nenhum projeto selecionado para abrir.";
        return false;
    }
    m_SelectedIndex = target;
    m_ErrorMessage.clear();
    m_StatusMessage = "Abrindo projeto: " + m_Projects[target].name;
    m_ProjectToOpenPath = m_Projects[target].path;
    m_HasProjectToOpen = true;
    return true;
}

bool MainView::TriggerRunProject(int index) {
    int target = (index >= 0) ? index : m_SelectedIndex;
    if (target < 0 || target >= static_cast<int>(m_Projects.size())) {
        m_ErrorMessage = "Nenhum projeto selecionado para executar.";
        return false;
    }
    m_SelectedIndex = target;
    m_ErrorMessage.clear();
    m_StatusMessage = "Executando o projeto: " + m_Projects[target].name;
    return true;
}

size_t MainView::TriggerScanProjects() {
    m_ErrorMessage.clear();
    ClearProjectIconCache();
    size_t discovered = Functions::MainFunctions::ScanProjectsDirectory(
        m_Projects,
        Functions::MainFunctions::GetDefaultProjectsDirectory(),
        m_SavesPath
    );
    if (discovered > 0) {
        m_StatusMessage = "Sincronizado! " + std::to_string(discovered) + " novo(s) projeto(s) detectado(s).";
    } else {
        m_StatusMessage = "Pasta de projetos verificada. Todos os projetos já estão sincronizados.";
    }
    return discovered;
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

            m_SpinnerAngle += deltaTime * 5.0f;
            if (m_SpinnerAngle >= TWO_PI) m_SpinnerAngle -= TWO_PI;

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

    // Pure black, exactly the logo background; silver text, eye-blue accents
    ImGui::PushStyleColor(ImGuiCol_WindowBg,          ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg,           ImVec4(0.027f, 0.031f, 0.043f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_PopupBg,           ImVec4(0.039f, 0.047f, 0.067f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Text,              ImVec4(0.922f, 0.941f, 0.973f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled,      ImVec4(0.471f, 0.522f, 0.604f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border,            ImVec4(0.145f, 0.165f, 0.200f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Button,            ImVec4(0.063f, 0.075f, 0.102f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,     ImVec4(0.090f, 0.110f, 0.149f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,      ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg,           ImVec4(0.063f, 0.075f, 0.102f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,    ImVec4(0.090f, 0.110f, 0.149f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive,     ImVec4(0.078f, 0.098f, 0.137f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg,       ImVec4(0.0f, 0.0f, 0.0f, 0.40f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab,     ImVec4(0.145f, 0.165f, 0.200f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, ImVec4(0.145f, 0.388f, 0.922f, 0.90f));

    float scale = (io.FontGlobalScale > 0.0f) ? io.FontGlobalScale : 1.0f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,   12.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding,  16.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,  16.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 10.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize,  10.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,  ImVec2(16.0f * scale, 14.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,    ImVec2(10.0f * scale, 10.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,   ImVec2(14.0f * scale, 10.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize,  1.0f);

    ImGui::Begin("Sharp Engine - Project Hub", nullptr, windowFlags);

    float windowWidth = ImGui::GetWindowWidth();
    float windowHeight = ImGui::GetWindowHeight();
    float effectiveWidth = windowWidth / scale;
    bool isPortrait = (windowWidth < windowHeight);

    // Dynamic breakpoint detection normalized by font scale
    bool isUltraCompact = (effectiveWidth < 460.0f) || (isPortrait && windowWidth < 600.0f);
    bool isCompact = (effectiveWidth < 740.0f) || (isPortrait && windowWidth < 900.0f);

    // 1. Top Header: Logo + "SHARP ENGINE" + "v0.1.0-alpha" + sleek search bar on the right
    RenderTopHeader(windowWidth, isUltraCompact, isCompact);

    ImGui::Spacing();

    // 2. Main Body Layout: Left/Center Project List + Right Action Sidebar
    float footerHeightReserved = 32.0f * scale;
    float availableHeight = ImGui::GetContentRegionAvail().y - footerHeightReserved;
    if (availableHeight < 100.0f * scale) availableHeight = 100.0f * scale;

    float totalAvailW = ImGui::GetContentRegionAvail().x;
    float spacingX = ImGui::GetStyle().ItemSpacing.x;

    // Sidebar width: compact adapts, ultra compact collapses or stacks
    float sidebarW = isUltraCompact ? totalAvailW : 260.0f * scale;
    float listW = isUltraCompact ? totalAvailW : (totalAvailW - sidebarW - spacingX);

    if (isUltraCompact) {
        // Ultra-compact mode: Project list on top, quick actions below in balanced 2-column grid
        float btnH = std::max(52.0f * scale, ImGui::GetFrameHeight() * 1.55f);
        float spacingY = ImGui::GetStyle().ItemSpacing.y;
        float padY = 6.0f * scale;
        // In 2-column layout, sidebar has 2 rows of buttons (4 essential actions):
        float sidebarNeededH = 2.0f * btnH + 1.0f * spacingY + (padY * 2.0f) + 4.0f * scale;
        sidebarNeededH = std::min(sidebarNeededH, availableHeight * 0.40f);
        float listH = availableHeight - sidebarNeededH - spacingX;
        if (listH < 80.0f * scale) listH = 80.0f * scale;

        RenderProjectList(listW, listH, isUltraCompact, isCompact);
        ImGui::Spacing();
        RenderRightActionSidebar(sidebarW, sidebarNeededH, scale, isUltraCompact);
    } else {
        RenderProjectList(listW, availableHeight, isUltraCompact, isCompact);
        ImGui::SameLine();
        RenderRightActionSidebar(sidebarW, availableHeight, scale, isUltraCompact);
    }

    ImGui::Spacing();
    RenderBottomStatusBar(isUltraCompact, isCompact);

    // Render Modals
    RenderCreateProjectModal();
    RenderImportProjectModal();
    RenderRenameProjectModal();
    RenderDeleteConfirmModal();
    RenderSettingsModal();

    ImGui::End();
    ImGui::PopStyleVar(12);
    ImGui::PopStyleColor(15);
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

        float trailFade = 0.35f + 0.65f * (static_cast<float>(i + 1) / static_cast<float>(numDots));
        float dotAlpha = alpha * trailFade;
        float dotRadius = 4.0f * scale;

        ImU32 dotColor = IM_COL32(37, 99, 235, static_cast<int>(dotAlpha * 255.0f));
        drawList->AddCircleFilled(ImVec2(x, y), dotRadius, dotColor, 16);
    }
}

void MainView::RenderTopHeader(float /*windowWidth*/, bool isUltraCompact, bool isCompact) {
    float alpha = m_HeaderAlpha;
    float offsetY = m_HeaderOffsetY;
    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;

    ImVec2 currentCursor = ImGui::GetCursorPos();
    ImGui::SetCursorPos(ImVec2(currentCursor.x, currentCursor.y + offsetY));

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 screenPos = ImGui::GetCursorScreenPos();
    float headerH = std::max(88.0f * fontScale, ImGui::GetFrameHeight() * 2.4f);
    float availW = ImGui::GetContentRegionAvail().x;
    ImVec2 headerEnd(screenPos.x + availW, screenPos.y + headerH);

    // No panel: the header sits directly on the logo's pure black.
    // Silver hairline under it, with a short eye-blue facet segment.
    dl->AddLine(
        ImVec2(screenPos.x, headerEnd.y - 1.0f),
        ImVec2(headerEnd.x, headerEnd.y - 1.0f),
        IM_COL32(235, 240, 248, static_cast<int>(36 * alpha)), 1.0f);
    dl->AddLine(
        ImVec2(screenPos.x, headerEnd.y - 1.0f),
        ImVec2(screenPos.x + 72.0f * fontScale, headerEnd.y - 1.0f),
        IM_COL32(37, 99, 235, static_cast<int>(230 * alpha)), 2.5f);

    float padX = 16.0f * fontScale;
    float contentY = screenPos.y + (headerH - ImGui::GetTextLineHeight()) * 0.5f;
    ImGui::SetCursorScreenPos(ImVec2(screenPos.x + padX, contentY));

    // Logo icon
    float iconSize = 68.0f * fontScale;
    if (m_HubLogoID != 0) {
        const ImVec2 iconPos = ImGui::GetCursorScreenPos();
        float iconY = screenPos.y + (headerH - iconSize) * 0.5f;
        // Transparent logo: only the S with the panther, no image box.
        dl->AddImage(m_HubLogoID,
            ImVec2(iconPos.x, iconY), ImVec2(iconPos.x + iconSize, iconY + iconSize),
            ImVec2(0, 0), ImVec2(1, 1),
            IM_COL32(255, 255, 255, static_cast<int>(255 * alpha)));
        ImGui::Dummy(ImVec2(iconSize, iconSize));
        ImGui::SameLine(0, 14.0f * fontScale);
    }

    // Wordmark like the splash: SHARP in silver, ENGINE in the blue of the eye
    {
        ImFont* font = ImGui::GetFont();
        float titleFs = ImGui::GetFontSize() * 1.5f;
        ImVec2 sharpSize = font->CalcTextSizeA(titleFs, FLT_MAX, 0.0f, "SHARP");
        ImVec2 engineSize = isUltraCompact ? ImVec2(0.0f, sharpSize.y)
            : font->CalcTextSizeA(titleFs, FLT_MAX, 0.0f, "ENGINE");
        float wordGap = isUltraCompact ? 0.0f : titleFs * 0.38f;
        ImVec2 tPos = ImGui::GetCursorScreenPos();
        tPos.y = screenPos.y + (headerH - sharpSize.y) * 0.5f;
        dl->AddText(font, titleFs, tPos,
                    IM_COL32(235, 240, 248, static_cast<int>(255 * alpha)), "SHARP");
        if (!isUltraCompact) {
            dl->AddText(font, titleFs,
                        ImVec2(tPos.x + sharpSize.x + wordGap, tPos.y),
                        IM_COL32(96, 165, 250, static_cast<int>(255 * alpha)), "ENGINE");
        }
        ImGui::SetCursorScreenPos(ImVec2(tPos.x, tPos.y));
        ImGui::Dummy(ImVec2(sharpSize.x + wordGap + engineSize.x, sharpSize.y));
    }

    if (!isUltraCompact) {
        ImGui::SameLine(0, 8.0f * fontScale);
        // Version badge — small rounded rect behind it
        ImVec2 badgePos = ImGui::GetCursorScreenPos();
        const char* verText = "v0.1.0-alpha";
        ImVec2 verSize = ImGui::CalcTextSize(verText);
        float bPad = 5.0f * fontScale;
        float bY = screenPos.y + (headerH - verSize.y) * 0.5f;
        dl->AddRect(
            ImVec2(badgePos.x - bPad, bY - 2.0f * fontScale),
            ImVec2(badgePos.x + verSize.x + bPad, bY + verSize.y + 2.0f * fontScale),
            IM_COL32(235, 240, 248, static_cast<int>(64 * alpha)), 999.0f, 0, 1.0f);
        ImGui::SetCursorPosY(currentCursor.y + offsetY + (headerH - verSize.y) * 0.5f);
        ImGui::TextColored(ImVec4(0.471f, 0.522f, 0.604f, alpha * 0.90f), "%s", verText);
    }

    // Right-aligned: sort button + search bar
    char searchBuf[128];
    std::strncpy(searchBuf, m_SearchFilter.c_str(), sizeof(searchBuf) - 1);
    searchBuf[sizeof(searchBuf) - 1] = '\0';

    bool hasSearch = !m_SearchFilter.empty();
    float clearBtnW = hasSearch ? (26.0f * fontScale) : 0.0f;
    float sortBtnW = (!isUltraCompact && !isCompact) ? (108.0f * fontScale) : 0.0f;

    float desiredSearchW = isUltraCompact ? (110.0f * fontScale) : (isCompact ? 170.0f * fontScale : 250.0f * fontScale);
    float gearBtnW = ImGui::GetFrameHeight(); // settings gear, beside the search bar
    float rightGroupTotalW = desiredSearchW + (hasSearch ? (clearBtnW + 4.0f * fontScale) : 0.0f) + (sortBtnW > 0.0f ? sortBtnW + 8.0f * fontScale : 0.0f) + gearBtnW + 8.0f * fontScale;
    float rightStartX = headerEnd.x - rightGroupTotalW - padX;

    float inputY = currentCursor.y + offsetY + (headerH - ImGui::GetFrameHeight()) * 0.5f;

    if (rightStartX > ImGui::GetCursorPosX() + 8.0f * fontScale) {
        ImGui::SameLine(rightStartX - screenPos.x);
    } else {
        ImGui::SameLine(0, 8.0f * fontScale);
    }
    ImGui::SetCursorPosY(inputY);

    if (sortBtnW > 0.0f) {
        const char* sortLabel = (m_SortMode == ProjectSortMode::LastModified) ? "Mais recente" : "Nome";
        if (ImGui::Button(sortLabel, ImVec2(sortBtnW, ImGui::GetFrameHeight()))) {
            m_SortMode = (m_SortMode == ProjectSortMode::LastModified) ? ProjectSortMode::Name : ProjectSortMode::LastModified;
        }
        ImGui::SameLine(0, 8.0f * fontScale);
    }

    float searchW = std::clamp(desiredSearchW, 70.0f * fontScale, desiredSearchW);
    ImGui::SetNextItemWidth(searchW);
    const char* searchHint = isUltraCompact ? "Buscar..." : "  Buscar projetos...";
    if (ImGui::InputTextWithHint("##HeaderSearch", searchHint, searchBuf, sizeof(searchBuf))) {
        m_SearchFilter = searchBuf;
    }
    if (hasSearch) {
        ImGui::SameLine(0, 4.0f * fontScale);
        if (ImGui::Button("X##ClearSearch", ImVec2(clearBtnW, ImGui::GetFrameHeight()))) {
            m_SearchFilter.clear();
        }
    }

    // Settings gear, right beside the search bar
    ImGui::SameLine(0, 8.0f * fontScale);
    {
        ImVec2 gearPos = ImGui::GetCursorScreenPos();
        if (ImGui::Button("##SettingsGear", ImVec2(gearBtnW, ImGui::GetFrameHeight()))) {
            m_ShowSettingsModal = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Configurações");
        // Drawn gear: silver ring + teeth, eye-blue center
        ImVec2 c(gearPos.x + gearBtnW * 0.5f, gearPos.y + ImGui::GetFrameHeight() * 0.5f);
        float rOut = gearBtnW * 0.30f;
        float rIn = gearBtnW * 0.17f;
        ImU32 silver = IM_COL32(235, 240, 248, static_cast<int>(230 * alpha));
        for (int i = 0; i < 8; ++i) {
            float a = i * (TWO_PI / 8.0f);
            ImVec2 p1(c.x + std::cos(a) * rIn, c.y + std::sin(a) * rIn);
            ImVec2 p2(c.x + std::cos(a) * rOut, c.y + std::sin(a) * rOut);
            dl->AddLine(p1, p2, silver, std::max(2.0f, gearBtnW * 0.07f));
        }
        dl->AddCircle(c, rIn, silver, 24, std::max(2.0f, gearBtnW * 0.07f));
        dl->AddCircleFilled(c, gearBtnW * 0.06f,
                            IM_COL32(96, 165, 250, static_cast<int>(255 * alpha)), 12);
    }

    ImGui::SetCursorScreenPos(ImVec2(screenPos.x, headerEnd.y + 8.0f * fontScale));
    ImGui::PopStyleVar();
}

void MainView::RenderEmptyState(bool isUltraCompact) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 avail = ImGui::GetContentRegionAvail();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;

    float boxW = avail.x;
    float boxH = std::max(220.0f * fontScale, avail.y - 4.0f * fontScale);
    ImVec2 boxEnd(pos.x + boxW, pos.y + boxH);

    if (m_Projects.empty()) {
        // ── centered layout ──────────────────────────────────────────────────
        float cx = pos.x + boxW * 0.5f;
        float topY = pos.y + (isUltraCompact ? 20.0f : 32.0f) * fontScale;

        // Large diamond / logo accent
        float logoR = isUltraCompact ? 48.0f * fontScale : 68.0f * fontScale;
        ImVec2 logoCenter(cx, topY + logoR);

        // Faint silver breath behind the panther, nothing else.
        for (int i = 8; i >= 1; --i) {
            dl->AddCircleFilled(logoCenter, logoR * (0.9f + i * 0.16f),
                                IM_COL32(235, 240, 248, 3), 48);
        }

        if (m_HubLogoID != 0) {
            float ls = logoR * 2.1f;
            dl->AddImage(m_HubLogoID,
                ImVec2(logoCenter.x - ls * 0.5f, logoCenter.y - ls * 0.5f),
                ImVec2(logoCenter.x + ls * 0.5f, logoCenter.y + ls * 0.5f),
                ImVec2(0,0), ImVec2(1,1), IM_COL32(255,255,255,255));
        } else {
            // "S" letter fallback
            const char* tag = "S";
            ImVec2 ts = ImGui::CalcTextSize(tag);
            dl->AddText(ImVec2(logoCenter.x - ts.x * 0.5f, logoCenter.y - ts.y * 0.5f),
                        IM_COL32(96, 165, 250, 220), tag);
        }

        // Welcome title
        float titleY = logoCenter.y + logoR + 14.0f * fontScale;
        const char* welcomeText = "Bem-vindo à Sharp Engine";
        ImFont* hubFont = ImGui::GetFont();
        float titleFs = ImGui::GetFontSize() * (isUltraCompact ? 1.45f : 1.85f);
        ImVec2 titleSize = hubFont->CalcTextSizeA(titleFs, FLT_MAX, 0.0f, welcomeText);
        dl->AddText(hubFont, titleFs, ImVec2(cx - titleSize.x * 0.5f, titleY),
                    IM_COL32(235, 240, 248, 250), welcomeText);

        // Subtitle
        float subY = titleY + titleSize.y + 10.0f * fontScale;
        const char* subText = isUltraCompact ? "Crie seu primeiro projeto." : "Crie ou importe um projeto para começar.";
        float subFs = ImGui::GetFontSize() * 1.15f;
        ImVec2 subSize = hubFont->CalcTextSizeA(subFs, FLT_MAX, 0.0f, subText);
        dl->AddText(hubFont, subFs, ImVec2(cx - subSize.x * 0.5f, subY),
                    IM_COL32(128, 140, 162, 220), subText);

        // Buttons below
        float btnY = subY + subSize.y + 28.0f * fontScale;
        float btnH_px = std::max(58.0f * fontScale, ImGui::GetFrameHeight() * 1.6f);
        float btnW = isUltraCompact ? (boxW - 32.0f * fontScale) : (260.0f * fontScale);
        float gap = 16.0f * fontScale;
        float totalBtnW = isUltraCompact ? btnW : (btnW * 2.0f + gap);
        float btnStartX = cx - totalBtnW * 0.5f;

        ImGui::SetCursorScreenPos(ImVec2(btnStartX, btnY));

        // Primary CTA: Criar Projeto
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.114f, 0.306f, 0.847f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text,          ImVec4(0.922f, 0.941f, 0.973f, 1.0f));
        if (ImGui::Button("+ Novo Projeto", ImVec2(btnW, btnH_px))) {
            m_ShowCreateModal = true;
            m_ErrorMessage.clear();
        }
        ImGui::PopStyleColor(4);

        // Secondary CTA: Importar
        if (isUltraCompact) {
            ImGui::Spacing();
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (boxW - btnW) * 0.5f - ImGui::GetWindowPos().x + pos.x - ImGui::GetWindowPos().x);
            // Recalc for ultra compact
            ImGui::SetCursorScreenPos(ImVec2(btnStartX, ImGui::GetCursorScreenPos().y));
        } else {
            ImGui::SameLine(0, gap);
        }
        if (ImGui::Button("Importar Projeto", ImVec2(btnW, btnH_px))) {
            m_ShowImportModal = true;
            m_ErrorMessage.clear();
        }

        // Reserve space so the child doesn't collapse
        float usedH = (btnY - pos.y) + btnH_px + 24.0f * fontScale;
        float dummyH = std::max(0.0f, boxH - usedH);
        ImGui::Dummy(ImVec2(1.0f, dummyH));

    } else {
        // ── no-search-results state ───────────────────────────────────────────
        float cx = pos.x + boxW * 0.5f;
        float topY = pos.y + 40.0f * fontScale;

        // Warning diamond accent
        float r = 28.0f * fontScale;
        ImVec2 wc(cx, topY + r);
        dl->AddCircle(wc, r, IM_COL32(235, 240, 248, 64), 32, 1.0f);
        const char* wTag = "?";
        ImVec2 wts = ImGui::CalcTextSize(wTag);
        dl->AddText(ImVec2(wc.x - wts.x * 0.5f, wc.y - wts.y * 0.5f), IM_COL32(96, 165, 250, 230), wTag);

        float textY = wc.y + r + 14.0f * fontScale;
        const char* noResText = "Nenhum resultado";
        ImVec2 nts = ImGui::CalcTextSize(noResText);
        dl->AddText(ImVec2(cx - nts.x * 0.5f, textY), IM_COL32(235, 240, 248, 220), noResText);

        float subY2 = textY + nts.y + 6.0f * fontScale;
        const char* subText2 = "Nenhum projeto corresponde ao filtro atual.";
        ImVec2 sts2 = ImGui::CalcTextSize(subText2);
        dl->AddText(ImVec2(cx - sts2.x * 0.5f, subY2), IM_COL32(128, 140, 162, 190), subText2);

        float btnY2 = subY2 + sts2.y + 18.0f * fontScale;
        float btnW2 = 200.0f * fontScale;
        float btnH2 = std::max(38.0f * fontScale, ImGui::GetFrameHeight() * 1.2f);
        ImGui::SetCursorScreenPos(ImVec2(cx - btnW2 * 0.5f, btnY2));
        if (ImGui::Button("Limpar Busca", ImVec2(btnW2, btnH2))) {
            m_SearchFilter.clear();
        }

        float usedH2 = (btnY2 - pos.y) + btnH2 + 24.0f * fontScale;
        float dummyH2 = std::max(0.0f, boxH - usedH2);
        ImGui::Dummy(ImVec2(1.0f, dummyH2));
    }
}

void MainView::RenderRightActionSidebar(float sidebarWidth, float availableHeight, float fontScale, bool isUltraCompact) {
    bool hasSelection = (m_SelectedIndex >= 0 && m_SelectedIndex < static_cast<int>(m_Projects.size()));
    float pad = 14.0f * fontScale;
    float btnH = std::max(48.0f * fontScale, ImGui::GetFrameHeight() * 1.5f);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.020f, 0.024f, 0.035f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f * fontScale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad));

    ImGui::BeginChild("RightActionSidebar", ImVec2(sidebarWidth, availableHeight), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    const bool grid = isUltraCompact || sidebarWidth > 280.0f * fontScale;
    const float spacingX = ImGui::GetStyle().ItemSpacing.x;
    const float fullW = ImGui::GetContentRegionAvail().x;
    const float halfW = (fullW - spacingX) * 0.5f;
    const ImVec2 fullBtn(fullW, btnH);
    const ImVec2 halfBtn(halfW, btnH);

    if (!isUltraCompact) {
        ImGui::TextColored(ImVec4(0.471f, 0.522f, 0.604f, 1.0f), "AÇÕES");
        ImGui::Spacing();
    }

    // ── CREATE: full-width, eye-blue accent ─────────────────────────────────────
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.114f, 0.306f, 0.847f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text,          ImVec4(0.922f, 0.941f, 0.973f, 1.0f));
    if (ImGui::Button("+ Novo Projeto", fullBtn)) {
        m_ShowCreateModal = true;
        m_ErrorMessage.clear();
    }
    ImGui::PopStyleColor(4);

    ImGui::Spacing();

    // ── OPEN / EDIT: highlighted when available ─────────────────────────────
    if (!hasSelection) ImGui::BeginDisabled();
    {
        ImVec4 btnColor = hasSelection
            ? ImVec4(0.051f, 0.082f, 0.149f, 1.0f)
            : ImVec4(0.039f, 0.047f, 0.067f, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_Button,        btnColor);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.145f, 0.388f, 0.922f, 0.45f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
        if (ImGui::Button("Abrir / Editar", fullBtn)) {
            TriggerOpenProject();
        }
        ImGui::PopStyleColor(3);
    }
    if (!hasSelection) ImGui::EndDisabled();

    ImGui::Spacing();

    // ── SECTION SEPARATOR ───────────────────────────────────────────────────
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 sepPos = ImGui::GetCursorScreenPos();
        float sepW = ImGui::GetContentRegionAvail().x;
        dl->AddLine(
            ImVec2(sepPos.x + 4.0f * fontScale, sepPos.y + 4.0f * fontScale),
            ImVec2(sepPos.x + sepW - 4.0f * fontScale, sepPos.y + 4.0f * fontScale),
            IM_COL32(58, 66, 80, 180), 1.0f);
        ImGui::Dummy(ImVec2(1.0f, 8.0f * fontScale));
    }

    // ── RENAME + RELOAD in a row ────────────────────────────────────────────
    if (!hasSelection) ImGui::BeginDisabled();
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.063f, 0.075f, 0.102f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.090f, 0.110f, 0.149f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.145f, 0.388f, 0.922f, 0.80f));
    if (ImGui::Button("Renomear", grid ? halfBtn : fullBtn)) {
        OpenRenameModal(true);
    }
    ImGui::PopStyleColor(3);
    if (!hasSelection) ImGui::EndDisabled();

    if (grid) ImGui::SameLine();

    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.063f, 0.075f, 0.102f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.090f, 0.110f, 0.149f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.145f, 0.388f, 0.922f, 0.80f));
    if (ImGui::Button("Recarregar", grid ? halfBtn : fullBtn)) {
        TriggerScanProjects();
    }
    ImGui::PopStyleColor(3);

    // ── Bottom separator ────────────────────────────────────────────────────
    ImGui::Spacing();
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 sepPos = ImGui::GetCursorScreenPos();
        float sepW = ImGui::GetContentRegionAvail().x;
        dl->AddLine(
            ImVec2(sepPos.x + 4.0f * fontScale, sepPos.y + 4.0f * fontScale),
            ImVec2(sepPos.x + sepW - 4.0f * fontScale, sepPos.y + 4.0f * fontScale),
            IM_COL32(58, 66, 80, 180), 1.0f);
        ImGui::Dummy(ImVec2(1.0f, 8.0f * fontScale));
    }

    // ── REMOVE: danger zone, full-width ─────────────────────────────────────
    if (!hasSelection) ImGui::BeginDisabled();
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.36f, 0.10f, 0.12f, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.52f, 0.14f, 0.17f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.30f, 0.08f, 0.10f, 1.0f));
    if (ImGui::Button("Remover", fullBtn)) {
        m_DeleteFromDisk = false; // always start on the safe option
        m_ShowDeleteModal = true;
        m_DeleteFromDisk = false;
    }
    ImGui::PopStyleColor(3);
    if (!hasSelection) ImGui::EndDisabled();

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void MainView::RenderProjectList(float listWidth, float availableHeight, bool isUltraCompact, bool isCompact) {
    auto filteredIndices = GetFilteredProjectIndices();

    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;
    float lineHeight = ImGui::GetTextLineHeightWithSpacing();

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.020f, 0.024f, 0.035f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f * fontScale);
    ImGui::BeginChild("ProjectListScroll", ImVec2(listWidth, availableHeight), true);

    if (m_IntroState == HubIntroState::InitialEmpty ||
        m_IntroState == HubIntroState::HeaderEnter  ||
        m_IntroState == HubIntroState::LoadingSpinner) {
        ImVec2 listCenter(
            ImGui::GetWindowPos().x + listWidth * 0.5f,
            ImGui::GetWindowPos().y + availableHeight * 0.5f
        );
        if (m_SpinnerAlpha > 0.001f) {
            RenderOrbitingDotsSpinner(listCenter, 30.0f * fontScale, m_SpinnerAlpha, m_SpinnerScale);
        }
    } else {
        if (filteredIndices.empty()) {
            RenderEmptyState(isUltraCompact);
        } else {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.922f, 0.941f, 0.973f, 1.0f), "Meus projetos");
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, 1.0f), "%d",
                               static_cast<int>(filteredIndices.size()));
            ImGui::Spacing();
            for (size_t visualIndex = 0; visualIndex < filteredIndices.size(); ++visualIndex) {
                size_t idx = filteredIndices[visualIndex];
                const auto& proj = m_Projects[idx];
                bool isSelected = (m_SelectedIndex == static_cast<int>(idx));
                bool isFav = IsFavorite(proj.path);
                bool isHovered = false;

                // ── Stagger animation ────────────────────────────────────────
                float delay = static_cast<float>(visualIndex) * 0.04f;
                float cardAlpha = 1.0f;
                if (m_IntroState == HubIntroState::CardsStaggerEnter) {
                    if (m_CardsTimer < delay) continue;
                    float cardTime = m_CardsTimer - delay;
                    cardAlpha = Core::Easing::EaseOutQuad(std::clamp(cardTime / 0.22f, 0.0f, 1.0f));
                }

                ImGui::PushID(static_cast<int>(idx));
                ImGui::PushStyleVar(ImGuiStyleVar_Alpha, cardAlpha);

                // Card geometry
                float cardH = std::max(84.0f * fontScale, lineHeight * 3.4f);
                float cardGap = 12.0f * fontScale;
                std::string selLabel = "##Card_" + std::to_string(idx);

                ImVec2 cursorPos    = ImGui::GetCursorPos();
                ImVec2 screenCursor = ImGui::GetCursorScreenPos();
                float  regionW      = ImGui::GetContentRegionAvail().x;

                ImDrawList* dl = ImGui::GetWindowDrawList();
                ImVec2 p0(screenCursor.x + 2.0f * fontScale, screenCursor.y);
                ImVec2 p1(p0.x + regionW - 4.0f * fontScale, p0.y + cardH);
                float rounding = 16.0f * fontScale;

                // ── Card background ──────────────────────────────────────────
                if (isSelected) {
                    // Selected: deep blue-black fill + eye-blue border
                    dl->AddRectFilled(p0, p1, IM_COL32(13, 21, 38, static_cast<int>(255 * cardAlpha)), rounding);
                    dl->AddRect(p0, p1, IM_COL32(37, 99, 235, static_cast<int>(200 * cardAlpha)), rounding, 0, 1.6f);
                    // Left accent bar
                    dl->AddRectFilled(
                        ImVec2(p0.x, p0.y + 6.0f * fontScale),
                        ImVec2(p0.x + 3.0f * fontScale, p1.y - 6.0f * fontScale),
                        IM_COL32(96, 165, 250, static_cast<int>(230 * cardAlpha)), 2.0f);
                } else {
                    dl->AddRectFilled(p0, p1, IM_COL32(11, 13, 18, static_cast<int>(255 * cardAlpha)), rounding);
                    dl->AddRect(p0, p1, IM_COL32(120, 133, 154, static_cast<int>(56 * cardAlpha)), rounding, 0, 1.0f);
                }

                // Invisible selectable over entire card (no own highlight:
                // the card background above is the visual)
                ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0, 0, 0, 0));
                ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0, 0, 0, 0));
                ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0, 0, 0, 0));
                if (ImGui::Selectable(selLabel.c_str(), isSelected,
                        ImGuiSelectableFlags_AllowDoubleClick | ImGuiSelectableFlags_AllowOverlap,
                        ImVec2(regionW - 2.0f * fontScale, cardH))) {
                    m_SelectedIndex = static_cast<int>(idx);
                    if (ImGui::IsMouseDoubleClicked(0)) {
                        TriggerOpenProject(static_cast<int>(idx));
                    }
                }
                isHovered = ImGui::IsItemHovered();
                ImGui::PopStyleColor(3);

                // Hover glow when not selected
                if (isHovered && !isSelected) {
                    dl->AddRectFilled(p0, p1, IM_COL32(37, 99, 235, static_cast<int>(18 * cardAlpha)), rounding);
                    dl->AddRect(p0, p1, IM_COL32(96, 165, 250, static_cast<int>(160 * cardAlpha)), rounding, 0, 1.0f);
                }

                // ── Thumbnail ────────────────────────────────────────────────
                float thumbSize = std::max(46.0f * fontScale, lineHeight * 2.1f);
                float thumbOffX = 12.0f * fontScale + 3.0f * fontScale; // +3 for accent bar
                ImVec2 tP0(p0.x + thumbOffX, p0.y + (cardH - thumbSize) * 0.5f);
                ImVec2 tP1(tP0.x + thumbSize, tP0.y + thumbSize);

                ImTextureID iconID = GetOrLoadProjectIconID(proj.path);
                if (iconID != 0) {
                    dl->AddImageRounded(iconID, tP0, tP1, ImVec2(0,0), ImVec2(1,1),
                        IM_COL32(255, 255, 255, static_cast<int>(230 * cardAlpha)), 6.0f * fontScale);
                } else {
                    // Styled placeholder icon
                    dl->AddRectFilled(tP0, tP1, IM_COL32(5, 6, 9, 240), 6.0f * fontScale);
                    dl->AddRect(tP0, tP1, IM_COL32(58, 66, 80, 160), 6.0f * fontScale, 0, 1.0f);
                    const char* tag = "S";
                    ImVec2 ts = ImGui::CalcTextSize(tag);
                    dl->AddText(
                        ImVec2(tP0.x + (thumbSize - ts.x) * 0.5f, tP0.y + (thumbSize - ts.y) * 0.5f),
                        IM_COL32(96, 165, 250, 220), tag);
                }

                // ── Text area ────────────────────────────────────────────────
                float textX = cursorPos.x + thumbOffX + thumbSize + 14.0f * fontScale;
                float textTopY = cursorPos.y + (cardH - lineHeight * 2.1f) * 0.5f;

                // Project name
                ImGui::SetCursorPos(ImVec2(textX, textTopY));
                ImVec4 nameColor = isSelected
                    ? ImVec4(0.922f, 0.941f, 0.973f, cardAlpha)
                    : ImVec4(0.847f, 0.875f, 0.918f, cardAlpha);
                ImGui::TextColored(nameColor, "%s", proj.name.c_str());

                // Path (truncated)
                ImGui::SetCursorPos(ImVec2(textX, textTopY + lineHeight * 1.1f));
                std::string displayPath = proj.path;
                size_t maxPathChars = isUltraCompact ? 24 : (isCompact ? 38 : 62);
                if (displayPath.length() > maxPathChars) {
                    displayPath = "..." + displayPath.substr(displayPath.length() - (maxPathChars - 3));
                }
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.471f, 0.522f, 0.604f, cardAlpha));
                ImGui::TextUnformatted(displayPath.c_str());
                ImGui::PopStyleColor();

                // ── Right side: date + favorite ──────────────────────────────
                float rightEdgeX = cursorPos.x + regionW - 10.0f * fontScale;
                float centerY = cursorPos.y + cardH * 0.5f;

                if (!isUltraCompact) {
                    std::string dateStr = FormatTimestamp(proj.lastModified);
                    float dateW = ImGui::CalcTextSize(dateStr.c_str()).x;
                    float dateX = rightEdgeX - dateW - 22.0f * fontScale;
                    if (dateX > textX + 100.0f * fontScale) {
                        ImGui::SetCursorPos(ImVec2(dateX, centerY - lineHeight * 0.5f));
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.420f, 0.471f, 0.557f, cardAlpha));
                        ImGui::TextUnformatted(dateStr.c_str());
                        ImGui::PopStyleColor();
                    }
                }

                // Favorite star — right edge
                ImGui::SetCursorPos(ImVec2(rightEdgeX - 14.0f * fontScale, centerY - lineHeight * 0.5f));
                if (isFav) {
                    ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, cardAlpha), "★");
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Text,
                        isHovered ? ImVec4(0.6f, 0.6f, 0.6f, cardAlpha) : ImVec4(0.290f, 0.337f, 0.408f, cardAlpha));
                    ImGui::TextUnformatted("☆");
                    ImGui::PopStyleColor();
                }
                if (ImGui::IsItemClicked()) {
                    ToggleFavorite(proj.path);
                }

                ImGui::SetCursorPos(ImVec2(cursorPos.x, cursorPos.y + cardH + cardGap));

                ImGui::PopStyleVar();
                ImGui::PopID();
            }
            ImGui::Spacing();
        }
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void MainView::RenderBottomStatusBar(bool isUltraCompact, bool /*isCompact*/) {
    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;
    float availW = ImGui::GetContentRegionAvail().x;

    // Thin top separator line
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 sp = ImGui::GetCursorScreenPos();
        dl->AddLine(ImVec2(sp.x, sp.y), ImVec2(sp.x + availW, sp.y),
                    IM_COL32(58, 66, 80, 180), 1.0f);
    }
    ImGui::Dummy(ImVec2(1.0f, 2.0f * fontScale));

    // Status message
    if (!m_ErrorMessage.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.38f, 0.38f, 1.0f), "⚠  %s", m_ErrorMessage.c_str());
    } else if (!m_StatusMessage.empty()) {
        ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, 1.0f), "✓  %s", m_StatusMessage.c_str());
    } else {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.471f, 0.522f, 0.604f, 1.0f));
        ImGui::TextUnformatted("Sharp Engine  v0.1.0-alpha  •  Multiplataforma");
        ImGui::PopStyleColor();
    }

    // Right-aligned project count
    if (!isUltraCompact && !m_Projects.empty()) {
        std::string countText = std::to_string(m_Projects.size()) + " projeto(s)";
        float txtW = ImGui::CalcTextSize(countText.c_str()).x;
        if (availW > txtW + 200.0f * fontScale) {
            ImGui::SameLine(ImGui::GetWindowWidth() - txtW - 22.0f * fontScale);
            ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, 0.85f), "%s", countText.c_str());
        }
    }
}

void MainView::RenderCreateProjectModal() {
    if (m_ShowCreateModal) {
        ImGui::OpenPopup("Criar Novo Projeto");
    }

    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;
    ImVec2 viewportSize = ImGui::GetIO().DisplaySize;
    if (ImGui::GetMainViewport()) {
        viewportSize = ImGui::GetMainViewport()->Size;
    }
    // Wide in landscape (16:9): form on the left, live preview on the right.
    float modalW = std::min(860.0f * fontScale, viewportSize.x * 0.96f);
    float maxModalH = viewportSize.y * 0.94f;
    bool twoColumns = viewportSize.x > viewportSize.y && modalW > 620.0f * fontScale;

    ImVec2 center = ImGui::GetMainViewport() ? ImGui::GetMainViewport()->GetCenter()
                                             : ImVec2(viewportSize.x * 0.5f, viewportSize.y * 0.5f);
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(modalW, 0.0f), ImVec2(modalW, maxModalH));

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.012f, 0.016f, 0.027f, 0.99f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.0f * fontScale, 20.0f * fontScale));

    if (ImGui::BeginPopupModal("Criar Novo Projeto", &m_ShowCreateModal,
                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // Header: transparent logo + title, silver/blue like the splash
        {
            float logoSize = 56.0f * fontScale;
            ImVec2 pos = ImGui::GetCursorScreenPos();
            if (m_HubLogoID != 0) {
                dl->AddImage(m_HubLogoID, pos,
                             ImVec2(pos.x + logoSize, pos.y + logoSize),
                             ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE);
                ImGui::Dummy(ImVec2(logoSize, logoSize));
                ImGui::SameLine(0, 16.0f * fontScale);
            }
            ImGui::BeginGroup();
            ImFont* font = ImGui::GetFont();
            float titleFs = ImGui::GetFontSize() * 1.45f;
            ImVec2 tPos = ImGui::GetCursorScreenPos();
            dl->AddText(font, titleFs, tPos, IM_COL32(235, 240, 248, 255), "Novo Projeto");
            float novoW = font->CalcTextSizeA(titleFs, FLT_MAX, 0.0f, "Novo Projeto").x;
            dl->AddText(font, titleFs, ImVec2(tPos.x + novoW + titleFs * 0.35f, tPos.y),
                        IM_COL32(96, 165, 250, 255), "Sharp");
            ImGui::Dummy(ImVec2(novoW + titleFs * 2.2f, titleFs));
            ImGui::TextDisabled("Dê um nome e comece a criar. Todo projeto é 2D + 3D.");
            ImGui::EndGroup();
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float availW = ImGui::GetContentRegionAvail().x;
        float gap = 22.0f * fontScale;
        float formW = twoColumns ? (availW - gap) * 0.56f : availW;
        float sideW = twoColumns ? (availW - gap) * 0.44f : availW;

        // ---------------------------------------------------------- Form
        ImGui::BeginChild("##CreateForm", ImVec2(formW, 0),
                          ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoScrollbar);
        {
            ImGui::TextDisabled("Nome do projeto");
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextWithHint("##ProjName", "Ex.: Zone Hero",
                                     m_NewProjectName, sizeof(m_NewProjectName));

            std::string nameError;
            bool nameOk = Functions::MainFunctions::ValidateProjectName(
                m_NewProjectName, &nameError);
            if (std::strlen(m_NewProjectName) == 0) {
                ImGui::TextDisabled("O nome vira a pasta e o título do jogo.");
            } else if (nameOk) {
                ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, 1.0f),
                                   "✓ Nome válido");
            } else {
                ImGui::TextColored(ImVec4(1.0f, 0.40f, 0.40f, 1.0f),
                                   "✕ %s", nameError.c_str());
            }

            ImGui::Spacing();
            ImGui::TextDisabled("Diretório raiz");
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextWithHint("##ProjDir", "Pasta onde o projeto vai ficar",
                                     m_NewProjectDir, sizeof(m_NewProjectDir));

            fs::path targetFolder = fs::path(m_NewProjectDir);
            if (m_CreateFolder &&
                targetFolder.filename().string() != m_NewProjectName &&
                std::strlen(m_NewProjectName) > 0) {
                targetFolder = targetFolder / m_NewProjectName;
            }
            ImGui::Spacing();
            ImGui::TextDisabled("Pasta final do projeto");
            ImGui::TextWrapped("%s", targetFolder.string().c_str());

            ImGui::Spacing();
            ImGui::Checkbox("Criar pasta do projeto automaticamente", &m_CreateFolder);

            if (!m_ErrorMessage.empty()) {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(1.0f, 0.40f, 0.40f, 1.0f),
                                   "● %s", m_ErrorMessage.c_str());
            }
        }
        ImGui::EndChild();

        if (twoColumns) ImGui::SameLine(0, gap);

        // ---------------------------------------------------------- Logo upload
        // The user sends the project logo here; it becomes icon.png.
        // Without an upload, the project uses the Sharp logo.
        if (m_WaitingLogoPick) {
            bool finished = false;
            std::string picked =
                Platform::AndroidAssetManager::PollPickedImagePath(finished);
            if (finished) {
                m_WaitingLogoPick = false;
                if (!picked.empty()) {
                    m_NewProjectLogoPath = picked;
                    if (m_NewProjectLogoID != 0) {
                        ImGuiSoftwareRenderer::UnregisterTexture(m_NewProjectLogoID);
                        m_NewProjectLogoID = 0;
                    }
                    m_NewProjectLogoTexture =
                        Renderer::Texture2D::LoadFromFile(picked);
                    if (m_NewProjectLogoTexture && m_NewProjectLogoTexture->IsValid()) {
                        m_NewProjectLogoID = ImGuiSoftwareRenderer::RegisterTexture(
                            m_NewProjectLogoTexture);
                    } else {
                        m_NewProjectLogoPath.clear();
                        m_ErrorMessage = "Não consegui ler essa imagem. Tenta um PNG ou JPG.";
                    }
                }
            }
        }

        ImGui::BeginChild("##CreateLogo", ImVec2(sideW, 0),
                          ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoScrollbar);
        {
            ImGui::TextDisabled("Logo do projeto");
            ImVec2 cardPos = ImGui::GetCursorScreenPos();
            float cardW = ImGui::GetContentRegionAvail().x;
            float cardH = 140.0f * fontScale;
            dl->AddRectFilled(cardPos, ImVec2(cardPos.x + cardW, cardPos.y + cardH),
                              IM_COL32(7, 10, 18, 255), 16.0f * fontScale);
            dl->AddRect(cardPos, ImVec2(cardPos.x + cardW, cardPos.y + cardH),
                        IM_COL32(37, 99, 235, 160), 16.0f * fontScale, 0, 1.5f);

            ImTextureID shownLogo = (m_NewProjectLogoID != 0)
                                        ? m_NewProjectLogoID : m_HubLogoID;
            float iconSize = 96.0f * fontScale;
            ImVec2 iconPos(cardPos.x + (cardW - iconSize) * 0.5f,
                           cardPos.y + (cardH - iconSize) * 0.5f);
            if (shownLogo != 0) {
                dl->AddImage(shownLogo, iconPos,
                             ImVec2(iconPos.x + iconSize, iconPos.y + iconSize),
                             ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE);
            }
            ImGui::Dummy(ImVec2(cardW, cardH));
            ImGui::Spacing();

            float btnH2 = std::max(48.0f * fontScale, ImGui::GetFrameHeight() * 1.35f);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
            if (ImGui::Button(m_WaitingLogoPick ? "Abrindo galeria..." : "Enviar logo",
                              ImVec2(-1.0f, btnH2))) {
                if (Platform::AndroidAssetManager::OpenImagePicker()) {
                    m_WaitingLogoPick = true;
                } else {
                    m_ErrorMessage = "Envio de logo disponível no Android.";
                }
            }
            ImGui::PopStyleColor(3);

            if (!m_NewProjectLogoPath.empty()) {
                ImGui::Spacing();
                if (ImGui::Button("Usar logo da Sharp", ImVec2(-1.0f, btnH2))) {
                    m_NewProjectLogoPath.clear();
                    if (m_NewProjectLogoID != 0) {
                        ImGuiSoftwareRenderer::UnregisterTexture(m_NewProjectLogoID);
                        m_NewProjectLogoID = 0;
                    }
                    m_NewProjectLogoTexture.reset();
                }
            }
            ImGui::Spacing();
            ImGui::TextDisabled("PNG ou JPG quadrada. Sem enviar, usa a da Sharp.");
        }
        ImGui::EndChild();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float btnH = std::max(52.0f * fontScale, ImGui::GetFrameHeight() * 1.45f);
        float modalBtnW = (ImGui::GetContentRegionAvail().x - spacingX) * 0.5f;

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        if (ImGui::Button("Criar e Editar", ImVec2(modalBtnW, btnH))) {
            std::string finalDir = m_NewProjectDir;
            if (m_CreateFolder) {
                fs::path p(m_NewProjectDir);
                if (p.filename().string() != m_NewProjectName &&
                    std::strlen(m_NewProjectName) > 0) {
                    p = p / m_NewProjectName;
                }
                finalDir = p.string();
            }
            if (TriggerCreateProject(m_NewProjectName, finalDir)) {
                if (!m_NewProjectLogoPath.empty()) {
                    std::error_code ec;
                    fs::copy_file(m_NewProjectLogoPath,
                                  fs::path(finalDir) / "icon.png",
                                  fs::copy_options::overwrite_existing, ec);
                    ClearProjectIconCache();
                }
                TriggerOpenProject(0);
                m_ShowCreateModal = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::PopStyleColor(3);

        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(modalBtnW, btnH))) {
            m_ShowCreateModal = false;
            m_ErrorMessage.clear();
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void MainView::RenderImportProjectModal() {
    if (m_ShowImportModal) {
        ImGui::OpenPopup("Importar Projeto");
    }

    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;
    ImVec2 viewportSize = ImGui::GetIO().DisplaySize;
    if (ImGui::GetMainViewport()) {
        viewportSize = ImGui::GetMainViewport()->Size;
    }
    float modalW = std::min(540.0f * fontScale, viewportSize.x * 0.94f);
    float maxModalH = viewportSize.y * 0.92f;

    ImVec2 center = ImVec2(viewportSize.x * 0.5f, viewportSize.y * 0.5f);
    if (ImGui::GetMainViewport()) {
        center = ImGui::GetMainViewport()->GetCenter();
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(modalW, 0.0f), ImVec2(modalW, maxModalH));

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.039f, 0.047f, 0.067f, 0.98f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * fontScale, 16.0f * fontScale));

    if (ImGui::BeginPopupModal("Importar Projeto", &m_ShowImportModal, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, 1.0f), "Importar Projeto Existente");
        ImGui::Spacing();
        ImGui::TextWrapped("Informe o caminho da pasta raiz do projeto ou do arquivo 'project.sharp':");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::Text("Caminho do Projeto:");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##ImportPath", m_ImportPath, sizeof(m_ImportPath));

        ImGui::Spacing();
        if (!m_ErrorMessage.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "● %s", m_ErrorMessage.c_str());
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float btnH = std::max(42.0f * fontScale, ImGui::GetFrameHeight() * 1.3f);
        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float btnW = (ImGui::GetContentRegionAvail().x - spacingX) * 0.5f;

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.376f, 0.647f, 0.980f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.922f, 0.941f, 0.973f, 1.0f));
        if (ImGui::Button("Importar", ImVec2(btnW, btnH))) {
            if (TriggerImportProject(m_ImportPath)) {
                m_ShowImportModal = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::PopStyleColor(3);

        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(btnW, btnH))) {
            m_ShowImportModal = false;
            m_ErrorMessage.clear();
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void MainView::RenderRenameProjectModal() {
    if (m_ShowRenameModal) {
        ImGui::OpenPopup("Renomear Projeto");
    }

    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;
    ImVec2 viewportSize = ImGui::GetIO().DisplaySize;
    if (ImGui::GetMainViewport()) {
        viewportSize = ImGui::GetMainViewport()->Size;
    }
    float modalW = std::min(480.0f * fontScale, viewportSize.x * 0.94f);
    float maxModalH = viewportSize.y * 0.92f;

    ImVec2 center = ImVec2(viewportSize.x * 0.5f, viewportSize.y * 0.5f);
    if (ImGui::GetMainViewport()) {
        center = ImGui::GetMainViewport()->GetCenter();
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(modalW, 0.0f), ImVec2(modalW, maxModalH));

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.039f, 0.047f, 0.067f, 0.98f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * fontScale, 16.0f * fontScale));

    if (ImGui::BeginPopupModal("Renomear Projeto", &m_ShowRenameModal, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, 1.0f), "Renomear Projeto");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::Text("Novo Nome do Projeto:");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##RenameName", m_RenameProjectName, sizeof(m_RenameProjectName));

        ImGui::Spacing();
        if (!m_ErrorMessage.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "● %s", m_ErrorMessage.c_str());
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float btnH = std::max(42.0f * fontScale, ImGui::GetFrameHeight() * 1.3f);
        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float btnW = (ImGui::GetContentRegionAvail().x - spacingX) * 0.5f;

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.376f, 0.647f, 0.980f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.922f, 0.941f, 0.973f, 1.0f));
        if (ImGui::Button("Salvar", ImVec2(btnW, btnH))) {
            if (TriggerRenameProject(m_RenameProjectName)) {
                m_ShowRenameModal = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::PopStyleColor(3);

        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(btnW, btnH))) {
            m_ShowRenameModal = false;
            m_ErrorMessage.clear();
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void MainView::RenderDeleteConfirmModal() {
    if (m_ShowDeleteModal) {
        ImGui::OpenPopup("Confirmar Remoção");
    }

    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;
    ImVec2 viewportSize = ImGui::GetIO().DisplaySize;
    if (ImGui::GetMainViewport()) {
        viewportSize = ImGui::GetMainViewport()->Size;
    }
    float modalW = std::min(760.0f * fontScale, viewportSize.x * 0.96f);
    float maxModalH = viewportSize.y * 0.94f;

    ImVec2 center = ImGui::GetMainViewport() ? ImGui::GetMainViewport()->GetCenter()
                                             : ImVec2(viewportSize.x * 0.5f, viewportSize.y * 0.5f);
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(modalW, 0.0f), ImVec2(modalW, maxModalH));

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.012f, 0.016f, 0.027f, 0.99f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.0f * fontScale, 20.0f * fontScale));

    if (ImGui::BeginPopupModal("Confirmar Remoção", &m_ShowDeleteModal,
                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImFont* font = ImGui::GetFont();
        bool hasProject = m_SelectedIndex >= 0 &&
                          m_SelectedIndex < static_cast<int>(m_Projects.size());

        // Header
        float titleFs = ImGui::GetFontSize() * 1.45f;
        ImVec2 tPos = ImGui::GetCursorScreenPos();
        dl->AddText(font, titleFs, tPos, IM_COL32(248, 113, 113, 255), "Excluir projeto");
        ImGui::Dummy(ImVec2(320.0f * fontScale, titleFs));
        ImGui::TextDisabled("Confere se é esse mesmo antes de excluir.");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (!hasProject) {
            ImGui::Text("Nenhum projeto selecionado.");
        } else {
            const auto& proj = m_Projects[m_SelectedIndex];

            // Project card: icon, name, path, last modified
            ImVec2 cardPos = ImGui::GetCursorScreenPos();
            float cardW = ImGui::GetContentRegionAvail().x;
            float cardH = 104.0f * fontScale;
            dl->AddRectFilled(cardPos, ImVec2(cardPos.x + cardW, cardPos.y + cardH),
                              IM_COL32(7, 10, 18, 255), 16.0f * fontScale);
            dl->AddRect(cardPos, ImVec2(cardPos.x + cardW, cardPos.y + cardH),
                        IM_COL32(248, 113, 113, 120), 16.0f * fontScale, 0, 1.2f);
            dl->AddRectFilled(ImVec2(cardPos.x, cardPos.y + 12.0f * fontScale),
                              ImVec2(cardPos.x + 4.0f * fontScale,
                                     cardPos.y + cardH - 12.0f * fontScale),
                              IM_COL32(248, 113, 113, 255), 2.0f);

            float iconSize = 72.0f * fontScale;
            ImVec2 iconPos(cardPos.x + 20.0f * fontScale,
                           cardPos.y + (cardH - iconSize) * 0.5f);
            ImTextureID iconID = GetOrLoadProjectIconID(proj.path);
            if (iconID == 0) iconID = m_HubLogoID;
            if (iconID != 0) {
                dl->AddImage(iconID, iconPos,
                             ImVec2(iconPos.x + iconSize, iconPos.y + iconSize),
                             ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE);
            }
            float textX = iconPos.x + iconSize + 18.0f * fontScale;
            float nameFs = ImGui::GetFontSize() * 1.3f;
            dl->AddText(font, nameFs, ImVec2(textX, cardPos.y + 16.0f * fontScale),
                        IM_COL32(235, 240, 248, 255), proj.name.c_str());
            dl->AddText(font, ImGui::GetFontSize() * 0.92f,
                        ImVec2(textX, cardPos.y + 20.0f * fontScale + nameFs),
                        IM_COL32(128, 140, 162, 255), proj.path.c_str());
            std::string modified = "Modificado em " + FormatTimestamp(proj.lastModified);
            dl->AddText(font, ImGui::GetFontSize() * 0.92f,
                        ImVec2(textX, cardPos.y + 24.0f * fontScale + nameFs +
                                          ImGui::GetFontSize()),
                        IM_COL32(128, 140, 162, 255), modified.c_str());
            ImGui::Dummy(ImVec2(cardW, cardH));
            ImGui::Spacing();

            // Two clear choices instead of a checkbox
            ImGui::TextDisabled("O que tu quer fazer?");
            struct Choice { const char* title; const char* desc; bool fromDisk; };
            const Choice choices[2] = {
                { "Só tirar da lista",
                  "Os arquivos ficam no aparelho.\nDá pra importar de novo depois.", false },
                { "Excluir tudo do disco",
                  "Apaga a pasta do projeto\npra sempre. Não tem volta.", true },
            };
            float gap = 14.0f * fontScale;
            float choiceW = (ImGui::GetContentRegionAvail().x - gap) * 0.5f;
            float choiceH = 92.0f * fontScale;
            for (int i = 0; i < 2; ++i) {
                if (i == 1) ImGui::SameLine(0, gap);
                bool selected = (m_DeleteFromDisk == choices[i].fromDisk);
                ImVec2 cPos = ImGui::GetCursorScreenPos();
                ImGui::PushStyleColor(ImGuiCol_Button,
                    selected ? (choices[i].fromDisk
                                    ? ImVec4(0.20f, 0.055f, 0.065f, 1.0f)
                                    : ImVec4(0.039f, 0.067f, 0.133f, 1.0f))
                             : ImVec4(0.035f, 0.039f, 0.055f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                    ImVec4(0.055f, 0.086f, 0.149f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Border,
                    selected ? (choices[i].fromDisk
                                    ? ImVec4(0.973f, 0.443f, 0.443f, 1.0f)
                                    : ImVec4(0.145f, 0.388f, 0.922f, 1.0f))
                             : ImVec4(0.145f, 0.165f, 0.200f, 1.0f));
                std::string id = std::string("##DeleteChoice") + std::to_string(i);
                if (ImGui::Button(id.c_str(), ImVec2(choiceW, choiceH))) {
                    m_DeleteFromDisk = choices[i].fromDisk;
                }
                ImGui::PopStyleColor(3);

                float cNameFs = ImGui::GetFontSize() * 1.12f;
                dl->AddText(font, cNameFs,
                            ImVec2(cPos.x + 16.0f * fontScale, cPos.y + 12.0f * fontScale),
                            selected ? (choices[i].fromDisk
                                            ? IM_COL32(248, 113, 113, 255)
                                            : IM_COL32(96, 165, 250, 255))
                                     : IM_COL32(235, 240, 248, 255),
                            choices[i].title);
                // Description wrapped by hand into two short lines
                dl->AddText(font, ImGui::GetFontSize() * 0.92f,
                            ImVec2(cPos.x + 16.0f * fontScale,
                                   cPos.y + 16.0f * fontScale + cNameFs),
                            IM_COL32(128, 140, 162, 255), choices[i].desc);
            }
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float btnH = std::max(52.0f * fontScale, ImGui::GetFrameHeight() * 1.45f);
        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float btnW = (ImGui::GetContentRegionAvail().x - spacingX) * 0.5f;

        // Safe action first, destructive action second
        if (ImGui::Button("Cancelar", ImVec2(btnW, btnH))) {
            m_ShowDeleteModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.65f, 0.16f, 0.18f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.78f, 0.22f, 0.24f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        const char* confirmLabel = m_DeleteFromDisk ? "Excluir pra sempre"
                                                    : "Tirar da lista";
        if (ImGui::Button(confirmLabel, ImVec2(btnW, btnH))) {
            if (hasProject) TriggerRemoveProject(m_DeleteFromDisk);
            m_ShowDeleteModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopStyleColor(3);

        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

// ---------------------------------------------------------------------------
// Settings (gear button beside the search bar)
// ---------------------------------------------------------------------------

namespace {
std::string HubSettingsPath(const std::string& savesPath) {
    fs::path dir = fs::path(savesPath).parent_path();
    if (dir.empty()) dir = "Saves";
    return (dir / "hub-settings.cfg").string();
}
} // namespace

void MainView::LoadHubSettings() {
    std::ifstream in(HubSettingsPath(m_SavesPath));
    if (!in) return;
    std::string key;
    while (in >> key) {
        if (key == "sort") {
            std::string value; in >> value;
            m_SortMode = (value == "name") ? ProjectSortMode::Name
                                           : ProjectSortMode::LastModified;
        } else if (key == "ui_scale") {
            float value = 1.0f; in >> value;
            m_UiScale = std::clamp(value, 0.85f, 1.30f);
            ImGuiSoftwareRenderer::SetUserUiScale(m_UiScale);
        } else {
            std::string rest; std::getline(in, rest);
        }
    }
}

void MainView::SaveHubSettings() const {
    std::error_code ec;
    fs::create_directories(fs::path(HubSettingsPath(m_SavesPath)).parent_path(), ec);
    std::ofstream out(HubSettingsPath(m_SavesPath));
    if (!out) return;
    out << "sort " << (m_SortMode == ProjectSortMode::Name ? "name" : "recent") << "\n";
    out << "ui_scale " << m_UiScale << "\n";
}

void MainView::RenderSettingsModal() {
    if (!m_ShowSettingsModal) return;
    ImGui::OpenPopup("Configurações");

    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;
    ImVec2 viewportSize = ImGui::GetIO().DisplaySize;
    if (ImGui::GetMainViewport()) viewportSize = ImGui::GetMainViewport()->Size;
    float modalW = std::min(860.0f * fontScale, viewportSize.x * 0.96f);
    bool twoColumns = viewportSize.x > viewportSize.y && modalW > 620.0f * fontScale;
    ImVec2 center = ImGui::GetMainViewport() ? ImGui::GetMainViewport()->GetCenter()
                                             : ImVec2(viewportSize.x * 0.5f, viewportSize.y * 0.5f);
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(modalW, 0.0f),
                                        ImVec2(modalW, viewportSize.y * 0.94f));

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.012f, 0.016f, 0.027f, 0.99f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.0f * fontScale, 20.0f * fontScale));

    if (ImGui::BeginPopupModal("Configurações", &m_ShowSettingsModal,
                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImFont* font = ImGui::GetFont();
        float btnH = std::max(44.0f * fontScale, ImGui::GetFrameHeight() * 1.25f);

        // Header: logo + title
        {
            float logoSize = 52.0f * fontScale;
            ImVec2 pos = ImGui::GetCursorScreenPos();
            if (m_HubLogoID != 0) {
                dl->AddImage(m_HubLogoID, pos,
                             ImVec2(pos.x + logoSize, pos.y + logoSize),
                             ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE);
                ImGui::Dummy(ImVec2(logoSize, logoSize));
                ImGui::SameLine(0, 16.0f * fontScale);
            }
            ImGui::BeginGroup();
            float titleFs = ImGui::GetFontSize() * 1.45f;
            ImVec2 tPos = ImGui::GetCursorScreenPos();
            dl->AddText(font, titleFs, tPos, IM_COL32(235, 240, 248, 255),
                        "Configurações");
            ImGui::Dummy(ImVec2(320.0f * fontScale, titleFs));
            ImGui::TextDisabled("As escolhas ficam salvas no aparelho.");
            ImGui::EndGroup();
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Scrollable body so the Fechar button is always visible,
        // whatever the interface size
        float scrollH = viewportSize.y * 0.94f - 240.0f * fontScale;
        if (scrollH < 200.0f * fontScale) scrollH = 200.0f * fontScale;
        ImGui::BeginChild("##SettingsScroll", ImVec2(0, scrollH), 0,
                          ImGuiWindowFlags_NoBackground);

        float availW = ImGui::GetContentRegionAvail().x;
        float gap = 16.0f * fontScale;
        float colW = twoColumns ? (availW - gap) * 0.5f : availW;

        // One bordered card per section, with its own padding
        auto card = [&](const char* id, const char* title, auto&& body) {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.027f, 0.039f, 0.071f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.145f, 0.165f, 0.200f, 1.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * fontScale);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                                ImVec2(16.0f * fontScale, 14.0f * fontScale));
            ImGui::BeginChild(id, ImVec2(colW, 0),
                              ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Borders,
                              ImGuiWindowFlags_NoScrollbar);
            ImGui::TextColored(ImVec4(0.376f, 0.647f, 0.980f, 1.0f), "%s", title);
            ImGui::Spacing();
            body();
            ImGui::EndChild();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(2);
        };

        // Left column
        ImGui::BeginChild("##SettingsLeft", ImVec2(colW, 0),
                          ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoScrollbar);
        card("##SecProjects", "Projetos", [&]() {
            ImGui::TextDisabled("Ordenar por");
            bool byRecent = (m_SortMode == ProjectSortMode::LastModified);
            float halfW = (ImGui::GetContentRegionAvail().x - 10.0f * fontScale) * 0.5f;
            auto sortButton = [&](const char* label, bool active, ProjectSortMode mode) {
                ImGui::PushStyleColor(ImGuiCol_Button,
                    active ? ImVec4(0.039f, 0.067f, 0.133f, 1.0f)
                           : ImVec4(0.035f, 0.039f, 0.055f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Border,
                    active ? ImVec4(0.145f, 0.388f, 0.922f, 1.0f)
                           : ImVec4(0.145f, 0.165f, 0.200f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text,
                    active ? ImVec4(0.376f, 0.647f, 0.980f, 1.0f)
                           : ImVec4(0.922f, 0.941f, 0.973f, 1.0f));
                if (ImGui::Button(label, ImVec2(halfW, btnH))) {
                    m_SortMode = mode;
                    SaveHubSettings();
                }
                ImGui::PopStyleColor(3);
            };
            sortButton("Mais recente", byRecent, ProjectSortMode::LastModified);
            ImGui::SameLine(0, 10.0f * fontScale);
            sortButton("Nome", !byRecent, ProjectSortMode::Name);
            ImGui::TextDisabled("Favoritos sempre aparecem primeiro.");
            ImGui::Spacing();
            if (ImGui::Button("Recarregar lista de projetos", ImVec2(-1.0f, btnH))) {
                TriggerScanProjects();
                m_StatusMessage = "Lista de projetos recarregada.";
            }
        });
        ImGui::Spacing();
        card("##SecInterface", "Interface", [&]() {
            ImGui::TextDisabled("Tamanho da interface");
            ImGui::SetNextItemWidth(-1.0f);
            if (ImGui::SliderFloat("##UiScale", &m_UiScale, 0.85f, 1.30f, "%.2fx")) {
                ImGuiSoftwareRenderer::SetUserUiScale(m_UiScale);
            }
            if (ImGui::IsItemDeactivatedAfterEdit()) SaveHubSettings();
        });
        ImGui::EndChild();

        if (twoColumns) ImGui::SameLine(0, gap);

        // Right column
        ImGui::BeginChild("##SettingsRight", ImVec2(colW, 0),
                          ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoScrollbar);
        card("##SecEntrance", "Entrada", [&]() {
            if (ImGui::Button("Rever animação de entrada", ImVec2(-1.0f, btnH))) {
                m_ShowSettingsModal = false;
                ImGui::CloseCurrentPopup();
                ResetIntroAnimation();
            }
            ImGui::TextDisabled("A pantera se monta de novo na tela principal.");
        });
        ImGui::Spacing();
        card("##SecMaintenance", "Manutenção", [&]() {
            if (ImGui::Button("Limpar cache das logos", ImVec2(-1.0f, btnH))) {
                ClearProjectIconCache();
                m_StatusMessage = "Cache das logos limpo.";
            }
            ImGui::Spacing();
            if (ImGui::Button("Restaurar padrões", ImVec2(-1.0f, btnH))) {
                m_SortMode = ProjectSortMode::LastModified;
                m_UiScale = 1.0f;
                ImGuiSoftwareRenderer::SetUserUiScale(1.0f);
                SaveHubSettings();
                m_StatusMessage = "Configurações restauradas.";
            }
        });
        ImGui::Spacing();
        card("##SecAbout", "Sobre", [&]() {
            float iconSize = 56.0f * fontScale;
            if (m_HubLogoID != 0) {
                ImGui::Image(m_HubLogoID, ImVec2(iconSize, iconSize));
                ImGui::SameLine(0, 14.0f * fontScale);
            }
            ImGui::BeginGroup();
            ImGui::Text("Sharp Engine");
            ImGui::TextDisabled("v0.1.0-alpha - Kivorny");
            ImGui::TextDisabled("Precisão · Velocidade · Simplicidade");
            ImGui::EndGroup();
        });
        ImGui::EndChild();
        ImGui::EndChild(); // ##SettingsScroll

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.145f, 0.388f, 0.922f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.231f, 0.510f, 0.965f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        if (ImGui::Button("Fechar",
                          ImVec2(-1.0f, std::max(52.0f * fontScale,
                                                 ImGui::GetFrameHeight() * 1.45f)))) {
            SaveHubSettings();
            m_ShowSettingsModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopStyleColor(3);

        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

} // namespace Sharp::Interface
