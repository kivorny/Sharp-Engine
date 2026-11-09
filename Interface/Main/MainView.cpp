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

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.040f, 0.052f, 0.075f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 16));
    ImGui::Begin("Sharp Engine - Project Hub", nullptr, windowFlags);

    RenderHeader();

    ImGui::Spacing();
    RenderProjectList();
    ImGui::Spacing();

    RenderFooterActions();

    // Render Modals
    RenderCreateProjectModal();
    RenderImportProjectModal();
    RenderDeleteConfirmModal();

    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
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
        float dotRadius = 3.5f * scale;

        ImU32 dotColor = IM_COL32(56, 189, 248, static_cast<int>(dotAlpha * 255.0f));
        drawList->AddCircleFilled(ImVec2(x, y), dotRadius, dotColor, 12);
    }
}

void MainView::RenderHeroBanner(float windowWidth, bool isUltraCompact, bool isCompact) {
    float alpha = m_HeaderAlpha;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 screenPos = ImGui::GetCursorScreenPos();

    float bannerH = isUltraCompact ? 84.0f : (isCompact ? 94.0f : 106.0f);
    ImVec2 bannerEnd(screenPos.x + windowWidth - 32.0f, screenPos.y + bannerH);

    // Decorative gradient background card with rounded corners
    dl->AddRectFilledMultiColor(
        screenPos, bannerEnd,
        IM_COL32(14, 23, 42, static_cast<int>(255 * alpha)),
        IM_COL32(23, 37, 84, static_cast<int>(240 * alpha)),
        IM_COL32(15, 23, 42, static_cast<int>(255 * alpha)),
        IM_COL32(30, 41, 59, static_cast<int>(245 * alpha))
    );

    // Subtle cyan-indigo accent glow border
    dl->AddRect(screenPos, bannerEnd, IM_COL32(56, 189, 248, static_cast<int>(130 * alpha)), 8.0f, 0, 1.5f);

    // Brand accent stripe on left edge
    dl->AddRectFilled(
        screenPos,
        ImVec2(screenPos.x + 5.0f, bannerEnd.y),
        IM_COL32(56, 189, 248, static_cast<int>(255 * alpha)),
        8.0f, ImDrawFlags_RoundCornersLeft
    );

    // Render contents inside hero banner
    float padX = 18.0f;
    float padY = isUltraCompact ? 14.0f : 18.0f;
    ImVec2 cursorInside(screenPos.x + padX, screenPos.y + padY);

    ImGui::SetCursorScreenPos(cursorInside);

    // Logo image or icon
    float logoSize = isUltraCompact ? 36.0f : (isCompact ? 48.0f : 56.0f);
    if (m_HubLogoID != 0) {
        ImGui::Image(m_HubLogoID, ImVec2(logoSize, logoSize), ImVec2(0, 0), ImVec2(1, 1), ImVec4(1.0f, 1.0f, 1.0f, alpha));
        ImGui::SameLine();
    }

    // Title & Subtitle block
    ImGui::BeginGroup();
    {
        ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.98f, alpha), "SHARP ENGINE");
        if (!isUltraCompact) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.85f, 0.90f, 0.96f, alpha), "v0.1.0");
        }
        ImGui::TextColored(ImVec4(0.60f, 0.67f, 0.78f, alpha),
            isUltraCompact ? "Gerenciador de Jogos" : "Studio Hub  -  Gerenciador & Criador de Jogos 2D/3D");
    }
    ImGui::EndGroup();

    // Stats pill cards on wide displays
    if (!isUltraCompact && !isCompact && windowWidth > 640.0f) {
        size_t count2D = 0, count3D = 0;
        for (const auto& p : m_Projects) {
            if (p.templateType == "3D") count3D++;
            else count2D++;
        }

        float pillRight = bannerEnd.x - 16.0f;
        float pillW = 105.0f;
        float pillH = 46.0f;
        float pillY = screenPos.y + (bannerH - pillH) * 0.5f;

        // Total projects pill
        ImVec2 p0(pillRight - pillW, pillY);
        ImVec2 p1(pillRight, pillY + pillH);
        dl->AddRectFilled(p0, p1, IM_COL32(30, 41, 59, static_cast<int>(200 * alpha)), 6.0f);
        dl->AddRect(p0, p1, IM_COL32(71, 85, 105, static_cast<int>(180 * alpha)), 6.0f);

        ImGui::SetCursorScreenPos(ImVec2(p0.x + 10.0f, p0.y + 6.0f));
        ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.98f, alpha), "%zu Projetos", m_Projects.size());
        ImGui::SetCursorScreenPos(ImVec2(p0.x + 10.0f, p0.y + 24.0f));
        ImGui::TextColored(ImVec4(0.60f, 0.67f, 0.78f, alpha), "%zu 2D  |  %zu 3D", count2D, count3D);
    }

    // Advance cursor past banner
    ImGui::SetCursorScreenPos(ImVec2(screenPos.x, bannerEnd.y + 12.0f));
}

