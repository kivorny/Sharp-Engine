#include "Interface/Editor/EditorView.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include <algorithm>
#include <cmath>

namespace Sharp::Interface {

namespace {

// Helper to render procedural 3-line hamburger icon inside a button
bool HamburgerButton(const char* strId, const ImVec2& size) {
    ImGuiIO& io = ImGui::GetIO();
    float scale = (io.FontGlobalScale > 0.0f) ? io.FontGlobalScale : 1.0f;

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.149f, 0.176f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));

    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::Button(strId, size);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Enlarge hamburger bars for high-DPI and mobile touch screens
    float barW = std::min(size.x * 0.52f, 22.0f * scale);
    float barH = std::max(2.5f * scale, 3.0f);
    float spacingY = std::max(4.5f * scale, 5.0f);
    float totalH = 3.0f * barH + 2.0f * spacingY;

    float startX = pos.x + (size.x - barW) * 0.5f;
    float startY = pos.y + (size.y - totalH) * 0.5f;

    ImU32 col = ImGui::GetColorU32(ImGuiCol_Text);
    for (int i = 0; i < 3; ++i) {
        float y = startY + static_cast<float>(i) * (barH + spacingY);
        dl->AddRectFilled(ImVec2(startX, y), ImVec2(startX + barW, y + barH), col, 1.5f * scale);
    }

    ImGui::PopStyleColor(3);
    return clicked;
}

// Helper to render a Play button with a sideways triangle icon (no emojis)
bool PlayIconButton(const char* strId, const ImVec2& size, bool isPlaying) {
    ImGuiIO& io = ImGui::GetIO();
    float scale = (io.FontGlobalScale > 0.0f) ? io.FontGlobalScale : 1.0f;

    if (isPlaying) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.60f, 0.40f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.0f, 0.70f, 0.48f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.0f, 0.50f, 0.35f, 1.0f));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.149f, 0.176f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));
    }

    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::Button(strId, size);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 iconColor = isPlaying ? IM_COL32(255, 255, 255, 255) : ImGui::GetColorU32(ImGuiCol_Text);

    // Sideways triangle icon pointing right: enlarged for mobile visibility
    float triW = std::min(size.x * 0.38f, 16.0f * scale);
    float triH = std::min(size.y * 0.46f, 18.0f * scale);
    float cx = pos.x + size.x * 0.5f;
    float cy = pos.y + size.y * 0.5f;

    ImVec2 p0(cx - triW * 0.45f, cy - triH * 0.5f);
    ImVec2 p1(cx - triW * 0.45f, cy + triH * 0.5f);
    ImVec2 p2(cx + triW * 0.55f, cy);

    dl->AddTriangleFilled(p0, p1, p2, iconColor);

    ImGui::PopStyleColor(3);
    return clicked;
}

// Helper to render a Restart / Reload button with a circular arrow icon (no emojis)
bool RestartIconButton(const char* strId, const ImVec2& size) {
    ImGuiIO& io = ImGui::GetIO();
    float scale = (io.FontGlobalScale > 0.0f) ? io.FontGlobalScale : 1.0f;

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.149f, 0.176f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));

    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::Button(strId, size);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 iconColor = ImGui::GetColorU32(ImGuiCol_Text);

    float cx = pos.x + size.x * 0.5f;
    float cy = pos.y + size.y * 0.5f;
    float r = std::min(size.y * 0.25f, 9.0f * scale);
    float th = std::max(2.4f * scale, 2.5f);

    // Draw circular arc of ~280 degrees
    constexpr float PI = 3.1415926535f;
    float aMin = -PI * 0.45f;
    float aMax = PI * 1.15f;
    dl->PathArcTo(ImVec2(cx, cy), r, aMin, aMax, 20);
    dl->PathStroke(iconColor, 0, th);

    // Draw arrowhead at end of arc (aMax)
    float endX = cx + r * std::cos(aMax);
    float endY = cy + r * std::sin(aMax);
    float headSize = std::max(4.8f * scale, 5.0f);

    ImVec2 tip(endX, endY);
    ImVec2 base1(endX - headSize * 0.75f, endY - headSize * 0.95f);
    ImVec2 base2(endX + headSize * 0.95f, endY - headSize * 0.4f);
    dl->AddTriangleFilled(tip, base1, base2, iconColor);

    ImGui::PopStyleColor(3);
    return clicked;
}

} // namespace

