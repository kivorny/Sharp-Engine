#include "Interface/Main/MainView.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include "Engine/2D/Core/Easing.hpp"
#include <filesystem>
#include <fstream>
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

    // Try loading logo for Hub header
    if (!m_HubLogo) {
        m_HubLogo = Renderer::Texture2D::LoadFromFile("Logo/logo.png");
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

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.051f, 0.067f, 0.090f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.086f, 0.106f, 0.137f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.086f, 0.106f, 0.137f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.941f, 0.965f, 0.988f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, ImVec4(0.545f, 0.580f, 0.620f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.149f, 0.176f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.129f, 0.149f, 0.176f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.160f, 0.184f, 0.216f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0.051f, 0.067f, 0.090f, 0.55f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, ImVec4(0.188f, 0.220f, 0.263f, 0.75f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, ImVec4(0.0f, 0.706f, 0.847f, 0.75f));

    float scale = (io.FontGlobalScale > 0.0f) ? io.FontGlobalScale : 1.0f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 9.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f * scale, 12.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * scale, 8.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f * scale, 7.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);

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
    float footerHeightReserved = 26.0f * scale;
    float availableHeight = ImGui::GetContentRegionAvail().y - footerHeightReserved;
    if (availableHeight < 100.0f * scale) availableHeight = 100.0f * scale;

    float totalAvailW = ImGui::GetContentRegionAvail().x;
    float spacingX = ImGui::GetStyle().ItemSpacing.x;

    // Sidebar width: compact adapts, ultra compact collapses or stacks
    float sidebarW = isUltraCompact ? totalAvailW : 150.0f * scale;
    float listW = isUltraCompact ? totalAvailW : (totalAvailW - sidebarW - spacingX);

    if (isUltraCompact) {
        // Ultra-compact mode: Project list on top, quick actions below in balanced 2-column grid
        float btnH = std::max(30.0f * scale, ImGui::GetFrameHeight() * 1.15f);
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

        ImU32 dotColor = IM_COL32(0, 180, 216, static_cast<int>(dotAlpha * 255.0f));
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
    float headerH = std::max(46.0f * fontScale, ImGui::GetFrameHeight() * 1.4f);
    float availW = ImGui::GetContentRegionAvail().x;
    ImVec2 headerEnd(screenPos.x + availW, screenPos.y + headerH);

    // Sleek Godot-style charcoal obsidian header panel
    dl->AddRectFilled(screenPos, headerEnd, IM_COL32(22, 27, 34, static_cast<int>(255 * alpha)), 8.0f * fontScale);
    dl->AddRect(screenPos, headerEnd, IM_COL32(48, 54, 61, static_cast<int>(255 * alpha)), 8.0f * fontScale, 0, 1.2f);

    float padX = 14.0f * fontScale;
    float contentY = screenPos.y + (headerH - ImGui::GetFrameHeight()) * 0.5f;
    ImGui::SetCursorScreenPos(ImVec2(screenPos.x + padX, contentY));

    // Logo icon + Engine Name + Version label
    float iconSize = 28.0f * fontScale;
    if (m_HubLogoID != 0) {
        const ImVec2 iconPos = ImGui::GetCursorScreenPos();
        dl->AddImageRounded(m_HubLogoID, iconPos, ImVec2(iconPos.x + iconSize, iconPos.y + iconSize),
                            ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, static_cast<int>(255 * alpha)),
                            6.0f * fontScale);
        ImGui::Dummy(ImVec2(iconSize, iconSize));
        ImGui::SameLine(0, 10.0f * fontScale);
    }
    const char* titleText = isUltraCompact ? "SHARP" : "SHARP ENGINE";
    ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, alpha), "%s", titleText);

    if (!isUltraCompact) {
        ImGui::SameLine(0, 8.0f * fontScale);
        ImGui::TextDisabled("v0.1.0-alpha");
    }

    // Right-aligned sleek real-time search bar + sort dropdown
    char searchBuf[128];
    std::strncpy(searchBuf, m_SearchFilter.c_str(), sizeof(searchBuf) - 1);
    searchBuf[sizeof(searchBuf) - 1] = '\0';

    bool hasSearch = !m_SearchFilter.empty();
    float clearBtnW = hasSearch ? (26.0f * fontScale) : 0.0f;
    float sortBtnW = (!isUltraCompact && !isCompact) ? (110.0f * fontScale) : 0.0f;

    float currentCursorX = ImGui::GetCursorPosX();
    float remainingW = (headerEnd.x - screenPos.x) - currentCursorX - padX - (hasSearch ? (clearBtnW + 4.0f * fontScale) : 0.0f) - (sortBtnW > 0.0f ? (sortBtnW + 8.0f * fontScale) : 0.0f);

    float desiredSearchW = isUltraCompact ? (110.0f * fontScale) : (isCompact ? 160.0f * fontScale : 240.0f * fontScale);
    float searchW = std::clamp(desiredSearchW, 70.0f * fontScale, std::max(70.0f * fontScale, remainingW));

    float rightGroupTotalW = searchW + (hasSearch ? (clearBtnW + 4.0f * fontScale) : 0.0f) + (sortBtnW > 0.0f ? sortBtnW + 8.0f * fontScale : 0.0f);
    float rightStartX = headerEnd.x - rightGroupTotalW - padX;

    if (rightStartX > ImGui::GetCursorPosX() + 8.0f * fontScale) {
        ImGui::SameLine(rightStartX - screenPos.x);
    } else {
        ImGui::SameLine(0, 8.0f * fontScale);
    }

    // Sort toggle
    if (sortBtnW > 0.0f) {
        const char* sortLabel = (m_SortMode == ProjectSortMode::LastModified) ? "Recente ▾" : "Nome ▾";
        if (ImGui::Button(sortLabel, ImVec2(sortBtnW, ImGui::GetFrameHeight()))) {
            m_SortMode = (m_SortMode == ProjectSortMode::LastModified) ? ProjectSortMode::Name : ProjectSortMode::LastModified;
        }
        ImGui::SameLine(0, 8.0f * fontScale);
    }

    ImGui::SetNextItemWidth(searchW);
    const char* searchHint = isUltraCompact ? "Buscar..." : "Buscar projetos...";
    if (ImGui::InputTextWithHint("##HeaderSearch", searchHint, searchBuf, sizeof(searchBuf))) {
        m_SearchFilter = searchBuf;
    }
    if (hasSearch) {
        ImGui::SameLine(0, 4.0f * fontScale);
        if (ImGui::Button("✕##ClearSearch", ImVec2(clearBtnW, ImGui::GetFrameHeight()))) {
            m_SearchFilter.clear();
        }
    }

    ImGui::SetCursorScreenPos(ImVec2(screenPos.x, headerEnd.y + 8.0f * fontScale));
    ImGui::PopStyleVar();
}

