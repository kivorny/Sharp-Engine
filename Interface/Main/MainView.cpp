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
        ss << std::put_time(&tm, "%d/%m/%Y %H:%M");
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

std::vector<size_t> MainView::GetFilteredProjectIndices() const {
    std::vector<size_t> indices;
    std::string lowerFilter = m_SearchFilter;
    std::transform(lowerFilter.begin(), lowerFilter.end(), lowerFilter.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    for (size_t i = 0; i < m_Projects.size(); ++i) {
        const auto& proj = m_Projects[i];

        // Category filter: 0=All, 1=2D, 2=3D, 3=Favorites
        if (m_CategoryFilter == 1 && proj.templateType != "2D") continue;
        if (m_CategoryFilter == 2 && proj.templateType != "3D") continue;
        if (m_CategoryFilter == 3 && !IsFavorite(proj.path)) continue;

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
        } else if (m_SortMode == ProjectSortMode::Template) {
            if (projA.templateType != projB.templateType) {
                return projA.templateType < projB.templateType;
            }
            return projA.lastModified > projB.lastModified;
        }
        // Default: ProjectSortMode::LastModified
        return projA.lastModified > projB.lastModified;
    });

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
    m_StatusMessage = "Projeto '" + name + "' criado com sucesso em Documents/Sharp Projects!";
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

bool MainView::TriggerOpenProject(int index) {
    int target = (index >= 0) ? index : m_SelectedIndex;
    if (target < 0 || target >= static_cast<int>(m_Projects.size())) {
        m_ErrorMessage = "Nenhum projeto selecionado para abrir.";
        return false;
    }
    m_SelectedIndex = target;
    m_ErrorMessage.clear();
    m_StatusMessage = "Abrindo projeto: " + m_Projects[target].name;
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

    // Elegant deep background: obsidian slate #0B0F19
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.043f, 0.059f, 0.098f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.94f, 0.96f, 0.98f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.18f, 0.24f, 0.35f, 0.60f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.18f, 0.28f, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.28f, 0.44f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.10f, 0.38f, 0.65f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.08f, 0.12f, 0.18f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.12f, 0.18f, 0.28f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.14f, 0.22f, 0.35f, 1.0f));

    float scale = (io.FontGlobalScale > 0.0f) ? io.FontGlobalScale : 1.0f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f * scale, 12.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * scale, 8.0f * scale));

    ImGui::Begin("Sharp Engine - Project Hub", nullptr, windowFlags);

    float windowWidth = ImGui::GetWindowWidth();
    float windowHeight = ImGui::GetWindowHeight();
    float effectiveWidth = windowWidth / scale;
    bool isPortrait = (windowWidth < windowHeight);

    // Dynamic breakpoint detection normalized by font scale
    bool isUltraCompact = (effectiveWidth < 460.0f) || (isPortrait && windowWidth < 600.0f);
    bool isCompact = (effectiveWidth < 700.0f) || (isPortrait && windowWidth < 900.0f);

    RenderHeader(isUltraCompact, isCompact);

    ImGui::Spacing();

    // Render active Hub View
    switch (m_ActiveTab) {
        case HubTab::Projects:
            RenderProjectList(isUltraCompact, isCompact);
            break;
        case HubTab::Templates:
            RenderTemplatesHub(isUltraCompact, isCompact);
            break;
        case HubTab::Documentation:
            RenderDocumentationHub(isUltraCompact, isCompact);
            break;
        case HubTab::Settings:
            RenderSettingsHub(isUltraCompact, isCompact);
            break;
    }

    ImGui::Spacing();
    RenderBottomStatusBar(isUltraCompact, isCompact);

    // Render Modals
    RenderCreateProjectModal();
    RenderImportProjectModal();
    RenderDeleteConfirmModal();

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(9);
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

        ImU32 dotColor = IM_COL32(56, 189, 248, static_cast<int>(dotAlpha * 255.0f));
        drawList->AddCircleFilled(ImVec2(x, y), dotRadius, dotColor, 16);
    }
}