EditorView::EditorView() {
}

EditorView::~EditorView() {
}

void EditorView::SetHamburgerMenuOpen(bool open) noexcept {
    m_ShowHamburgerMenu = open;
    if (open) {
        m_OpenHamburgerMenuRequested = true;
    }
}

void EditorView::SetWorkspaceMode(WorkspaceMode mode) {
    m_WorkspaceMode = mode;
    if (mode == WorkspaceMode::Mode2D) {
        m_Functions.SetViewMode(Functions::EditorViewMode::Mode2D);
    } else if (mode == WorkspaceMode::Mode3D) {
        m_Functions.SetViewMode(Functions::EditorViewMode::Mode3D);
    }
}

bool EditorView::OpenProject(const std::string& projectPath) {
    m_ShouldReturnToHub = false;
    m_CurrentProjectPath = projectPath;
    m_IsModified = false;
    m_ShowHamburgerMenu = false;
    m_OpenHamburgerMenuRequested = false;
    m_ShowProjectHub = false;
    m_ShowExportHub = false;
    m_ShowRestartConfirmModal = false;
    m_ShowExitConfirmModal = false;
    m_SaveError.clear();
    return m_Functions.LoadProject(projectPath);
}

void EditorView::CloseProject(bool saveModifications) {
    if (saveModifications && IsModified()) {
        // Salva os arquivos novos e modificados na pasta do projeto (Sharp Projects)
        if (!m_Functions.SaveProject()) {
            m_IsModified = true;
            m_SaveError = "Não foi possível salvar o projeto. Verifique o espaço e as permissões e tente novamente.";
            m_ShowExitConfirmModal = true;
            return;
        }
    } else {
        // Sai sem salvar: descarta tudo que está só na memória
        m_Functions.DiscardUnsavedChanges();
    }
    m_SaveError.clear();
    m_Functions.CloseProject();
    m_ShouldReturnToHub = true;
    m_CurrentProjectPath.clear();
    m_IsModified = false;
    m_ShowHamburgerMenu = false;
    m_OpenHamburgerMenuRequested = false;
    m_ShowProjectHub = false;
    m_ShowExportHub = false;
    m_ShowRestartConfirmModal = false;
    m_ShowExitConfirmModal = false;
}

void EditorView::RestartEditor(bool saveModifications) {
    if (saveModifications && IsModified()) {
        // Salva os arquivos novos e modificados na pasta do projeto (Sharp Projects)
        if (!m_Functions.SaveProject()) {
            m_IsModified = true;
            m_SaveError = "Não foi possível salvar o projeto. Verifique o espaço e as permissões e tente novamente.";
            m_ShowRestartConfirmModal = true;
            return;
        }
    } else {
        // Reinicia sem salvar: descarta tudo que está só na memória
        m_Functions.DiscardUnsavedChanges();
    }

    const std::string projPath = m_CurrentProjectPath;
    m_SaveError.clear();

    // Fecha o editor atual por completo...
    m_Functions.CloseProject();
    m_Functions = Functions::EditorFunctions();

    // ...e inicia um editor novo, do zero, do mesmo projeto
    m_ShouldReturnToHub = false;
    m_WorkspaceMode = WorkspaceMode::Mode2D;
    m_IsModified = false;
    m_ShowRestartConfirmModal = false;
    m_ShowExitConfirmModal = false;
    m_ShowHamburgerMenu = false;
    m_OpenHamburgerMenuRequested = false;
    m_ShowProjectHub = false;
    m_ShowExportHub = false;

    if (!projPath.empty() && m_Functions.LoadProject(projPath)) {
        m_CurrentProjectPath = projPath;
        m_Functions.SetPlayState(Functions::EditorPlayState::Stopped);
        m_Functions.AddLog("[INFO] Editor reiniciado com sucesso.");
    } else if (!projPath.empty()) {
        // Projeto não pôde ser reaberto: volta para a página principal
        m_CurrentProjectPath.clear();
        m_ShouldReturnToHub = true;
    }
}

bool EditorView::IsPlaying() const noexcept {
    return m_Functions.GetPlayState() == Functions::EditorPlayState::Playing;
}

void EditorView::TriggerPlayToggle() {
    if (IsPlaying()) {
        m_Functions.SetPlayState(Functions::EditorPlayState::Stopped);
    } else {
        m_Functions.SetPlayState(Functions::EditorPlayState::Playing);
    }
}