void MainView::RenderToolbar(float windowWidth, bool isUltraCompact, bool isCompact) {
    float btnH = isUltraCompact ? 48.0f : 44.0f;

    char searchBuf[128];
    std::strncpy(searchBuf, m_SearchFilter.c_str(), sizeof(searchBuf) - 1);
    searchBuf[sizeof(searchBuf) - 1] = '\0';

    if (isUltraCompact) {
        // Ultra-compact phone portrait: two full-sized action buttons, followed by full-width search input
        float btnW = (windowWidth - 40.0f) * 0.5f;
        if (ImGui::Button("⚡ + Novo Projeto", ImVec2(btnW, btnH))) {
            m_ShowCreateModal = true;
            m_ErrorMessage.clear();
        }
        ImGui::SameLine();
        if (ImGui::Button("📂 Importar", ImVec2(btnW, btnH))) {
            m_ShowImportModal = true;
            m_ErrorMessage.clear();
        }

        ImGui::Spacing();
        bool hasSearch = !m_SearchFilter.empty();
        float clearBtnW = hasSearch ? 40.0f : 0.0f;
        float inputW = windowWidth - 32.0f - (hasSearch ? (clearBtnW + 8.0f) : 0.0f);

        ImGui::SetNextItemWidth(inputW);
        if (ImGui::InputTextWithHint("##Search", "🔍 Buscar projetos por nome ou caminho...", searchBuf, sizeof(searchBuf))) {
            m_SearchFilter = searchBuf;
        }
        if (hasSearch) {
            ImGui::SameLine();
            if (ImGui::Button("✕##ClearSearch", ImVec2(clearBtnW, 0))) {
                m_SearchFilter.clear();
            }
        }
    } else if (isCompact) {
        // Compact phone landscape / small tablet (480-720px)
        float btnW1 = 150.0f;
        float btnW2 = 120.0f;
        if (ImGui::Button("⚡ + Novo Projeto", ImVec2(btnW1, btnH))) {
            m_ShowCreateModal = true;
            m_ErrorMessage.clear();
        }
        ImGui::SameLine();
        if (ImGui::Button("📂 Importar", ImVec2(btnW2, btnH))) {
            m_ShowImportModal = true;
            m_ErrorMessage.clear();
        }

        ImGui::SameLine();
        bool hasSearch = !m_SearchFilter.empty();
        float clearBtnW = hasSearch ? 36.0f : 0.0f;
        float inputW = windowWidth - (btnW1 + btnW2 + 56.0f + (hasSearch ? (clearBtnW + 8.0f) : 0.0f));
        if (inputW > 80.0f) {
            ImGui::SetNextItemWidth(inputW);
            if (ImGui::InputTextWithHint("##Search", "🔍 Filtrar projetos...", searchBuf, sizeof(searchBuf))) {
                m_SearchFilter = searchBuf;
            }
            if (hasSearch) {
                ImGui::SameLine();
                if (ImGui::Button("✕##ClearSearch", ImVec2(clearBtnW, 0))) {
                    m_SearchFilter.clear();
                }
            }
        }
    } else {
        // Wide viewport / desktop (>=720px)
        float btnW1 = 170.0f;
        float btnW2 = 150.0f;
        if (ImGui::Button("⚡ + Novo Projeto", ImVec2(btnW1, btnH))) {
            m_ShowCreateModal = true;
            m_ErrorMessage.clear();
        }
        ImGui::SameLine();
        if (ImGui::Button("📂 Importar Projeto", ImVec2(btnW2, btnH))) {
            m_ShowImportModal = true;
            m_ErrorMessage.clear();
        }

        bool hasSearch = !m_SearchFilter.empty();
        float searchW = std::min(320.0f, windowWidth - (btnW1 + btnW2 + 100.0f));
        if (searchW > 120.0f) {
            float clearBtnW = hasSearch ? 36.0f : 0.0f;
            ImGui::SameLine(windowWidth - searchW - (hasSearch ? (clearBtnW + 28.0f) : 20.0f));
            ImGui::SetNextItemWidth(searchW);
            if (ImGui::InputTextWithHint("##Search", "🔍 Buscar por nome ou diretório...", searchBuf, sizeof(searchBuf))) {
                m_SearchFilter = searchBuf;
            }
            if (hasSearch) {
                ImGui::SameLine();
                if (ImGui::Button("✕##ClearSearch", ImVec2(clearBtnW, 0))) {
                    m_SearchFilter.clear();
                }
            }
        }
    }
}