void MainView::RenderTopNavBar(float windowWidth, bool isUltraCompact, bool isCompact) {
    float alpha = m_HeaderAlpha;
    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 screenPos = ImGui::GetCursorScreenPos();
    float barH = std::max(40.0f * fontScale, ImGui::GetFrameHeight() * 1.35f);
    ImVec2 barEnd(screenPos.x + windowWidth - (ImGui::GetStyle().WindowPadding.x * 2.0f), screenPos.y + barH);

    // Dark sleek navigation bar
    dl->AddRectFilled(screenPos, barEnd, IM_COL32(17, 24, 39, static_cast<int>(245 * alpha)), 6.0f * fontScale);
    dl->AddLine(ImVec2(screenPos.x, barEnd.y), barEnd, IM_COL32(31, 41, 55, static_cast<int>(255 * alpha)), 1.0f);

    float padX = 12.0f * fontScale;
    ImGui::SetCursorScreenPos(ImVec2(screenPos.x + padX, screenPos.y + (barH - ImGui::GetFrameHeight()) * 0.5f));

    // Logo icon + Engine Name
    float iconSize = 24.0f * fontScale;
    if (m_HubLogoID != 0) {
        ImGui::Image(m_HubLogoID, ImVec2(iconSize, iconSize), ImVec2(0, 0), ImVec2(1, 1), ImVec4(1.0f, 1.0f, 1.0f, alpha));
        ImGui::SameLine(0, 8.0f * fontScale);
    }
    ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.98f, alpha), "SHARP ENGINE");
    ImGui::SameLine(0, 20.0f * fontScale);

    // Dynamic Top Navigation Hubs (Interactive Tabs)
    auto renderTabButton = [&](const char* label, HubTab tab) {
        bool isActive = (m_ActiveTab == tab);
        if (isActive) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.22f, 0.74f, 0.98f, alpha));
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.22f, 0.35f, 0.8f));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.65f, 0.72f, 0.82f, alpha));
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        }

        if (ImGui::Button(label)) {
            m_ActiveTab = tab;
        }

        ImGui::PopStyleColor(2);
    };

    renderTabButton("Projetos", HubTab::Projects);

    if (!isUltraCompact) {
        ImGui::SameLine(0, 10.0f * fontScale);
        renderTabButton("Modelos & Starters", HubTab::Templates);

        if (!isCompact) {
            ImGui::SameLine(0, 10.0f * fontScale);
            renderTabButton("Documentação", HubTab::Documentation);
        }
    }

    // Right-aligned settings button
    const char* settingsLabel = isUltraCompact ? "⚙" : "⚙ Configurações";
    float txtW = ImGui::CalcTextSize(settingsLabel).x + 16.0f * fontScale;
    ImGui::SameLine(windowWidth - txtW - 28.0f * fontScale);
    if (ImGui::Button(settingsLabel)) {
        m_ActiveTab = HubTab::Settings;
    }

    ImGui::SetCursorScreenPos(ImVec2(screenPos.x, barEnd.y + 8.0f * fontScale));
}

void MainView::RenderActionAndFilterBar(float windowWidth, bool isUltraCompact, bool isCompact) {
    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;
    float btnH = std::max(36.0f * fontScale, ImGui::GetFrameHeight() * 1.25f);
    float availW = ImGui::GetContentRegionAvail().x;

    char searchBuf[128];
    std::strncpy(searchBuf, m_SearchFilter.c_str(), sizeof(searchBuf) - 1);
    searchBuf[sizeof(searchBuf) - 1] = '\0';

    if (isUltraCompact) {
        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float btnW = (availW - spacingX) * 0.5f;

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.45f, 0.85f, 0.90f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.55f, 0.95f, 1.0f));
        if (ImGui::Button("+ Novo Projeto", ImVec2(btnW, btnH))) {
            m_ShowCreateModal = true;
            m_ErrorMessage.clear();
        }
        ImGui::PopStyleColor(2);

        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.20f, 0.32f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.30f, 0.46f, 1.0f));
        if (ImGui::Button("Importar", ImVec2(btnW, btnH))) {
            m_ShowImportModal = true;
            m_ErrorMessage.clear();
        }
        ImGui::PopStyleColor(2);

        ImGui::Spacing();
        bool hasSearch = !m_SearchFilter.empty();
        float clearBtnW = hasSearch ? (34.0f * fontScale) : 0.0f;
        float inputW = availW - (hasSearch ? (clearBtnW + spacingX) : 0.0f);

        ImGui::SetNextItemWidth(inputW);
        if (ImGui::InputTextWithHint("##Search", "Filtrar Projetos...", searchBuf, sizeof(searchBuf))) {
            m_SearchFilter = searchBuf;
        }
        if (hasSearch) {
            ImGui::SameLine();
            if (ImGui::Button("✕##ClearSearch", ImVec2(clearBtnW, ImGui::GetFrameHeight()))) {
                m_SearchFilter.clear();
            }
        }

        // Quick Category selector (All, 2D, 3D, Star)
        ImGui::Spacing();
        const char* cats[] = { "Todos", "2D", "3D", "★ Favoritos" };
        float catW = (availW - 3.0f * spacingX) / 4.0f;
        for (int c = 0; c < 4; ++c) {
            if (c > 0) ImGui::SameLine();
            bool isCatActive = (m_CategoryFilter == c);
            if (isCatActive) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.40f, 0.70f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.14f, 0.22f, 0.75f));
            }
            if (ImGui::Button(cats[c], ImVec2(catW, 26.0f * fontScale))) {
                m_CategoryFilter = c;
            }
            ImGui::PopStyleColor();
        }
    } else {
        float btnW1 = 130.0f * fontScale;
        float btnW2 = 100.0f * fontScale;

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.45f, 0.85f, 0.90f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.55f, 0.95f, 1.0f));
        if (ImGui::Button("+ Novo Projeto", ImVec2(btnW1, btnH))) {
            m_ShowCreateModal = true;
            m_ErrorMessage.clear();
        }
        ImGui::PopStyleColor(2);

        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.20f, 0.32f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.30f, 0.46f, 1.0f));
        if (ImGui::Button("Importar", ImVec2(btnW2, btnH))) {
            m_ShowImportModal = true;
            m_ErrorMessage.clear();
        }
        ImGui::PopStyleColor(2);

        // Category filter buttons
        ImGui::SameLine();
        const char* cats[] = { "Todos", "2D", "3D", "★" };
        for (int c = 0; c < 4; ++c) {
            ImGui::SameLine();
            bool isCatActive = (m_CategoryFilter == c);
            if (isCatActive) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.40f, 0.70f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.14f, 0.22f, 0.75f));
            }
            if (ImGui::Button(cats[c], ImVec2(c == 3 ? 32.0f * fontScale : 52.0f * fontScale, btnH))) {
                m_CategoryFilter = c;
            }
            ImGui::PopStyleColor();
        }

        ImGui::SameLine();
        float sortW = isCompact ? 0.0f : (170.0f * fontScale);
        bool hasSearch = !m_SearchFilter.empty();
        float clearBtnW = hasSearch ? (34.0f * fontScale) : 0.0f;
        float inputW = availW - (btnW1 + btnW2 + 200.0f * fontScale + sortW + (hasSearch ? (clearBtnW + 24.0f * fontScale) : 16.0f * fontScale));
        inputW = std::clamp(inputW, 120.0f * fontScale, 320.0f * fontScale);

        ImGui::SetNextItemWidth(inputW);
        if (ImGui::InputTextWithHint("##Search", "Filtrar Projetos...", searchBuf, sizeof(searchBuf))) {
            m_SearchFilter = searchBuf;
        }
        if (hasSearch) {
            ImGui::SameLine();
            if (ImGui::Button("✕##ClearSearch", ImVec2(clearBtnW, ImGui::GetFrameHeight()))) {
                m_SearchFilter.clear();
            }
        }

        if (!isCompact && sortW > 0.0f) {
            ImGui::SameLine(windowWidth - sortW - 28.0f * fontScale);
            const char* sortLabel = (m_SortMode == ProjectSortMode::LastModified) ? "Ordem: Recente ▾" :
                                    (m_SortMode == ProjectSortMode::Name) ? "Ordem: Nome ▾" : "Ordem: Template ▾";
            if (ImGui::Button(sortLabel, ImVec2(sortW, btnH))) {
                if (m_SortMode == ProjectSortMode::LastModified) m_SortMode = ProjectSortMode::Name;
                else if (m_SortMode == ProjectSortMode::Name) m_SortMode = ProjectSortMode::Template;
                else m_SortMode = ProjectSortMode::LastModified;
            }
        }
    }
}