void EditorView::TriggerRestartPlay() {
    m_Functions.SetPlayState(Functions::EditorPlayState::Stopped);
    m_Functions.SetPlayState(Functions::EditorPlayState::Playing);
}

void EditorView::TriggerMenuOption(const std::string& option) {
    if (option == "Projeto") {
        m_ShowProjectHub = true;
        m_ShowHamburgerMenu = false;
    } else if (option == "Export") {
        m_ShowExportHub = true;
        m_ShowHamburgerMenu = false;
    } else if (option == "Reiniciar Editor") {
        m_ShowHamburgerMenu = false;
        m_SaveError.clear();
        if (IsModified()) {
            m_ShowRestartConfirmModal = true;
        } else {
            RestartEditor(false);
        }
    } else if (option == "Sair") {
        m_ShowHamburgerMenu = false;
        m_SaveError.clear();
        if (IsModified()) {
            m_ShowExitConfirmModal = true;
        } else {
            CloseProject(false);
        }
    }
}

void EditorView::Update(float /*deltaTime*/) {
}

void EditorView::UpdateAndRender() {
    ImGuiIO& io = ImGui::GetIO();
    UpdateAndRender(io.DeltaTime > 0.0f ? io.DeltaTime : (1.0f / 60.0f));
}

void EditorView::UpdateAndRender(float deltaTime) {
    Update(deltaTime);

    ImGuiIO& io = ImGui::GetIO();
    float scale = (io.FontGlobalScale > 0.0f) ? io.FontGlobalScale : 1.0f;

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);

    ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoTitleBar |
                                   ImGuiWindowFlags_NoResize |
                                   ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoScrollbar |
                                   ImGuiWindowFlags_NoCollapse |
                                   ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.051f, 0.067f, 0.090f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale, 6.0f * scale));

    ImGui::Begin("SharpEngineEditorView", nullptr, windowFlags);

    // 1. Render Top Bar: Hamburger, 5 Mode buttons, 2 Top-Right buttons (Play, Restart)
    RenderTopBar(scale);

    // 2. Render Floating Hubs and Modals
    RenderHamburgerMenuModal(scale);
    RenderProjectHub(scale);
    RenderExportHub(scale);
    RenderRestartConfirmModal(scale);
    RenderExitConfirmModal(scale);

    ImGui::End();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