void MainView::RenderEmptyState(bool isUltraCompact) {
    ImGui::Spacing();
    ImGui::Spacing();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 avail = ImGui::GetContentRegionAvail();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;

    float boxW = avail.x;
    float boxH = std::max(200.0f * fontScale, avail.y - 20.0f * fontScale);
    ImVec2 boxEnd(pos.x + boxW, pos.y + boxH);

    dl->AddRectFilled(pos, boxEnd, IM_COL32(22, 27, 34, 255), 10.0f * fontScale);
    dl->AddRect(pos, boxEnd, IM_COL32(48, 54, 61, 255), 10.0f * fontScale, 0, 1.5f);

    ImGui::SetCursorScreenPos(ImVec2(pos.x + 20.0f * fontScale, pos.y + (isUltraCompact ? (18.0f * fontScale) : (28.0f * fontScale))));

    if (m_Projects.empty()) {
        ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "Bem-vindo à Sharp Engine!");
        ImGui::Spacing();
        ImGui::TextWrapped("Seus projetos criados serão armazenados por padrão na pasta:");
        ImGui::TextDisabled("%s", Functions::MainFunctions::GetDefaultProjectsDirectory().c_str());
        ImGui::TextDisabled("Crie um novo projeto com o template 2D ou 3D para começar o desenvolvimento.");

        ImGui::Spacing();
        ImGui::Spacing();

        float btnW = isUltraCompact ? (boxW - 40.0f * fontScale) : (240.0f * fontScale);
        float btnH = 46.0f * fontScale;

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.78f, 0.91f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.051f, 0.067f, 0.090f, 1.0f));
        if (ImGui::Button("Criar Meu Primeiro Projeto", ImVec2(btnW, btnH))) {
            m_ShowCreateModal = true;
            m_ErrorMessage.clear();
        }
        ImGui::PopStyleColor(3);

        if (!isUltraCompact) {
            ImGui::SameLine();
        } else {
            ImGui::Spacing();
        }

        if (ImGui::Button("Importar Projeto Existente", ImVec2(btnW, btnH))) {
            m_ShowImportModal = true;
            m_ErrorMessage.clear();
        }
    } else {
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.30f, 1.0f), "Nenhum projeto encontrado");
        ImGui::Spacing();
        ImGui::TextWrapped("Nenhum projeto corresponde ao filtro de busca atual ou categoria selecionada.");

        ImGui::Spacing();
        ImGui::Spacing();

        if (ImGui::Button("Limpar Filtros de Busca", ImVec2(200.0f * fontScale, 44.0f * fontScale))) {
            m_SearchFilter.clear();
        }
    }
}

