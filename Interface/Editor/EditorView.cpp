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
    float barW = 14.0f * scale;
    float barH = 2.0f * scale;
    float spacingY = 3.5f * scale;
    float totalH = 3.0f * barH + 2.0f * spacingY;

    float startX = pos.x + (size.x - barW) * 0.5f;
    float startY = pos.y + (size.y - totalH) * 0.5f;

    ImU32 col = ImGui::GetColorU32(ImGuiCol_Text);
    for (int i = 0; i < 3; ++i) {
        float y = startY + static_cast<float>(i) * (barH + spacingY);
        dl->AddRectFilled(ImVec2(startX, y), ImVec2(startX + barW, y + barH), col, 1.0f * scale);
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

    // Sideways triangle icon pointing right: (x0, y0), (x0, y1), (x1, y_mid)
    float triW = 10.0f * scale;
    float triH = 12.0f * scale;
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
    float r = 5.5f * scale;
    float th = 1.8f * scale;

    // Draw circular arc of ~280 degrees
    constexpr float PI = 3.1415926535f;
    float aMin = -PI * 0.45f;
    float aMax = PI * 1.15f;
    dl->PathArcTo(ImVec2(cx, cy), r, aMin, aMax, 16);
    dl->PathStroke(iconColor, 0, th);

    // Draw arrowhead at end of arc (aMax)
    float endX = cx + r * std::cos(aMax);
    float endY = cy + r * std::sin(aMax);
    float headSize = 3.5f * scale;

    ImVec2 tip(endX, endY);
    ImVec2 base1(endX - headSize * 0.7f, endY - headSize * 0.9f);
    ImVec2 base2(endX + headSize * 0.9f, endY - headSize * 0.4f);
    dl->AddTriangleFilled(tip, base1, base2, iconColor);

    ImGui::PopStyleColor(3);
    return clicked;
}

} // namespace

EditorView::EditorView() {
}

EditorView::~EditorView() {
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
    m_ShowProjectHub = false;
    m_ShowExportHub = false;
    m_ShowRestartConfirmModal = false;
    return m_Functions.LoadProject(projectPath);
}

void EditorView::CloseProject() {
    m_Functions.CloseProject();
    m_ShouldReturnToHub = true;
    m_CurrentProjectPath.clear();
    m_IsModified = false;
    m_ShowHamburgerMenu = false;
    m_ShowProjectHub = false;
    m_ShowExportHub = false;
    m_ShowRestartConfirmModal = false;
}