void EditorView::RenderTopBar(float scale) {
    // Generously sized scene top bar for touch screens and mobile displays
    float barH = std::max(52.0f * scale, ImGui::GetFrameHeight() * 1.75f);
    float availW = ImGui::GetContentRegionAvail().x;
    ImVec2 screenPos = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Top Bar Background
    dl->AddRectFilled(screenPos, ImVec2(screenPos.x + availW, screenPos.y + barH),
                      IM_COL32(22, 27, 34, 255), 8.0f * scale);
    dl->AddRect(screenPos, ImVec2(screenPos.x + availW, screenPos.y + barH),
                IM_COL32(48, 54, 61, 255), 8.0f * scale, 0, 1.0f);

    float btnH = std::max(40.0f * scale, ImGui::GetFrameHeight() * 1.45f);
    float btnPadY = (barH - btnH) * 0.5f;
    float curY = screenPos.y + btnPadY;
    float curX = screenPos.x + 10.0f * scale;

    // --- LEFT: Hamburger Button (≡) ---
    float hamburgerSize = btnH;
    ImGui::SetCursorScreenPos(ImVec2(curX, curY));
    if (HamburgerButton("##HamburgerBtn", ImVec2(hamburgerSize, hamburgerSize))) {
        SetHamburgerMenuOpen(!m_ShowHamburgerMenu);
    }

    // --- RIGHT: Play and Restart buttons ---
    // Enlarge buttons and provide safe distance to avoid misclicks on fingers
    float playBtnW = std::max(46.0f * scale, ImGui::GetFrameHeight() * 1.55f);
    float restartBtnW = playBtnW;
    float rightBtnH = btnH;
    float rightSpacing = 16.0f * scale; // Increased distance between buttons to avoid misclicks
    float rightGroupW = playBtnW + rightSpacing + restartBtnW;
    float rightStartX = screenPos.x + availW - rightGroupW - 10.0f * scale;

    ImGui::SetCursorScreenPos(ImVec2(rightStartX, curY));
    if (PlayIconButton("##PlayBtn", ImVec2(playBtnW, rightBtnH), IsPlaying())) {
        TriggerPlayToggle();
    }

    ImGui::SetCursorScreenPos(ImVec2(rightStartX + playBtnW + rightSpacing, curY));
    if (RestartIconButton("##RestartPlayBtn", ImVec2(restartBtnW, rightBtnH))) {
        TriggerRestartPlay();
    }

    // --- CENTER: 5 Buttons: "2D", "3D", "Scripts", "Plugins", "Assistente AI" ---
    struct ModeBtnInfo {
        WorkspaceMode mode;
        const char* label;
    };
    const ModeBtnInfo modes[] = {
        { WorkspaceMode::Mode2D, "2D" },
        { WorkspaceMode::Mode3D, "3D" },
        { WorkspaceMode::Scripts, "Scripts" },
        { WorkspaceMode::Plugins, "Plugins" },
        { WorkspaceMode::AIAssistant, "Assistente AI" }
    };

    float modeSpacing = 8.0f * scale;
    float modeBtnH = btnH;

    // Calculate total center width to center the buttons nicely
    float totalModeW = 0.0f;
    float modeWidths[5];
    for (int i = 0; i < 5; ++i) {
        float textW = ImGui::CalcTextSize(modes[i].label).x;
        modeWidths[i] = std::max(textW + 24.0f * scale, 48.0f * scale);
        totalModeW += modeWidths[i];
        if (i < 4) totalModeW += modeSpacing;
    }

    float leftBound = curX + hamburgerSize + 14.0f * scale;
    float rightBound = rightStartX - 14.0f * scale;
    float centerStartX = screenPos.x + (availW - totalModeW) * 0.5f;

    // Responsive adaptation on smaller/compact screens to avoid clipping
    if (centerStartX < leftBound) centerStartX = leftBound;
    if (centerStartX + totalModeW > rightBound) {
        float remainingSpace = std::max(0.0f, rightBound - leftBound);
        if (remainingSpace > 0.0f) {
            float availableForButtons = remainingSpace - (4.0f * 4.0f * scale);
            float scaleRatio = std::clamp(availableForButtons / totalModeW, 0.65f, 1.0f);
            modeSpacing = 4.0f * scale;
            centerStartX = leftBound;
            for (int i = 0; i < 5; ++i) {
                modeWidths[i] *= scaleRatio;
            }
        }
    }

    float modeCursorX = centerStartX;
    for (int i = 0; i < 5; ++i) {
        ImGui::SetCursorScreenPos(ImVec2(modeCursorX, curY));
        bool isActive = (m_WorkspaceMode == modes[i].mode);

        if (isActive) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.78f, 0.91f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.0f, 0.60f, 0.73f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.051f, 0.067f, 0.090f, 1.0f));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.149f, 0.176f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.85f, 0.88f, 0.92f, 1.0f));
        }

        if (ImGui::Button(modes[i].label, ImVec2(modeWidths[i], modeBtnH))) {
            SetWorkspaceMode(modes[i].mode);
        }

        ImGui::PopStyleColor(4);
        modeCursorX += modeWidths[i] + modeSpacing;
    }

    // Set cursor below top bar for scene view / future panels
    ImGui::SetCursorScreenPos(ImVec2(screenPos.x, screenPos.y + barH + 8.0f * scale));
}