void MainView::RenderRightActionSidebar(float sidebarWidth, float availableHeight, float fontScale, bool isUltraCompact) {
    // Only the essential actions: Criar, Editar, Recarregar, Remover.
    // NoScrollbar guarantees no scrollbar is ever drawn over the buttons.
    bool hasSelection = (m_SelectedIndex >= 0 && m_SelectedIndex < static_cast<int>(m_Projects.size()));
    float btnH = std::max(30.0f * fontScale, ImGui::GetFrameHeight() * 1.15f);
    float pad = 6.0f * fontScale;

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.086f, 0.106f, 0.137f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f * fontScale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad));

    ImGui::BeginChild("RightActionSidebar", ImVec2(sidebarWidth, availableHeight), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    const bool grid = isUltraCompact || sidebarWidth > 280.0f * fontScale;
    const float spacingX = ImGui::GetStyle().ItemSpacing.x;
    const float fullW = ImGui::GetContentRegionAvail().x;
    const ImVec2 btnSize(grid ? (fullW - spacingX) * 0.5f : fullW, btnH);

    // [ + Criar Projeto ]
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.78f, 0.91f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.0f, 0.60f, 0.73f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.051f, 0.067f, 0.090f, 1.0f));
    if (ImGui::Button("+ Criar Projeto", btnSize)) {
        m_ShowCreateModal = true;
        m_ErrorMessage.clear();
    }
    ImGui::PopStyleColor(4);

    // [ Editar ]
    if (grid) ImGui::SameLine();
    if (!hasSelection) ImGui::BeginDisabled();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.149f, 0.176f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.0f, 0.60f, 0.73f, 1.0f));
    if (ImGui::Button("Editar", btnSize)) {
        TriggerOpenProject();
    }
    ImGui::PopStyleColor(3);
    if (!hasSelection) ImGui::EndDisabled();

    // [ Recarregar ] (rescans the projects folder)
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.149f, 0.176f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.0f, 0.60f, 0.73f, 1.0f));
    if (ImGui::Button("Recarregar", btnSize)) {
        TriggerScanProjects();
    }
    ImGui::PopStyleColor(3);

    // [ Remover ]
    if (grid) ImGui::SameLine();
    if (!hasSelection) ImGui::BeginDisabled();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.42f, 0.15f, 0.18f, 0.80f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.58f, 0.20f, 0.22f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.35f, 0.12f, 0.15f, 1.0f));
    if (ImGui::Button("Remover", btnSize)) {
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

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.086f, 0.106f, 0.137f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f * fontScale);
    ImGui::BeginChild("ProjectListScroll", ImVec2(listWidth, availableHeight), true);

    if (m_IntroState == HubIntroState::InitialEmpty || m_IntroState == HubIntroState::HeaderEnter || m_IntroState == HubIntroState::LoadingSpinner) {
        ImVec2 listCenter(
            ImGui::GetWindowPos().x + listWidth * 0.5f,
            ImGui::GetWindowPos().y + availableHeight * 0.5f
        );

        if (m_SpinnerAlpha > 0.001f) {
            RenderOrbitingDotsSpinner(listCenter, 24.0f * fontScale, m_SpinnerAlpha, m_SpinnerScale);
        }
    } else {
        if (filteredIndices.empty()) {
            RenderEmptyState(isUltraCompact);
        } else {
            for (size_t visualIndex = 0; visualIndex < filteredIndices.size(); ++visualIndex) {
                size_t idx = filteredIndices[visualIndex];
                const auto& proj = m_Projects[idx];
                bool isSelected = (m_SelectedIndex == static_cast<int>(idx));
                bool isFav = IsFavorite(proj.path);

                // Sequential Stagger Card Animation
                float delay = static_cast<float>(visualIndex) * 0.04f;
                float cardProgress = 1.0f;
                float cardAlpha = 1.0f;

                if (m_IntroState == HubIntroState::CardsStaggerEnter) {
                    if (m_CardsTimer < delay) {
                        continue;
                    }
                    float cardTime = m_CardsTimer - delay;
                    const float cardAnimDuration = 0.22f;
                    cardProgress = std::clamp(cardTime / cardAnimDuration, 0.0f, 1.0f);
                    cardAlpha = Core::Easing::EaseOutQuad(cardProgress);
                }

                ImGui::PushID(static_cast<int>(idx));
                ImGui::PushStyleVar(ImGuiStyleVar_Alpha, cardAlpha);

                float cardHeight = std::max(46.0f * fontScale, lineHeight * 2.2f);

                std::string selectableLabel = "##Card_" + std::to_string(idx);
                ImVec2 cursorPos = ImGui::GetCursorPos();
                ImVec2 screenCursor = ImGui::GetCursorScreenPos();
                float contentRegionW = ImGui::GetContentRegionAvail().x;

                // Draw sleek dense project row
                ImDrawList* dl = ImGui::GetWindowDrawList();
                ImVec2 p0(screenCursor.x, screenCursor.y);
                ImVec2 p1(p0.x + contentRegionW, p0.y + cardHeight);

                if (isSelected) {
                    dl->AddRectFilled(p0, p1, IM_COL32(25, 45, 54, static_cast<int>(255 * cardAlpha)), 8.0f * fontScale);
                    dl->AddRect(p0, p1, IM_COL32(0, 180, 216, static_cast<int>(255 * cardAlpha)), 8.0f * fontScale, 0, 1.5f);
                } else {
                    dl->AddRectFilled(p0, p1, IM_COL32(22, 27, 34, static_cast<int>(255 * cardAlpha)), 8.0f * fontScale);
                    dl->AddRect(p0, p1, IM_COL32(48, 54, 61, static_cast<int>(255 * cardAlpha)), 8.0f * fontScale);
                }

                // Double clicking directly triggers opening project in Editor
                if (ImGui::Selectable(selectableLabel.c_str(), isSelected, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0, cardHeight))) {
                    m_SelectedIndex = static_cast<int>(idx);
                    if (ImGui::IsMouseDoubleClicked(0)) {
                        TriggerOpenProject(static_cast<int>(idx));
                    }
                }

                // Row elements layout
                float currentX = cursorPos.x + 8.0f * fontScale;
                float centerY = cursorPos.y + cardHeight * 0.5f;

                // 1. Favorite star toggle button
                ImGui::SetCursorPos(ImVec2(currentX, centerY - lineHeight * 0.5f));
                if (isFav) {
                    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.2f, cardAlpha), "★");
                } else {
                    ImGui::TextDisabled("☆");
                }
                if (ImGui::IsItemClicked()) {
                    ToggleFavorite(proj.path);
                }
                currentX += 22.0f * fontScale;

                // 2. Project thumbnail / icon (fallback to Sharp emblem)
                float thumbSize = std::max(28.0f * fontScale, lineHeight * 1.4f);
                ImVec2 thumbP0(screenCursor.x + currentX - cursorPos.x, screenCursor.y + (cardHeight - thumbSize) * 0.5f);
                ImVec2 thumbP1(thumbP0.x + thumbSize, thumbP0.y + thumbSize);

                ImTextureID projIconID = GetOrLoadProjectIconID(proj.path);
                if (projIconID != 0) {
                    dl->AddImageRounded(projIconID, thumbP0, thumbP1, ImVec2(0, 0), ImVec2(1, 1),
                                        IM_COL32(255, 255, 255, static_cast<int>(255 * cardAlpha)), 6.0f * fontScale);
                } else {
                    dl->AddRectFilled(thumbP0, thumbP1, IM_COL32(25, 67, 76, 255), 6.0f * fontScale);
                    dl->AddRect(thumbP0, thumbP1, IM_COL32(0, 180, 216, 255), 6.0f * fontScale, 0, 1.0f);
                    const char* tag = "S";
                    float tw = ImGui::CalcTextSize(tag).x;
                    dl->AddText(ImVec2(thumbP0.x + (thumbSize - tw) * 0.5f, thumbP0.y + (thumbSize - lineHeight) * 0.5f),
                                IM_COL32(224, 242, 254, 255), tag);
                }

                currentX += thumbSize + 10.0f * fontScale;

                // 3. Project Name (bold / highlighted) and Full Path on disk (subtle)
                float textTopY = cursorPos.y + (cardHeight - lineHeight * 2.1f) * 0.5f;
                ImGui::SetCursorPos(ImVec2(currentX, textTopY));
                ImGui::TextColored(ImVec4(0.96f, 0.98f, 1.0f, cardAlpha), "%s", proj.name.c_str());

                ImGui::SetCursorPos(ImVec2(currentX, textTopY + lineHeight * 1.05f));
                std::string displayPath = proj.path;
                size_t maxPathChars = isUltraCompact ? 26 : (isCompact ? 40 : 68);
                if (displayPath.length() > maxPathChars) {
                    displayPath = "..." + displayPath.substr(displayPath.length() - (maxPathChars - 3));
                }
                ImGui::TextDisabled("%s", displayPath.c_str());

                // 4. Last modified timestamp on the right
                if (!isUltraCompact) {
                    std::string dateStr = FormatTimestamp(proj.lastModified);
                    float dateW = ImGui::CalcTextSize(dateStr.c_str()).x;
                    float dateX = cursorPos.x + contentRegionW - dateW - 14.0f * fontScale;
                    if (dateX > currentX + 160.0f * fontScale) {
                        ImGui::SetCursorPos(ImVec2(dateX, centerY - lineHeight * 0.5f));
                        ImGui::TextDisabled("%s", dateStr.c_str());
                    }
                }

                ImGui::SetCursorPos(ImVec2(cursorPos.x, cursorPos.y + cardHeight + 4.0f * fontScale));

                ImGui::PopStyleVar();
                ImGui::PopID();
            }
        }
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void MainView::RenderBottomStatusBar(bool isUltraCompact, bool /*isCompact*/) {
    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;
    float availW = ImGui::GetContentRegionAvail().x;

    // Minimal engine build and status info
    if (!m_ErrorMessage.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.40f, 0.40f, 1.0f), "• %s", m_ErrorMessage.c_str());
    } else if (!m_StatusMessage.empty()) {
        ImGui::TextColored(ImVec4(0.35f, 0.85f, 0.50f, 1.0f), "• %s", m_StatusMessage.c_str());
    } else {
        ImGui::TextDisabled("Sharp Engine v0.1.0-alpha • Multiplataforma");
    }

    // Right-aligned project count
    if (!isUltraCompact) {
        std::string countText = std::to_string(m_Projects.size()) + " projeto(s)";
        float txtW = ImGui::CalcTextSize(countText.c_str()).x;
        if (availW > txtW + 200.0f * fontScale) {
            ImGui::SameLine(ImGui::GetWindowWidth() - txtW - 20.0f * fontScale);
            ImGui::TextColored(ImVec4(0.40f, 0.78f, 1.0f, 0.9f), "%s", countText.c_str());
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
    float modalW = std::min(580.0f * fontScale, viewportSize.x * 0.94f);
    float maxModalH = viewportSize.y * 0.92f;

    ImVec2 center = ImVec2(viewportSize.x * 0.5f, viewportSize.y * 0.5f);
    if (ImGui::GetMainViewport()) {
        center = ImGui::GetMainViewport()->GetCenter();
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(modalW, 0.0f), ImVec2(modalW, maxModalH));

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.086f, 0.106f, 0.137f, 0.98f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * fontScale, 16.0f * fontScale));

    if (ImGui::BeginPopupModal("Criar Novo Projeto", &m_ShowCreateModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "Novo Projeto Sharp Engine");
        ImGui::TextDisabled("Configure as informações e o template do seu jogo");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Project Name
        ImGui::Text("Nome do Projeto:");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##ProjName", m_NewProjectName, sizeof(m_NewProjectName));

        ImGui::Spacing();

        // Target Directory
        ImGui::Text("Diretório Raiz:");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##ProjDir", m_NewProjectDir, sizeof(m_NewProjectDir));

        // Real-time calculated final folder location
        fs::path targetFolder = fs::path(m_NewProjectDir);
        if (targetFolder.filename().string() != m_NewProjectName && std::strlen(m_NewProjectName) > 0) {
            targetFolder = targetFolder / m_NewProjectName;
        }
        ImGui::TextDisabled("Pasta final do projeto:");
        ImGui::TextDisabled("%s", targetFolder.string().c_str());

        ImGui::Spacing();

        ImGui::Spacing();
        ImGui::Checkbox("Criar pasta do projeto automaticamente", &m_CreateFolder);

        ImGui::Spacing();
        if (!m_ErrorMessage.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "● %s", m_ErrorMessage.c_str());
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float btnH = std::max(42.0f * fontScale, ImGui::GetFrameHeight() * 1.3f);
        float modalBtnW = (ImGui::GetContentRegionAvail().x - spacingX) * 0.5f;

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.78f, 0.91f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.051f, 0.067f, 0.090f, 1.0f));
        if (ImGui::Button("Criar e Editar", ImVec2(modalBtnW, btnH))) {
            std::string finalDir = m_NewProjectDir;
            if (m_CreateFolder) {
                fs::path p(m_NewProjectDir);
                if (p.filename().string() != m_NewProjectName && std::strlen(m_NewProjectName) > 0) {
                    p = p / m_NewProjectName;
                }
                finalDir = p.string();
            }
            if (TriggerCreateProject(m_NewProjectName, finalDir)) {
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

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.086f, 0.106f, 0.137f, 0.98f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * fontScale, 16.0f * fontScale));

    if (ImGui::BeginPopupModal("Importar Projeto", &m_ShowImportModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "Importar Projeto Existente");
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

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.78f, 0.91f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.051f, 0.067f, 0.090f, 1.0f));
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

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.086f, 0.106f, 0.137f, 0.98f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * fontScale, 16.0f * fontScale));

    if (ImGui::BeginPopupModal("Renomear Projeto", &m_ShowRenameModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "Renomear Projeto");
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

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.78f, 0.91f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.051f, 0.067f, 0.090f, 1.0f));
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
    float modalW = std::min(500.0f * fontScale, viewportSize.x * 0.94f);
    float maxModalH = viewportSize.y * 0.92f;

    ImVec2 center = ImVec2(viewportSize.x * 0.5f, viewportSize.y * 0.5f);
    if (ImGui::GetMainViewport()) {
        center = ImGui::GetMainViewport()->GetCenter();
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(modalW, 0.0f), ImVec2(modalW, maxModalH));

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.086f, 0.106f, 0.137f, 0.98f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * fontScale, 16.0f * fontScale));

    if (ImGui::BeginPopupModal("Confirmar Remoção", &m_ShowDeleteModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(1.0f, 0.40f, 0.40f, 1.0f), "Remover Projeto");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (m_SelectedIndex >= 0 && m_SelectedIndex < static_cast<int>(m_Projects.size())) {
            ImGui::TextWrapped("Deseja realmente remover o projeto '%s'?", m_Projects[m_SelectedIndex].name.c_str());
            ImGui::Spacing();
            ImGui::TextDisabled("Caminho: %s", m_Projects[m_SelectedIndex].path.c_str());
        } else {
            ImGui::Text("Nenhum projeto selecionado.");
        }

        ImGui::Spacing();
        ImGui::Checkbox("Também excluir todos os arquivos do disco", &m_DeleteFromDisk);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float btnH = std::max(46.0f * fontScale, ImGui::GetFrameHeight() * 1.3f);
        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float btnW = (ImGui::GetContentRegionAvail().x - spacingX) * 0.5f;

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.50f, 0.16f, 0.18f, 0.90f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.65f, 0.20f, 0.22f, 1.0f));
        if (ImGui::Button("Confirmar Remoção", ImVec2(btnW, btnH))) {
            TriggerRemoveProject(m_DeleteFromDisk);
            m_ShowDeleteModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopStyleColor(2);

        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(btnW, btnH))) {
            m_ShowDeleteModal = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

} // namespace Sharp::Interface