void EditorView::RestartEditor(bool saveModifications) {
    if (saveModifications && m_IsModified) {
        m_Functions.SaveProject();
    }

    std::string projPath = m_CurrentProjectPath;
    if (!projPath.empty()) {
        m_Functions.CloseProject();
        m_Functions.LoadProject(projPath);
    }

    m_IsModified = false;
    m_ShowRestartConfirmModal = false;
    m_ShowHamburgerMenu = false;
    m_ShowProjectHub = false;
    m_ShowExportHub = false;
    m_Functions.SetPlayState(Functions::EditorPlayState::Stopped);
    m_Functions.AddLog("[INFO] Editor reiniciado com sucesso.");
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
        if (m_IsModified) {
            m_ShowRestartConfirmModal = true;
        } else {
            RestartEditor(false);
        }
    } else if (option == "Sair") {
        m_ShowHamburgerMenu = false;
        CloseProject();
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

    ImGui::End();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

void EditorView::RenderTopBar(float scale) {
    float barH = std::max(36.0f * scale, ImGui::GetFrameHeight() * 1.35f);
    float availW = ImGui::GetContentRegionAvail().x;
    ImVec2 screenPos = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Top Bar Background
    dl->AddRectFilled(screenPos, ImVec2(screenPos.x + availW, screenPos.y + barH),
                      IM_COL32(22, 27, 34, 255), 6.0f * scale);
    dl->AddRect(screenPos, ImVec2(screenPos.x + availW, screenPos.y + barH),
                IM_COL32(48, 54, 61, 255), 6.0f * scale, 0, 1.0f);

    float btnPadY = (barH - std::max(26.0f * scale, ImGui::GetFrameHeight())) * 0.5f;
    float curY = screenPos.y + btnPadY;
    float curX = screenPos.x + 8.0f * scale;

    // --- LEFT: Hamburger Button (≡) ---
    float hamburgerSize = std::max(28.0f * scale, ImGui::GetFrameHeight());
    ImGui::SetCursorScreenPos(ImVec2(curX, curY));
    if (HamburgerButton("##HamburgerBtn", ImVec2(hamburgerSize, hamburgerSize))) {
        m_ShowHamburgerMenu = !m_ShowHamburgerMenu;
    }

    // --- RIGHT: Play and Restart buttons ---
    // Two small buttons side-by-side with comfortable spacing to prevent misclicks
    float playBtnW = std::max(32.0f * scale, ImGui::GetFrameHeight() * 1.15f);
    float restartBtnW = playBtnW;
    float rightBtnH = hamburgerSize;
    float rightSpacing = 10.0f * scale; // Adequate distance to avoid misclicks
    float rightGroupW = playBtnW + rightSpacing + restartBtnW;
    float rightStartX = screenPos.x + availW - rightGroupW - 8.0f * scale;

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

    float modeSpacing = 6.0f * scale;
    float modeBtnH = hamburgerSize;

    // Calculate total center width to center the buttons nicely
    float totalModeW = 0.0f;
    float modeWidths[5];
    for (int i = 0; i < 5; ++i) {
        float textW = ImGui::CalcTextSize(modes[i].label).x;
        modeWidths[i] = std::max(textW + 16.0f * scale, 38.0f * scale);
        totalModeW += modeWidths[i];
        if (i < 4) totalModeW += modeSpacing;
    }

    float leftBound = curX + hamburgerSize + 12.0f * scale;
    float rightBound = rightStartX - 12.0f * scale;
    float centerStartX = screenPos.x + (availW - totalModeW) * 0.5f;

    // Prevent overlap on compact screens
    if (centerStartX < leftBound) centerStartX = leftBound;
    if (centerStartX + totalModeW > rightBound) {
        // Fallback to compact spacing if needed
        modeSpacing = 3.0f * scale;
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

    // Set cursor below top bar for future panels
    ImGui::SetCursorScreenPos(ImVec2(screenPos.x, screenPos.y + barH + 6.0f * scale));
}

void EditorView::RenderHamburgerMenuModal(float scale) {
    if (!m_ShowHamburgerMenu) return;

    ImGuiIO& io = ImGui::GetIO();
    float topBarH = std::max(36.0f * scale, ImGui::GetFrameHeight() * 1.35f);
    float menuW = 190.0f * scale;
    float posX = 8.0f * scale;
    float posY = topBarH + 8.0f * scale;

    ImGui::SetNextWindowPos(ImVec2(posX, posY), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(menuW, 0.0f));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar |
                             ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoSavedSettings;

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.086f, 0.106f, 0.137f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale, 8.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f * scale, 6.0f * scale));

    if (ImGui::Begin("##HamburgerMenuPopup", &m_ShowHamburgerMenu, flags)) {
        float itemH = std::max(28.0f * scale, ImGui::GetFrameHeight() * 1.15f);
        ImVec2 btnSize(-1, itemH);

        // Option 1: Projeto
        if (ImGui::Button("Projeto", btnSize)) {
            TriggerMenuOption("Projeto");
        }

        // Option 2: Export
        if (ImGui::Button("Export", btnSize)) {
            TriggerMenuOption("Export");
        }

        ImGui::Separator();

        // Option 3: Reiniciar Editor
        if (ImGui::Button("Reiniciar Editor", btnSize)) {
            TriggerMenuOption("Reiniciar Editor");
        }

        // Option 4: Sair
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.58f, 0.20f, 0.22f, 1.0f));
        if (ImGui::Button("Sair", btnSize)) {
            TriggerMenuOption("Sair");
        }
        ImGui::PopStyleColor();

        // Close on clicking outside
        if (!ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows) &&
            ImGui::IsMouseClicked(0)) {
            // Check if not clicking on hamburger button
            ImVec2 mousePos = io.MousePos;
            if (mousePos.y > posY || mousePos.x > posX + menuW) {
                m_ShowHamburgerMenu = false;
            }
        }
    }
    ImGui::End();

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

        ImGui::TextWrapped("Deseja salvar tudo que está modificado na memória dentro do app?");
        ImGui::Spacing();
        ImGui::TextDisabled("Se sim, as alterações serão salvas na pasta do projeto Sharp Engine.");
        ImGui::TextDisabled("Se não, o editor será reiniciado descartando as modificações não salvas.");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float btnH = std::max(36.0f * scale, ImGui::GetFrameHeight() * 1.25f);
        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float btnW = (ImGui::GetContentRegionAvail().x - spacingX * 2.0f) / 3.0f;

        // Button: Sim -> salva e reinicia
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.78f, 0.91f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.051f, 0.067f, 0.090f, 1.0f));
        if (ImGui::Button("Sim", ImVec2(btnW, btnH))) {
            RestartEditor(true);
            m_ShowRestartConfirmModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopStyleColor(3);

        // Button: Não -> não salva e reinicia
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.42f, 0.15f, 0.18f, 0.80f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.58f, 0.20f, 0.22f, 1.0f));
        if (ImGui::Button("Não", ImVec2(btnW, btnH))) {
            RestartEditor(false);
            m_ShowRestartConfirmModal = false;
            ImGui::CloseCurrentPopup();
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

} // namespace Sharp::Interface