void MainView::RenderHeader() {
    float alpha = m_HeaderAlpha;
    float offsetY = m_HeaderOffsetY;

    ImVec2 currentCursor = ImGui::GetCursorPos();
    ImGui::SetCursorPos(ImVec2(currentCursor.x, currentCursor.y + offsetY));

    float windowWidth = ImGui::GetWindowWidth();
    bool isUltraCompact = (windowWidth < 480.0f);
    bool isCompact = (windowWidth < 720.0f);

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);

    // Hero Branding Card
    RenderHeroBanner(windowWidth, isUltraCompact, isCompact);

    // Modern Toolbar / Search row
    RenderToolbar(windowWidth, isUltraCompact, isCompact);

    ImGui::PopStyleVar();
}

void MainView::RenderEmptyState(bool isUltraCompact) {
    ImGui::Spacing();
    ImGui::Spacing();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 avail = ImGui::GetContentRegionAvail();
    ImVec2 pos = ImGui::GetCursorScreenPos();

    float boxW = avail.x;
    float boxH = std::max(180.0f, avail.y - 20.0f);
    ImVec2 boxEnd(pos.x + boxW, pos.y + boxH);

    dl->AddRectFilled(pos, boxEnd, IM_COL32(15, 23, 42, 140), 8.0f);
    dl->AddRect(pos, boxEnd, IM_COL32(51, 65, 85, 120), 8.0f);

    ImGui::SetCursorScreenPos(ImVec2(pos.x + 20.0f, pos.y + (isUltraCompact ? 24.0f : 36.0f)));

    if (m_Projects.empty()) {
        ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.98f, 1.0f), "  Bem-vindo ao Sharp Engine!");
        ImGui::Spacing();
        ImGui::TextWrapped("Voce ainda nao possui projetos criados ou importados nesta maquina.");
        ImGui::TextDisabled("Crie um novo projeto com o template 2D ou 3D para comecar o desenvolvimento.");

        ImGui::Spacing();
        ImGui::Spacing();

        float btnW = isUltraCompact ? (boxW - 40.0f) : 240.0f;
        if (ImGui::Button("⚡ Criar Meu Primeiro Projeto", ImVec2(btnW, 46.0f))) {
            m_ShowCreateModal = true;
            m_ErrorMessage.clear();
        }
        if (!isUltraCompact) {
            ImGui::SameLine();
        } else {
            ImGui::Spacing();
        }
        if (ImGui::Button("📂 Importar Projeto Existente", ImVec2(btnW, 46.0f))) {
            m_ShowImportModal = true;
            m_ErrorMessage.clear();
        }
    } else {
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.30f, 1.0f), "  Nenhum projeto encontrado");
        ImGui::Spacing();
        ImGui::TextWrapped("Nenhum projeto corresponde ao filtro de busca '%s'.", m_SearchFilter.c_str());

        ImGui::Spacing();
        ImGui::Spacing();

        if (ImGui::Button("Limpar Filtro de Busca", ImVec2(180.0f, 44.0f))) {
            m_SearchFilter.clear();
        }
    }
}