void EditorView::RenderHamburgerMenuModal(float scale) {
    constexpr const char* popupId = "##HamburgerMenuPopup";

    // Request opening the popup if requested via UI or API
    if (m_OpenHamburgerMenuRequested) {
        ImGui::OpenPopup(popupId);
        m_OpenHamburgerMenuRequested = false;
    }

    // Programmatic close if menu was externally closed while popup was open
    if (!m_ShowHamburgerMenu && ImGui::IsPopupOpen(popupId)) {
        if (ImGui::BeginPopup(popupId)) {
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        return;
    }

    ImGuiIO& io = ImGui::GetIO();
    float topBarH = std::max(52.0f * scale, ImGui::GetFrameHeight() * 1.75f);
    float menuW = std::min(240.0f * scale, io.DisplaySize.x * 0.85f);
    float posX = 10.0f * scale;
    float posY = topBarH + 6.0f * scale;

    ImGui::SetNextWindowPos(ImVec2(posX, posY), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(menuW, 0.0f));

    ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoTitleBar |
                             ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoSavedSettings;

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.086f, 0.106f, 0.137f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f * scale, 10.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f * scale, 8.0f * scale));

    if (ImGui::BeginPopup(popupId, flags)) {
        m_ShowHamburgerMenu = true;
        float itemH = std::max(38.0f * scale, ImGui::GetFrameHeight() * 1.35f);
        ImVec2 btnSize(-1, itemH);

        // Option 1: Projeto
        if (ImGui::Button("Projeto", btnSize)) {
            ImGui::CloseCurrentPopup();
            TriggerMenuOption("Projeto");
        }

        // Option 2: Export
        if (ImGui::Button("Export", btnSize)) {
            ImGui::CloseCurrentPopup();
            TriggerMenuOption("Export");
        }

        ImGui::Separator();

        // Option 3: Reiniciar Editor
        if (ImGui::Button("Reiniciar Editor", btnSize)) {
            ImGui::CloseCurrentPopup();
            TriggerMenuOption("Reiniciar Editor");
        }

        // Option 4: Sair
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.58f, 0.20f, 0.22f, 1.0f));
        if (ImGui::Button("Sair", btnSize)) {
            ImGui::CloseCurrentPopup();
            TriggerMenuOption("Sair");
        }
        ImGui::PopStyleColor();

        ImGui::EndPopup();
    } else {
        // Naturally closed (e.g. by clicking outside or pressing Escape)
        m_ShowHamburgerMenu = false;
    }

    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(2);
}

void EditorView::RenderProjectHub(float scale) {
    if (!m_ShowProjectHub) return;

    ImGuiIO& io = ImGui::GetIO();
    float hubW = std::min(480.0f * scale, io.DisplaySize.x * 0.88f);
    float hubH = std::min(320.0f * scale, io.DisplaySize.y * 0.75f);
    ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(hubW, hubH), ImGuiCond_Appearing);

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.086f, 0.106f, 0.137f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TitleBgActive, IM_COL32(22, 27, 34, 255));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f * scale, 12.0f * scale));

    if (ImGui::Begin("Projeto", &m_ShowProjectHub, ImGuiWindowFlags_NoCollapse)) {
        // Por enquanto vai ficar vazio conforme especificação
    }
    ImGui::End();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(3);
}

void EditorView::RenderExportHub(float scale) {
    if (!m_ShowExportHub) return;

    ImGuiIO& io = ImGui::GetIO();
    float hubW = std::min(480.0f * scale, io.DisplaySize.x * 0.88f);
    float hubH = std::min(320.0f * scale, io.DisplaySize.y * 0.75f);
    ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(hubW, hubH), ImGuiCond_Appearing);

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.086f, 0.106f, 0.137f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TitleBgActive, IM_COL32(22, 27, 34, 255));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f * scale, 12.0f * scale));

    if (ImGui::Begin("Export", &m_ShowExportHub, ImGuiWindowFlags_NoCollapse)) {
        // Por enquanto vai ficar vazio conforme especificação
    }
    ImGui::End();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(3);
}

void EditorView::RenderUnsavedFilesList(float scale) {
    const auto newFiles = m_Functions.GetNewUnsavedFiles();
    const auto modFiles = m_Functions.GetModifiedUnsavedFiles();
    if (newFiles.empty() && modFiles.empty()) return;

    ImGui::Spacing();
    float listH = std::min(140.0f * scale, ImGui::GetTextLineHeightWithSpacing() *
                           static_cast<float>(newFiles.size() + modFiles.size() + 1));
    ImGui::BeginChild("##UnsavedFilesList", ImVec2(0.0f, listH), true);
    for (const auto& f : newFiles) {
        ImGui::TextColored(ImVec4(0.25f, 0.80f, 0.45f, 1.0f), "[Novo]");
        ImGui::SameLine();
        ImGui::TextUnformatted(f.c_str());
    }
    for (const auto& f : modFiles) {
        ImGui::TextColored(ImVec4(0.95f, 0.70f, 0.20f, 1.0f), "[Modificado]");
        ImGui::SameLine();
        ImGui::TextUnformatted(f.c_str());
    }
    ImGui::EndChild();
}