void MainView::RenderHeader(bool isUltraCompact, bool isCompact) {
    float alpha = m_HeaderAlpha;
    float offsetY = m_HeaderOffsetY;

    ImVec2 currentCursor = ImGui::GetCursorPos();
    ImGui::SetCursorPos(ImVec2(currentCursor.x, currentCursor.y + offsetY));

    float windowWidth = ImGui::GetWindowWidth();

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);

    // Multi-Hub Navigation Bar
    RenderTopNavBar(windowWidth, isUltraCompact, isCompact);

    // Action and filter bar only for Projects tab
    if (m_ActiveTab == HubTab::Projects) {
        RenderActionAndFilterBar(windowWidth, isUltraCompact, isCompact);
    }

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

    dl->AddRectFilled(pos, boxEnd, IM_COL32(15, 23, 42, 180), 10.0f * fontScale);
    dl->AddRect(pos, boxEnd, IM_COL32(56, 189, 248, 100), 10.0f * fontScale, 0, 1.5f);

    ImGui::SetCursorScreenPos(ImVec2(pos.x + 20.0f * fontScale, pos.y + (isUltraCompact ? (18.0f * fontScale) : (28.0f * fontScale))));

    if (m_Projects.empty()) {
        ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.98f, 1.0f), "Bem-vindo à Sharp Engine!");
        ImGui::Spacing();
        ImGui::TextWrapped("Seus projetos criados serão armazenados por padrão na pasta:");
        ImGui::TextColored(ImVec4(0.38f, 0.85f, 0.55f, 1.0f), "%s", Functions::MainFunctions::GetDefaultProjectsDirectory().c_str());
        ImGui::TextDisabled("Crie um novo projeto com o template 2D ou 3D para começar o desenvolvimento.");

        ImGui::Spacing();
        ImGui::Spacing();

        float btnW = isUltraCompact ? (boxW - 40.0f * fontScale) : (240.0f * fontScale);
        float btnH = 46.0f * fontScale;

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.45f, 0.85f, 0.90f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.55f, 0.95f, 1.0f));
        if (ImGui::Button("Criar Meu Primeiro Projeto", ImVec2(btnW, btnH))) {
            m_ShowCreateModal = true;
            m_ErrorMessage.clear();
        }
        ImGui::PopStyleColor(2);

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
            m_CategoryFilter = 0;
        }
    }
}