void MainView::RenderProjectList() {
    auto filteredIndices = GetFilteredProjectIndices();

    float windowWidth = ImGui::GetWindowWidth();
    bool isUltraCompact = (windowWidth < 480.0f);
    bool isCompact = (windowWidth < 720.0f);

    // Section header above list
    ImGui::TextColored(ImVec4(0.70f, 0.78f, 0.90f, 1.0f), "Meus Projetos Recentes");
    if (!m_Projects.empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("(%zu exibidos)", filteredIndices.size());
    }

    // Reserve comfortable space for footer action bar and status notifications
    float footerHeightReserved = isUltraCompact ? 120.0f : (isCompact ? 100.0f : 80.0f);
    float availableHeight = ImGui::GetContentRegionAvail().y - footerHeightReserved;
    if (availableHeight < 140.0f) availableHeight = 140.0f;

    ImGui::BeginChild("ProjectListScroll", ImVec2(0, availableHeight), true);

    if (m_IntroState == HubIntroState::InitialEmpty || m_IntroState == HubIntroState::HeaderEnter || m_IntroState == HubIntroState::LoadingSpinner) {
        ImVec2 listCenter(
            ImGui::GetWindowPos().x + ImGui::GetWindowWidth() * 0.5f,
            ImGui::GetWindowPos().y + availableHeight * 0.5f
        );

        if (m_SpinnerAlpha > 0.001f) {
            RenderOrbitingDotsSpinner(listCenter, 24.0f, m_SpinnerAlpha, m_SpinnerScale);
        }
    } else {
        if (filteredIndices.empty()) {
            RenderEmptyState(isUltraCompact);
        } else {
            for (size_t visualIndex = 0; visualIndex < filteredIndices.size(); ++visualIndex) {
                size_t idx = filteredIndices[visualIndex];
                const auto& proj = m_Projects[idx];
                bool isSelected = (m_SelectedIndex == static_cast<int>(idx));

                // Sequential Stagger Card Animation
                float delay = static_cast<float>(visualIndex) * 0.08f;
                float cardProgress = 1.0f;
                float cardAlpha = 1.0f;
                float cardScale = 1.0f;

                if (m_IntroState == HubIntroState::CardsStaggerEnter) {
                    if (m_CardsTimer < delay) {
                        continue;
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

                bool is3D = (proj.templateType == "3D");
                ImVec4 badgeColor = is3D ? ImVec4(1.0f, 0.60f, 0.28f, cardAlpha) : ImVec4(0.22f, 0.74f, 0.98f, cardAlpha);
                ImU32 accentBorder = is3D ? IM_COL32(249, 115, 22, static_cast<int>(200 * cardAlpha))
                                         : IM_COL32(56, 189, 248, static_cast<int>(200 * cardAlpha));

                // Generous card height for high readability and finger touchability
                const float cardHeight = isUltraCompact ? 96.0f : (isCompact ? 86.0f : 88.0f);
                std::string selectableLabel = "##Card_" + std::to_string(idx);
                ImVec2 cursorPos = ImGui::GetCursorPos();
                ImVec2 screenCursor = ImGui::GetCursorScreenPos();
                float contentRegionW = ImGui::GetContentRegionAvail().x;

                // Animate entrance slide
                float indentX = (1.0f - std::min(cardScale, 1.0f)) * 24.0f;
                ImGui::SetCursorPos(ImVec2(cursorPos.x + indentX, cursorPos.y));

                // Draw rich card container background
                ImDrawList* dl = ImGui::GetWindowDrawList();
                ImVec2 p0(screenCursor.x + indentX, screenCursor.y);
                ImVec2 p1(p0.x + contentRegionW, p0.y + cardHeight);

                if (isSelected) {
                    dl->AddRectFilled(p0, p1, IM_COL32(23, 37, 84, static_cast<int>(180 * cardAlpha)), 8.0f);
                    dl->AddRect(p0, p1, IM_COL32(56, 189, 248, static_cast<int>(230 * cardAlpha)), 8.0f, 0, 2.0f);
                    // Left glow indicator
                    dl->AddRectFilled(p0, ImVec2(p0.x + 5.0f, p1.y), accentBorder, 8.0f, ImDrawFlags_RoundCornersLeft);
                } else {
                    dl->AddRectFilled(p0, p1, IM_COL32(15, 23, 42, static_cast<int>(150 * cardAlpha)), 8.0f);
                    dl->AddRect(p0, p1, IM_COL32(30, 41, 59, static_cast<int>(180 * cardAlpha)), 8.0f, 0, 1.0f);
                }

                if (ImGui::Selectable(selectableLabel.c_str(), isSelected, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0, cardHeight))) {
                    m_SelectedIndex = static_cast<int>(idx);
                    if (ImGui::IsMouseDoubleClicked(0)) {
                        TriggerOpenProject(static_cast<int>(idx));
                    }
                }

                // Card inner content layout
                float contentLeft = cursorPos.x + indentX + 16.0f;
                float winW = ImGui::GetWindowWidth();

                // Row 1: Template Badge + Project Name + Engine Version Badge
                ImGui::SetCursorPos(ImVec2(contentLeft, cursorPos.y + 10.0f));
                ImGui::TextColored(badgeColor, is3D ? "▲ [3D]" : "■ [2D]");
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, cardAlpha), "%s", proj.name.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("• v%s", proj.engineVersion.c_str());

                // Row 2: Formatted project path
                ImGui::SetCursorPos(ImVec2(contentLeft, cursorPos.y + 36.0f));
                std::string displayPath = proj.path;
                if (isUltraCompact && displayPath.length() > 34) {
                    displayPath = "..." + displayPath.substr(displayPath.length() - 31);
                }
                ImGui::TextDisabled("📁 %s", displayPath.c_str());

                // Row 3 / Actions: Modification date and quick action buttons
                ImGui::SetCursorPos(ImVec2(contentLeft, cursorPos.y + 60.0f));
                std::string dateStr = FormatTimestamp(proj.lastModified);
                ImGui::TextColored(ImVec4(0.55f, 0.65f, 0.75f, cardAlpha), "🕒 Modificado: %s", dateStr.c_str());

                // Direct action buttons on wide / compact views
                if (isUltraCompact) {
                    float openBtnW = 68.0f;
                    ImGui::SetCursorPos(ImVec2(winW - openBtnW - 28.0f, cursorPos.y + 54.0f));
                    if (ImGui::Button("Abrir##CardBtn", ImVec2(openBtnW, 30.0f))) {
                        TriggerOpenProject(static_cast<int>(idx));
                    }
                } else {
                    float btnW = 76.0f;
                    ImGui::SetCursorPos(ImVec2(winW - (btnW * 2.0f + 42.0f), cursorPos.y + 24.0f));
                    if (ImGui::Button("▶ Executar##CardBtn", ImVec2(btnW, 38.0f))) {
                        TriggerRunProject(static_cast<int>(idx));
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Abrir##CardBtn", ImVec2(btnW, 38.0f))) {
                        TriggerOpenProject(static_cast<int>(idx));
                    }
                }

                ImGui::SetCursorPos(ImVec2(cursorPos.x, cursorPos.y + cardHeight + 6.0f));

                ImGui::PopStyleVar();
                ImGui::PopID();
            }
        }
    }

    ImGui::EndChild();
}