void EditorView::RenderRestartConfirmModal(float scale) {
    if (m_ShowRestartConfirmModal) {
        ImGui::OpenPopup("Reiniciar Editor");
    }

    ImGuiIO& io = ImGui::GetIO();
    float modalW = std::min(460.0f * scale, io.DisplaySize.x * 0.92f);
    ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(modalW, 0.0f), ImVec2(modalW, io.DisplaySize.y * 0.8f));

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.086f, 0.106f, 0.137f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale, 14.0f * scale));

    if (ImGui::BeginPopupModal("Reiniciar Editor", &m_ShowRestartConfirmModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "Reiniciar Editor");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::TextWrapped("Existem arquivos novos e modificados que ainda não foram salvos. Deseja salvar antes de reiniciar?");
        if (!m_SaveError.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", m_SaveError.c_str());
        }
        RenderUnsavedFilesList(scale);
        ImGui::Spacing();
        ImGui::TextDisabled("Sim: salva os arquivos na pasta do projeto em Sharp Projects e reinicia.");
        ImGui::TextDisabled("Não: apenas reinicia, sem salvar nada.");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float btnH = std::max(42.0f * scale, ImGui::GetFrameHeight() * 1.45f);
        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float btnW = (ImGui::GetContentRegionAvail().x - spacingX * 2.0f) / 3.0f;

        // Button: Sim -> salva e reinicia
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.78f, 0.91f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.051f, 0.067f, 0.090f, 1.0f));
        if (ImGui::Button("Sim", ImVec2(btnW, btnH))) {
            RestartEditor(true);
            if (!m_ShowRestartConfirmModal) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::PopStyleColor(3);

        // Button: Não -> não salva e reinicia
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.42f, 0.15f, 0.18f, 0.80f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.58f, 0.20f, 0.22f, 1.0f));
        if (ImGui::Button("Não", ImVec2(btnW, btnH))) {
            RestartEditor(false);
            if (!m_ShowRestartConfirmModal) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::PopStyleColor(2);

        // Button: Cancelar -> fecha modal sem reiniciar
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(btnW, btnH))) {
            m_ShowRestartConfirmModal = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

void EditorView::RenderExitConfirmModal(float scale) {
    if (m_ShowExitConfirmModal) {
        ImGui::OpenPopup("Sair do Editor");
    }

    ImGuiIO& io = ImGui::GetIO();
    float modalW = std::min(460.0f * scale, io.DisplaySize.x * 0.92f);
    ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(modalW, 0.0f), ImVec2(modalW, io.DisplaySize.y * 0.8f));

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.086f, 0.106f, 0.137f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale, 14.0f * scale));

    if (ImGui::BeginPopupModal("Sair do Editor", &m_ShowExitConfirmModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "Sair do Editor");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::TextWrapped("Existem arquivos novos e modificados que ainda não foram salvos. Deseja salvar antes de sair?");
        if (!m_SaveError.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", m_SaveError.c_str());
        }
        RenderUnsavedFilesList(scale);
        ImGui::Spacing();
        ImGui::TextDisabled("Sim: salva os arquivos na pasta do projeto em Sharp Projects e volta para a página principal.");
        ImGui::TextDisabled("Não: apenas sai para a página principal, sem salvar nada.");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float btnH = std::max(42.0f * scale, ImGui::GetFrameHeight() * 1.45f);
        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float btnW = (ImGui::GetContentRegionAvail().x - spacingX * 2.0f) / 3.0f;

        // Button: Sim -> salva e fecha indo para o Hub
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.78f, 0.91f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.051f, 0.067f, 0.090f, 1.0f));
        if (ImGui::Button("Sim", ImVec2(btnW, btnH))) {
            m_ShowExitConfirmModal = false;
            ImGui::CloseCurrentPopup();
            CloseProject(true);
        }
        ImGui::PopStyleColor(3);

        // Button: Não -> não salva e fecha indo para o Hub
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.42f, 0.15f, 0.18f, 0.80f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.58f, 0.20f, 0.22f, 1.0f));
        if (ImGui::Button("Não", ImVec2(btnW, btnH))) {
            m_ShowExitConfirmModal = false;
            ImGui::CloseCurrentPopup();
            CloseProject(false);
        }
        ImGui::PopStyleColor(2);

        // Button: Cancelar -> fecha modal permanecendo no editor
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(btnW, btnH))) {
            m_ShowExitConfirmModal = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

} // namespace Sharp::Interface