void MainView::RenderRightActionSidebar(float sidebarWidth, float fontScale) {
    bool hasSelection = (m_SelectedIndex >= 0 && m_SelectedIndex < static_cast<int>(m_Projects.size()));
    float btnH = std::max(30.0f * fontScale, ImGui::GetFrameHeight() * 1.15f);
    ImVec2 btnSize(sidebarWidth - 12.0f * fontScale, btnH);

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.17f, 0.24f, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.28f, 0.40f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.10f, 0.38f, 0.65f, 1.0f));

    if (!hasSelection) ImGui::BeginDisabled();

    if (ImGui::Button("Editar Projeto", btnSize)) {
        TriggerOpenProject();
    }
    ImGui::Spacing();

    if (ImGui::Button("Executar (Play)", btnSize)) {
        TriggerRunProject();
    }
    ImGui::Spacing();

    if (hasSelection) {
        bool fav = IsFavorite(m_Projects[m_SelectedIndex].path);
        std::string favLabel = fav ? "Desfavoritar ★" : "Favoritar ☆";
        if (ImGui::Button(favLabel.c_str(), btnSize)) {
            ToggleFavorite(m_Projects[m_SelectedIndex].path);
        }
        ImGui::Spacing();
    }

    if (ImGui::Button("Renomear", btnSize)) {
        m_StatusMessage = "Função de renomear selecionada.";
    }
    ImGui::Spacing();

    if (ImGui::Button("Duplicar", btnSize)) {
        m_StatusMessage = "Função de duplicar selecionada.";
    }
    ImGui::Spacing();

    if (ImGui::Button("Remover", btnSize)) {
        m_ShowDeleteModal = true;
        m_DeleteFromDisk = false;
    }

    if (!hasSelection) ImGui::EndDisabled();

    ImGui::PopStyleColor(3);
}