void MainView::RenderFooterActions() {
    bool hasSelection = (m_SelectedIndex >= 0 && m_SelectedIndex < static_cast<int>(m_Projects.size()));
    float winW = ImGui::GetWindowWidth();
    bool isUltraCompact = (winW < 480.0f);
    bool isCompact = (winW < 720.0f);
    float btnH = isUltraCompact ? 48.0f : 44.0f;

    if (!hasSelection) {
        ImGui::BeginDisabled();
    }

    if (isUltraCompact) {
        float halfW = (winW - 40.0f) * 0.5f;
        if (ImGui::Button("🚀 Abrir Projeto", ImVec2(halfW, btnH))) {
            TriggerOpenProject();
        }
        ImGui::SameLine();
        if (ImGui::Button("▶ Executar Jogo", ImVec2(halfW, btnH))) {
            TriggerRunProject();
        }

        ImGui::Spacing();
        if (ImGui::Button("🗑 Remover da Lista", ImVec2(winW - 32.0f, 38.0f))) {
            m_ShowDeleteModal = true;
            m_DeleteFromDisk = false;
        }
    } else if (isCompact) {
        float btnW1 = (winW - 48.0f) * 0.38f;
        float btnW2 = (winW - 48.0f) * 0.32f;
        float btnW3 = (winW - 48.0f) * 0.30f;

        if (ImGui::Button("🚀 Editar / Abrir", ImVec2(btnW1, btnH))) {
            TriggerOpenProject();
        }
        ImGui::SameLine();
        if (ImGui::Button("▶ Executar Jogo", ImVec2(btnW2, btnH))) {
            TriggerRunProject();
        }
        ImGui::SameLine();
        if (ImGui::Button("🗑 Remover", ImVec2(btnW3, btnH))) {
            m_ShowDeleteModal = true;
            m_DeleteFromDisk = false;
        }
    } else {
        float btnW1 = 160.0f;
        float btnW2 = 140.0f;
        float btnW3 = 160.0f;

        if (ImGui::Button("🚀 Editar / Abrir", ImVec2(btnW1, btnH))) {
            TriggerOpenProject();
        }
        ImGui::SameLine();
        if (ImGui::Button("▶ Executar Jogo", ImVec2(btnW2, btnH))) {
            TriggerRunProject();
        }
        ImGui::SameLine();
        if (ImGui::Button("🗑 Remover da Lista", ImVec2(btnW3, btnH))) {
            m_ShowDeleteModal = true;
            m_DeleteFromDisk = false;
        }
    }

    if (!hasSelection) {
        ImGui::EndDisabled();
    }

    // Status or feedback notification line
    if (isUltraCompact || isCompact) {
        ImGui::Spacing();
    } else {
        ImGui::SameLine();
    }

    if (!m_ErrorMessage.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "● Erro: %s", m_ErrorMessage.c_str());
    } else if (!m_StatusMessage.empty()) {
        ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f), "● %s", m_StatusMessage.c_str());
    }
}

void MainView::RenderCreateProjectModal() {
    if (m_ShowCreateModal) {
        ImGui::OpenPopup("Criar Novo Projeto");
    }

    ImVec2 viewportSize = ImGui::GetIO().DisplaySize;
    if (ImGui::GetMainViewport()) {
        viewportSize = ImGui::GetMainViewport()->Size;
    }
    float modalW = std::min(580.0f, std::max(300.0f, viewportSize.x * 0.94f));
    float modalH = std::min(480.0f, std::max(320.0f, viewportSize.y * 0.92f));

    ImVec2 center = ImVec2(viewportSize.x * 0.5f, viewportSize.y * 0.5f);
    if (ImGui::GetMainViewport()) {
        center = ImGui::GetMainViewport()->GetCenter();
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(modalW, modalH));

    if (ImGui::BeginPopupModal("Criar Novo Projeto", &m_ShowCreateModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.98f, 1.0f), "⚡ Novo Projeto Sharp Engine");
        ImGui::TextDisabled("Configure as informacoes basicas e template do seu jogo");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Project Name
        ImGui::Text("Nome do Projeto:");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##ProjName", m_NewProjectName, sizeof(m_NewProjectName));

        ImGui::Spacing();

        // Target Directory
        ImGui::Text("Diretório de Destino:");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##ProjDir", m_NewProjectDir, sizeof(m_NewProjectDir));

        ImGui::Spacing();

        // Template Selection with visual cards
        ImGui::Text("Template da Engine:");
        ImGui::RadioButton("■ 2D (Sharp 2D Engine - Sprites, Fisica & Tilemaps)", &m_NewProjectTemplate, 0);
        ImGui::Spacing();
        ImGui::RadioButton("▲ 3D (Sharp 3D Engine - Malhas, Cameras & Iluminacao)", &m_NewProjectTemplate, 1);

        ImGui::Spacing();
        if (!m_ErrorMessage.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "● %s", m_ErrorMessage.c_str());
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float btnH = 48.0f;
        float btnW = (ImGui::GetContentRegionAvail().x - 12.0f) * 0.5f;

        if (ImGui::Button("Criar & Iniciar", ImVec2(btnW, btnH))) {
            std::string tType = (m_NewProjectTemplate == 1) ? "3D" : "2D";
            if (TriggerCreateProject(m_NewProjectName, m_NewProjectDir, tType)) {
                m_ShowCreateModal = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(btnW, btnH))) {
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

    ImVec2 viewportSize = ImGui::GetIO().DisplaySize;
    if (ImGui::GetMainViewport()) {
        viewportSize = ImGui::GetMainViewport()->Size;
    }
    float modalW = std::min(540.0f, std::max(300.0f, viewportSize.x * 0.94f));
    float modalH = std::min(340.0f, std::max(260.0f, viewportSize.y * 0.88f));

    ImVec2 center = ImVec2(viewportSize.x * 0.5f, viewportSize.y * 0.5f);
    if (ImGui::GetMainViewport()) {
        center = ImGui::GetMainViewport()->GetCenter();
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(modalW, modalH));

    if (ImGui::BeginPopupModal("Importar Projeto", &m_ShowImportModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.98f, 1.0f), "📂 Importar Projeto Existente");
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

        float btnH = 48.0f;
        float btnW = (ImGui::GetContentRegionAvail().x - 12.0f) * 0.5f;

        if (ImGui::Button("Importar", ImVec2(btnW, btnH))) {
            if (TriggerImportProject(m_ImportPath)) {
                m_ShowImportModal = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(btnW, btnH))) {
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

    ImVec2 viewportSize = ImGui::GetIO().DisplaySize;
    if (ImGui::GetMainViewport()) {
        viewportSize = ImGui::GetMainViewport()->Size;
    }
    float modalW = std::min(500.0f, std::max(300.0f, viewportSize.x * 0.94f));
    float modalH = std::min(320.0f, std::max(240.0f, viewportSize.y * 0.88f));

    ImVec2 center = ImVec2(viewportSize.x * 0.5f, viewportSize.y * 0.5f);
    if (ImGui::GetMainViewport()) {
        center = ImGui::GetMainViewport()->GetCenter();
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(modalW, modalH));

    if (ImGui::BeginPopupModal("Confirmar Remoção", &m_ShowDeleteModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(1.0f, 0.40f, 0.40f, 1.0f), "🗑 Remover Projeto");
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

        float btnH = 48.0f;
        float btnW = (ImGui::GetContentRegionAvail().x - 12.0f) * 0.5f;

        if (ImGui::Button("Confirmar", ImVec2(btnW, btnH))) {
            TriggerRemoveProject(m_DeleteFromDisk);
            m_ShowDeleteModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(btnW, btnH))) {
            m_ShowDeleteModal = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}

} // namespace Sharp::Interface