void MainView::RenderProjectList(bool isUltraCompact, bool isCompact) {
    auto filteredIndices = GetFilteredProjectIndices();

    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;
    float lineHeight = ImGui::GetTextLineHeightWithSpacing();

    // Reserve space for bottom status bar
    float footerHeightReserved = 28.0f * fontScale;
    float availableHeight = ImGui::GetContentRegionAvail().y - footerHeightReserved;
    if (availableHeight < 100.0f * fontScale) availableHeight = 100.0f * fontScale;

    float totalAvailW = ImGui::GetContentRegionAvail().x;
    bool showSidebar = !isUltraCompact && (totalAvailW > 480.0f * fontScale);
    float sidebarW = showSidebar ? std::clamp(150.0f * fontScale, 130.0f * fontScale, 180.0f * fontScale) : 0.0f;
    float listW = showSidebar ? (totalAvailW - sidebarW - ImGui::GetStyle().ItemSpacing.x) : totalAvailW;

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.07f, 0.09f, 0.13f, 0.70f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f * fontScale);
    ImGui::BeginChild("ProjectListScroll", ImVec2(listW, availableHeight), true);

    if (m_IntroState == HubIntroState::InitialEmpty || m_IntroState == HubIntroState::HeaderEnter || m_IntroState == HubIntroState::LoadingSpinner) {
        ImVec2 listCenter(
            ImGui::GetWindowPos().x + listW * 0.5f,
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
                float delay = static_cast<float>(visualIndex) * 0.05f;
                float cardProgress = 1.0f;
                float cardAlpha = 1.0f;

                if (m_IntroState == HubIntroState::CardsStaggerEnter) {
                    if (m_CardsTimer < delay) {
                        continue;
                    }
                    float cardTime = m_CardsTimer - delay;
                    const float cardAnimDuration = 0.25f;
                    cardProgress = std::clamp(cardTime / cardAnimDuration, 0.0f, 1.0f);
                    cardAlpha = Core::Easing::EaseOutQuad(cardProgress);
                }

                ImGui::PushID(static_cast<int>(idx));
                ImGui::PushStyleVar(ImGuiStyleVar_Alpha, cardAlpha);

                bool is3D = (proj.templateType == "3D");
                float cardHeight = std::max(60.0f * fontScale, lineHeight * 2.8f);

                std::string selectableLabel = "##Card_" + std::to_string(idx);
                ImVec2 cursorPos = ImGui::GetCursorPos();
                ImVec2 screenCursor = ImGui::GetCursorScreenPos();
                float contentRegionW = ImGui::GetContentRegionAvail().x;

                // Draw rich card row
                ImDrawList* dl = ImGui::GetWindowDrawList();
                ImVec2 p0(screenCursor.x, screenCursor.y);
                ImVec2 p1(p0.x + contentRegionW, p0.y + cardHeight);

                if (isSelected) {
                    dl->AddRectFilled(p0, p1, IM_COL32(23, 37, 84, static_cast<int>(200 * cardAlpha)), 6.0f * fontScale);
                    dl->AddRect(p0, p1, IM_COL32(56, 189, 248, static_cast<int>(220 * cardAlpha)), 6.0f * fontScale, 0, 1.5f);
                } else {
                    dl->AddRectFilled(p0, p1, (visualIndex % 2 == 0) ? IM_COL32(15, 20, 30, static_cast<int>(170 * cardAlpha))
                                                                     : IM_COL32(12, 16, 24, static_cast<int>(170 * cardAlpha)), 6.0f * fontScale);
                    dl->AddLine(ImVec2(p0.x, p1.y), p1, IM_COL32(26, 35, 50, static_cast<int>(140 * cardAlpha)), 1.0f);
                }

                if (ImGui::Selectable(selectableLabel.c_str(), isSelected, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0, cardHeight))) {
                    m_SelectedIndex = static_cast<int>(idx);
                    if (ImGui::IsMouseDoubleClicked(0)) {
                        TriggerOpenProject(static_cast<int>(idx));
                    }
                }

                // Row elements layout
                float currentX = cursorPos.x + 8.0f * fontScale;
                float centerY = cursorPos.y + cardHeight * 0.5f;

                // 1. Star / Favorite button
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

                // 2. Thumbnail / Template Icon Badge
                float thumbSize = std::max(38.0f * fontScale, lineHeight * 1.9f);
                ImVec2 thumbP0(screenCursor.x + currentX - cursorPos.x, screenCursor.y + (cardHeight - thumbSize) * 0.5f);
                ImVec2 thumbP1(thumbP0.x + thumbSize, thumbP0.y + thumbSize);
                dl->AddRectFilled(thumbP0, thumbP1, is3D ? IM_COL32(217, 119, 6, 230) : IM_COL32(37, 99, 235, 230), 6.0f * fontScale);
                dl->AddRect(thumbP0, thumbP1, IM_COL32(255, 255, 255, 60), 6.0f * fontScale);

                // Small icon text inside thumbnail
                const char* thumbText = is3D ? "3D" : "2D";
                float tw = ImGui::CalcTextSize(thumbText).x;
                dl->AddText(ImVec2(thumbP0.x + (thumbSize - tw) * 0.5f, thumbP0.y + (thumbSize - lineHeight) * 0.5f),
                            IM_COL32(255, 255, 255, 240), thumbText);

                currentX += thumbSize + 12.0f * fontScale;

                // 3. Title (top) and Path (bottom)
                float textTopY = cursorPos.y + (cardHeight - lineHeight * 2.1f) * 0.5f;
                ImGui::SetCursorPos(ImVec2(currentX, textTopY));
                ImGui::TextColored(ImVec4(0.95f, 0.96f, 0.98f, cardAlpha), "%s", proj.name.c_str());

                ImGui::SetCursorPos(ImVec2(currentX, textTopY + lineHeight * 1.05f));
                std::string displayPath = proj.path;
                size_t maxPathChars = isUltraCompact ? 24 : (isCompact ? 38 : 60);
                if (displayPath.length() > maxPathChars) {
                    displayPath = "..." + displayPath.substr(displayPath.length() - (maxPathChars - 3));
                }
                ImGui::TextDisabled("%s", displayPath.c_str());

                // 4. Quick Action Play Button on row
                float rowRightX = cursorPos.x + contentRegionW - 12.0f * fontScale;
                float playBtnW = 28.0f * fontScale;
                float playBtnH = 28.0f * fontScale;
                ImGui::SetCursorPos(ImVec2(rowRightX - playBtnW, centerY - playBtnH * 0.5f));
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.35f, 0.22f, 0.8f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.48f, 0.30f, 1.0f));
                if (ImGui::Button("▶##RunCard", ImVec2(playBtnW, playBtnH))) {
                    TriggerRunProject(static_cast<int>(idx));
                }
                ImGui::PopStyleColor(2);

                if (!isUltraCompact) {
                    // Date & Version
                    std::string dateStr = FormatTimestamp(proj.lastModified);
                    float dateW = ImGui::CalcTextSize(dateStr.c_str()).x;
                    float dateX = rowRightX - playBtnW - dateW - 14.0f * fontScale;
                    ImGui::SetCursorPos(ImVec2(dateX, centerY - lineHeight * 0.5f));
                    ImGui::TextDisabled("%s", dateStr.c_str());

                    std::string verStr = proj.engineVersion.empty() ? "0.1.0" : proj.engineVersion;
                    float verW = ImGui::CalcTextSize(verStr.c_str()).x;
                    float verX = dateX - verW - 20.0f * fontScale;
                    if (verX > currentX + 160.0f * fontScale) {
                        ImGui::SetCursorPos(ImVec2(verX, centerY - lineHeight * 0.5f));
                        ImGui::TextDisabled("%s", verStr.c_str());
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

    // Right Sidebar for wide / desktop / landscape mode
    if (showSidebar) {
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.06f, 0.08f, 0.12f, 0.50f));
        ImGui::BeginChild("SidebarActions", ImVec2(sidebarW, availableHeight), false);
        RenderRightActionSidebar(sidebarW, fontScale);
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }
}

void MainView::RenderTemplatesHub(bool isUltraCompact, bool /*isCompact*/) {
    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;
    float availW = ImGui::GetContentRegionAvail().x;
    float availH = ImGui::GetContentRegionAvail().y - 28.0f * fontScale;

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.07f, 0.09f, 0.13f, 0.70f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f * fontScale);
    ImGui::BeginChild("TemplatesScroll", ImVec2(availW, availH), true);

    ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.98f, 1.0f), "Galeria de Modelos & Starters Oficiais");
    ImGui::TextDisabled("Inicie seu desenvolvimento a partir de modelos prontos desenvolvidos para a Sharp Engine.");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    struct TemplateItem {
        const char* title;
        const char* type;
        const char* desc;
        const char* tags;
    };

    TemplateItem starters[] = {
        {"2D Platformer Starter", "2D", "Controle de física com pulo responsivo, animações em SpriteSheet e colisores 2D.", "Física 2D • Câmera • Sprites"},
        {"2D Top-Down RPG", "2D", "Movimentação em 8 direções, sistema de inventário básico e mapa 2D.", "Top-Down • Animação • Colisão"},
        {"3D Sandbox World", "3D", "Câmera 3D em primeira pessoa, malhas geométricas e software renderer 3D.", "Câmera 3D • Malhas • Transform3D"},
        {"3D Action Hero (Zone Hero Base)", "3D", "Base para jogos de ação com movimentação tridimensional e renderização acelerada.", "Ação 3D • Controles • Alpha"}
    };

    float cardW = isUltraCompact ? (availW - 16.0f * fontScale) : ((availW - 24.0f * fontScale) * 0.5f);
    float cardH = 130.0f * fontScale;

    for (int i = 0; i < 4; ++i) {
        if (!isUltraCompact && (i % 2 != 0)) ImGui::SameLine();

        ImGui::PushID(i);
        ImVec2 screenPos = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();

        bool is3D = (std::strcmp(starters[i].type, "3D") == 0);
        ImU32 headerColor = is3D ? IM_COL32(217, 119, 6, 200) : IM_COL32(37, 99, 235, 200);

        dl->AddRectFilled(screenPos, ImVec2(screenPos.x + cardW, screenPos.y + cardH), IM_COL32(15, 23, 42, 220), 8.0f * fontScale);
        dl->AddRectFilled(screenPos, ImVec2(screenPos.x + cardW, screenPos.y + 28.0f * fontScale), headerColor, 8.0f * fontScale, ImDrawFlags_RoundCornersTop);
        dl->AddRect(screenPos, ImVec2(screenPos.x + cardW, screenPos.y + cardH), IM_COL32(56, 189, 248, 80), 8.0f * fontScale, 0, 1.0f);

        ImGui::SetCursorScreenPos(ImVec2(screenPos.x + 12.0f * fontScale, screenPos.y + 6.0f * fontScale));
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s [%s]", starters[i].title, starters[i].type);

        ImGui::SetCursorScreenPos(ImVec2(screenPos.x + 12.0f * fontScale, screenPos.y + 36.0f * fontScale));
        ImGui::PushTextWrapPos(screenPos.x + cardW - 12.0f * fontScale);
        ImGui::TextWrapped("%s", starters[i].desc);
        ImGui::PopTextWrapPos();

        ImGui::SetCursorScreenPos(ImVec2(screenPos.x + 12.0f * fontScale, screenPos.y + cardH - 32.0f * fontScale));
        ImGui::TextDisabled("%s", starters[i].tags);

        ImGui::SameLine(cardW - 100.0f * fontScale);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.45f, 0.85f, 0.90f));
        if (ImGui::Button("Usar Modelo", ImVec2(90.0f * fontScale, 24.0f * fontScale))) {
            std::strncpy(m_NewProjectName, starters[i].title, sizeof(m_NewProjectName) - 1);
            m_NewProjectTemplate = is3D ? 1 : 0;
            m_ShowCreateModal = true;
        }
        ImGui::PopStyleColor();

        ImGui::SetCursorScreenPos(ImVec2(screenPos.x, screenPos.y + cardH + 12.0f * fontScale));
        ImGui::PopID();
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void MainView::RenderDocumentationHub(bool /*isUltraCompact*/, bool /*isCompact*/) {
    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;
    float availW = ImGui::GetContentRegionAvail().x;
    float availH = ImGui::GetContentRegionAvail().y - 28.0f * fontScale;

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.07f, 0.09f, 0.13f, 0.70f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f * fontScale);
    ImGui::BeginChild("DocsScroll", ImVec2(availW, availH), true);

    ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.98f, 1.0f), "Central de Documentação & Guias Rápidos");
    ImGui::TextDisabled("Aprenda a arquitetura da Sharp Engine, atalhos do teclado e boas práticas.");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    if (ImGui::CollapsingHeader("1. Estrutura de Arquivos e Pastas", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextWrapped("Cada projeto criado na Sharp Engine é organizado automaticamente em subpastas:");
        ImGui::BulletText("Assets/  - Texturas, spritesheets, áudios e recursos visuais.");
        ImGui::BulletText("Scenes/  - Arquivos de cenas e níveis do jogo.");
        ImGui::BulletText("Scripts/ - Código-fonte e scripts de jogabilidade.");
        ImGui::BulletText("project.sharp - Arquivo central com metadados do projeto (chave=valor).");
    }

    if (ImGui::CollapsingHeader("2. Atalhos Rápidos do Editor", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::BulletText("F11       - Alternar modo Tela Cheia.");
        ImGui::BulletText("Esc       - Fechar modais ou sair do app.");
        ImGui::BulletText("Double-Click no projeto - Abrir projeto selecionado.");
    }

    if (ImGui::CollapsingHeader("3. Armazenamento e Permissões", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextWrapped("Todos os projetos são gravados em:");
        ImGui::TextColored(ImVec4(0.38f, 0.85f, 0.55f, 1.0f), "%s/{NomeDoProjeto}", Functions::MainFunctions::GetDefaultProjectsDirectory().c_str());
        ImGui::TextWrapped("No Android, a permissão de armazenamento permite que os arquivos fiquem acessíveis publicamente para edição externa em qualquer gerenciador de arquivos.");
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void MainView::RenderSettingsHub(bool /*isUltraCompact*/, bool /*isCompact*/) {
    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;
    float availW = ImGui::GetContentRegionAvail().x;
    float availH = ImGui::GetContentRegionAvail().y - 28.0f * fontScale;

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.07f, 0.09f, 0.13f, 0.70f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f * fontScale);
    ImGui::BeginChild("SettingsScroll", ImVec2(availW, availH), true);

    ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.98f, 1.0f), "Configurações da Engine & Hub");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::Text("Diretório Padrão de Projetos:");
    ImGui::TextColored(ImVec4(0.38f, 0.85f, 0.55f, 1.0f), "%s", Functions::MainFunctions::GetDefaultProjectsDirectory().c_str());
    ImGui::Spacing();

    ImGui::Text("Permissões do Sistema:");
    ImGui::BulletText("Storage (Armazenamento): Ativo (READ/WRITE / MANAGE_EXTERNAL_STORAGE)");
    ImGui::BulletText("Game Engine Capabilities: Internet, Network State, Vibrate, Wake Lock");
    ImGui::Spacing();

    ImGui::Text("Versão da Engine:");
    ImGui::TextDisabled("Sharp Engine v0.1.0-alpha (Build nativo Desktop & Android)");

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void MainView::RenderBottomStatusBar(bool isUltraCompact, bool /*isCompact*/) {
    float fontScale = ImGui::GetIO().FontGlobalScale > 0.0f ? ImGui::GetIO().FontGlobalScale : 1.0f;
    float availW = ImGui::GetContentRegionAvail().x;

    // Left status message
    if (!m_ErrorMessage.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.40f, 0.40f, 1.0f), "• %s", m_ErrorMessage.c_str());
    } else if (!m_StatusMessage.empty()) {
        ImGui::TextColored(ImVec4(0.35f, 0.85f, 0.50f, 1.0f), "• %s", m_StatusMessage.c_str());
    } else {
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.35f, 1.0f), "Diretório ativo: %s", Functions::MainFunctions::GetDefaultProjectsDirectory().c_str());
    }

    // Right status / version
    if (!isUltraCompact) {
        const char* rightText = "v0.1.0.stable.official";
        float txtW = ImGui::CalcTextSize(rightText).x;
        if (availW > txtW + 240.0f * fontScale) {
            ImGui::SameLine(ImGui::GetWindowWidth() - txtW - 24.0f * fontScale);
            ImGui::TextDisabled("%s", rightText);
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

    ImVec2 center = ImVec2(viewportSize.x * 0.5f, viewportSize.y * 0.5f);
    if (ImGui::GetMainViewport()) {
        center = ImGui::GetMainViewport()->GetCenter();
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(modalW, 0.0f));

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.06f, 0.09f, 0.14f, 0.98f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * fontScale, 16.0f * fontScale));

    if (ImGui::BeginPopupModal("Criar Novo Projeto", &m_ShowCreateModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.98f, 1.0f), "Novo Projeto Sharp Engine");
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
        ImGui::TextColored(ImVec4(0.38f, 0.85f, 0.55f, 1.0f), "%s", targetFolder.string().c_str());

        ImGui::Spacing();

        // Template Selection with styled cards
        ImGui::Text("Template da Engine:");
        ImGui::Spacing();

        float cardW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        float cardH = 58.0f * fontScale;

        // 2D Card Option
        bool is2DSelected = (m_NewProjectTemplate == 0);
        ImVec2 curPos2D = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();

        ImU32 bg2D = is2DSelected ? IM_COL32(23, 37, 84, 230) : IM_COL32(15, 23, 42, 180);
        ImU32 border2D = is2DSelected ? IM_COL32(56, 189, 248, 255) : IM_COL32(51, 65, 85, 160);
        dl->AddRectFilled(curPos2D, ImVec2(curPos2D.x + cardW, curPos2D.y + cardH), bg2D, 6.0f * fontScale);
        dl->AddRect(curPos2D, ImVec2(curPos2D.x + cardW, curPos2D.y + cardH), border2D, 6.0f * fontScale, 0, is2DSelected ? 2.0f : 1.0f);

        if (ImGui::Selectable("##Template2D", is2DSelected, 0, ImVec2(cardW, cardH))) {
            m_NewProjectTemplate = 0;
        }
        ImGui::SetCursorScreenPos(ImVec2(curPos2D.x + 10.0f * fontScale, curPos2D.y + 8.0f * fontScale));
        ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.98f, 1.0f), "■ Template 2D");
        ImGui::SetCursorScreenPos(ImVec2(curPos2D.x + 10.0f * fontScale, curPos2D.y + 28.0f * fontScale));
        ImGui::TextDisabled("Sprites, Física & Tilemaps");

        // 3D Card Option
        ImGui::SameLine();
        bool is3DSelected = (m_NewProjectTemplate == 1);
        ImVec2 curPos3D = ImGui::GetCursorScreenPos();
        ImU32 bg3D = is3DSelected ? IM_COL32(67, 26, 15, 230) : IM_COL32(15, 23, 42, 180);
        ImU32 border3D = is3DSelected ? IM_COL32(249, 115, 22, 255) : IM_COL32(51, 65, 85, 160);
        dl->AddRectFilled(curPos3D, ImVec2(curPos3D.x + cardW, curPos3D.y + cardH), bg3D, 6.0f * fontScale);
        dl->AddRect(curPos3D, ImVec2(curPos3D.x + cardW, curPos3D.y + cardH), border3D, 6.0f * fontScale, 0, is3DSelected ? 2.0f : 1.0f);

        if (ImGui::Selectable("##Template3D", is3DSelected, 0, ImVec2(cardW, cardH))) {
            m_NewProjectTemplate = 1;
        }
        ImGui::SetCursorScreenPos(ImVec2(curPos3D.x + 10.0f * fontScale, curPos3D.y + 8.0f * fontScale));
        ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.30f, 1.0f), "▲ Template 3D");
        ImGui::SetCursorScreenPos(ImVec2(curPos3D.x + 10.0f * fontScale, curPos3D.y + 28.0f * fontScale));
        ImGui::TextDisabled("Malhas, Câmeras & Luzes");

        ImGui::Spacing();
        if (!m_ErrorMessage.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "● %s", m_ErrorMessage.c_str());
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float btnH = std::max(46.0f * fontScale, ImGui::GetFrameHeight() * 1.3f);
        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float btnW = (ImGui::GetContentRegionAvail().x - spacingX) * 0.5f;

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.45f, 0.85f, 0.90f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.55f, 0.95f, 1.0f));
        if (ImGui::Button("Criar & Iniciar", ImVec2(btnW, btnH))) {
            std::string tType = (m_NewProjectTemplate == 1) ? "3D" : "2D";
            if (TriggerCreateProject(m_NewProjectName, m_NewProjectDir, tType)) {
                m_ShowCreateModal = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::PopStyleColor(2);

        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(btnW, btnH))) {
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

    ImVec2 center = ImVec2(viewportSize.x * 0.5f, viewportSize.y * 0.5f);
    if (ImGui::GetMainViewport()) {
        center = ImGui::GetMainViewport()->GetCenter();
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(modalW, 0.0f));

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.06f, 0.09f, 0.14f, 0.98f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * fontScale, 16.0f * fontScale));

    if (ImGui::BeginPopupModal("Importar Projeto", &m_ShowImportModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.98f, 1.0f), "Importar Projeto Existente");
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

        float btnH = std::max(46.0f * fontScale, ImGui::GetFrameHeight() * 1.3f);
        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float btnW = (ImGui::GetContentRegionAvail().x - spacingX) * 0.5f;

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.45f, 0.85f, 0.90f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.55f, 0.95f, 1.0f));
        if (ImGui::Button("Importar", ImVec2(btnW, btnH))) {
            if (TriggerImportProject(m_ImportPath)) {
                m_ShowImportModal = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::PopStyleColor(2);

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

    ImVec2 center = ImVec2(viewportSize.x * 0.5f, viewportSize.y * 0.5f);
    if (ImGui::GetMainViewport()) {
        center = ImGui::GetMainViewport()->GetCenter();
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(modalW, 0.0f));

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.06f, 0.09f, 0.14f, 0.98f));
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
