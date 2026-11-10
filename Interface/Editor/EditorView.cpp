#include "Interface/Editor/EditorView.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"

#if defined(ANDROID) || defined(__ANDROID__)
#include <GLES3/gl3.h>
#endif

#include <cmath>
#include <algorithm>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <fstream>
#include <filesystem>

namespace fs = std::filesystem;

namespace Sharp::Interface {

namespace {
    // Industrial Godot dark palette
    constexpr ImU32 COLOR_AXIS_X     = IM_COL32(239, 68, 68, 240);   // #ef4444
    constexpr ImU32 COLOR_AXIS_Y     = IM_COL32(34, 197, 94, 240);   // #22c55e
    constexpr ImU32 COLOR_AXIS_Z     = IM_COL32(59, 130, 246, 240);  // #3b82f6
    constexpr ImU32 COLOR_SELECTION  = IM_COL32(0, 180, 216, 255);
}

EditorView::EditorView() {
    m_AssistantHistory.push_back("Mini Assistente: Olá! Sharp Engine Editor iniciado.");
    m_CubeMesh = Geometry::Mesh3D::CreateCube(1.0f);
    m_PlaneMesh = Geometry::Mesh3D::CreatePlane(20.0f, 20.0f);
    m_ScriptEditor.SetFunctions(&m_Functions);
}

EditorView::~EditorView() {
    if (m_ViewportImTextureID != 0) {
        ImGuiSoftwareRenderer::UnregisterTexture(m_ViewportImTextureID);
        m_ViewportImTextureID = 0;
    }
#if defined(ANDROID) || defined(__ANDROID__)
    if (m_ViewportTextureId != 0) {
        glDeleteTextures(1, &m_ViewportTextureId);
        m_ViewportTextureId = 0;
    }
#endif
}

float EditorView::CalculateMobileScale(int width, int height) {
    int minDim = std::min(width, height);
    if (minDim <= 0) return 1.25f;
    float scale = static_cast<float>(minDim) / 720.0f;
    return std::clamp(scale, 1.15f, 1.55f);
}

void EditorView::SetWorkspaceMode(WorkspaceMode mode) {
    m_WorkspaceMode = mode;
    if (mode == WorkspaceMode::Mode2D) {
        m_Functions.SetViewMode(Functions::EditorViewMode::Mode2D);
    } else if (mode == WorkspaceMode::Mode3D) {
        m_Functions.SetViewMode(Functions::EditorViewMode::Mode3D);
    }
}

void EditorView::AdjustViewportZoom(float amount) {
    const bool is2DMode = m_WorkspaceMode == WorkspaceMode::Mode2D ||
                          m_Functions.GetViewMode() == Functions::EditorViewMode::Mode2D;
    if (is2DMode) {
        m_ViewportZoom = std::clamp(m_ViewportZoom + amount, 0.2f, 4.0f);
    } else {
        m_Camera3DDistance = std::clamp(m_Camera3DDistance - amount * 5.0f, 1.5f, 40.0f);
    }
}

bool EditorView::OpenProject(const std::string& projectPath) {
    m_ShouldReturnToHub = false;
    bool ok = m_Functions.LoadProject(projectPath);
    if (ok) {
        m_AssistantHistory.push_back("Mini Assistente: Projeto aberto! Padrão Godot ativo.");
        m_SelectedFolder = m_Functions.GetProjectPath();
        m_ScriptEditor.SetFunctions(&m_Functions);

        // Auto open initial script if present
        auto scripts = m_Functions.GetProjectScripts();
        if (!scripts.empty()) {
            m_ScriptEditor.OpenScript(scripts[0]);
        }
    }
    return ok;
}

void EditorView::CloseProject() {
    m_Functions.CloseProject();
    m_ShouldReturnToHub = true;
}

void EditorView::Update(float deltaTime) {
    if (deltaTime > 0.0f) {
        float currentFps = 1.0f / deltaTime;
        m_FpsSmoothed = m_FpsSmoothed * 0.9f + currentFps * 0.1f;
    }
}

void EditorView::UpdateAndRender() {
    ImGuiIO& io = ImGui::GetIO();
    UpdateAndRender(io.DeltaTime > 0.0f ? io.DeltaTime : (1.0f / 60.0f));
}

void EditorView::UpdateAndRender(float deltaTime) {
    Update(deltaTime);

    ImGuiIO& io = ImGui::GetIO();
    float scale = (io.FontGlobalScale > 0.0f) ? io.FontGlobalScale : 1.0f;

#if defined(ANDROID) || defined(__ANDROID__)
    float mobileScale = CalculateMobileScale(static_cast<int>(io.DisplaySize.x), static_cast<int>(io.DisplaySize.y));
    if (scale < mobileScale) {
        scale = mobileScale;
    }
#else
    if (ImGuiSoftwareRenderer::IsTouchMode()) {
        float touchScale = ImGuiSoftwareRenderer::GetScaleFactor();
        if (touchScale > scale) scale = touchScale;
    }
#endif

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.051f, 0.067f, 0.090f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.086f, 0.106f, 0.137f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.086f, 0.106f, 0.137f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_MenuBarBg, ImVec4(0.086f, 0.106f, 0.137f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.941f, 0.965f, 0.988f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, ImVec4(0.545f, 0.580f, 0.620f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.0f, 0.706f, 0.847f, 0.28f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.0f, 0.706f, 0.847f, 0.40f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.0f, 0.706f, 0.847f, 0.55f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.149f, 0.176f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.0f, 0.60f, 0.73f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.129f, 0.149f, 0.176f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.160f, 0.184f, 0.216f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0.051f, 0.067f, 0.090f, 0.55f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, ImVec4(0.188f, 0.220f, 0.263f, 0.75f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, ImVec4(0.0f, 0.706f, 0.847f, 0.75f));
    ImGui::PushStyleColor(ImGuiCol_Tab, ImVec4(0.129f, 0.149f, 0.176f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TabHovered, ImVec4(0.0f, 0.60f, 0.73f, 0.75f));
    ImGui::PushStyleColor(ImGuiCol_TabActive, ImVec4(0.0f, 0.467f, 0.56f, 1.0f));

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.0f * scale, 4.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(5.0f * scale, 5.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 6.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, 5.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f * scale, 6.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.0f);

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);

    ImGuiWindowFlags mainFlags = ImGuiWindowFlags_MenuBar |
                                 ImGuiWindowFlags_NoTitleBar |
                                 ImGuiWindowFlags_NoResize |
                                 ImGuiWindowFlags_NoMove |
                                 ImGuiWindowFlags_NoCollapse |
                                 ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::Begin("SharpEngineMainWindow", nullptr, mainFlags);

    // 1. Top Menu Bar & Top Centered Godot Mode Bar
    RenderTopMenuBar();
    RenderTopModeBar(scale);

    // 2. Toolbar (Play / Pause / Stop / Return)
    RenderToolbar(scale);

    ImGui::Separator();

    // Available screen space for panels
    ImVec2 contentSize = ImGui::GetContentRegionAvail();
    float totalW = contentSize.x;
    float totalH = contentSize.y;

    bool isCompact = (totalW < 850.0f * scale);

    float bottomH = std::clamp(totalH * 0.26f, 120.0f * scale, 240.0f * scale);
    float upperH = totalH - bottomH - ImGui::GetStyle().ItemSpacing.y;

    float leftW = isCompact ? std::clamp(totalW * 0.23f, 150.0f * scale, 200.0f * scale)
                            : std::clamp(totalW * 0.19f, 180.0f * scale, 260.0f * scale);

    float rightW = isCompact ? std::clamp(totalW * 0.25f, 160.0f * scale, 230.0f * scale)
                             : std::clamp(totalW * 0.23f, 210.0f * scale, 320.0f * scale);

    float assistantW = (m_ShowMiniAssistant && !isCompact) ? std::clamp(totalW * 0.15f, 140.0f * scale, 200.0f * scale) : 0.0f;

    float centerW = totalW - leftW - rightW - assistantW - (ImGui::GetStyle().ItemSpacing.x * (m_ShowMiniAssistant && !isCompact ? 3.0f : 2.0f));
    if (centerW < 180.0f * scale) centerW = 180.0f * scale;

    // Left Panel: Scene Hierarchy
    RenderSceneHierarchy(leftW, upperH, scale);

    ImGui::SameLine();

    // Center Panel: Viewport / Script / AssetLib Workspace
    if (m_WorkspaceMode == WorkspaceMode::Mode2D || m_WorkspaceMode == WorkspaceMode::Mode3D) {
        RenderViewport(centerW, upperH, scale);
    } else if (m_WorkspaceMode == WorkspaceMode::Script) {
        RenderScriptWorkspace(centerW, upperH, scale);
    } else {
        RenderAssetLibWorkspace(centerW, upperH, scale);
    }

    ImGui::SameLine();

    // Right Panel: Inspector
    RenderInspector(rightW, upperH, scale);

    if (m_ShowMiniAssistant && !isCompact) {
        ImGui::SameLine();
        RenderMiniAssistant(assistantW, upperH, scale);
    }

    // Bottom Panel: Expandable Dock (FileSystem, Console, Animation, Build)
    RenderBottomPanel(totalW, bottomH, scale);

    ImGui::End();

    ImGui::PopStyleVar(13);
    ImGui::PopStyleColor(22);
}

void EditorView::RenderTopMenuBar() {
    if (ImGui::BeginMenuBar()) {
        if (ImGui::BeginMenu("Cena")) {
            if (ImGui::MenuItem("Nova Cena", "Ctrl+N")) {
                m_Functions.AddLog("[INFO] Nova cena criada.");
            }
            if (ImGui::MenuItem("Salvar Cena", "Ctrl+S")) {
                m_Functions.SaveProject();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Fechar Cena")) {
                CloseProject();
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Projeto")) {
            if (ImGui::MenuItem("Configurações do Projeto...")) {
                m_ShowProjectSettingsModal = true;
            }
            if (ImGui::MenuItem("Exportar Projeto...")) {
                m_Functions.AddLog("[INFO] Exportador de projeto acionado.");
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Voltar ao Hub de Projetos")) {
                CloseProject();
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Ferramentas")) {
            if (ImGui::MenuItem("Editor 2D", nullptr, m_WorkspaceMode == WorkspaceMode::Mode2D)) {
                SetWorkspaceMode(WorkspaceMode::Mode2D);
            }
            if (ImGui::MenuItem("Editor 3D", nullptr, m_WorkspaceMode == WorkspaceMode::Mode3D)) {
                SetWorkspaceMode(WorkspaceMode::Mode3D);
            }
            if (ImGui::MenuItem("Editor de Script", nullptr, m_WorkspaceMode == WorkspaceMode::Script)) {
                SetWorkspaceMode(WorkspaceMode::Script);
            }
            if (ImGui::MenuItem("Arquivos e Assets", nullptr, m_WorkspaceMode == WorkspaceMode::AssetLib)) {
                SetWorkspaceMode(WorkspaceMode::AssetLib);
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Ajuda")) {
            if (ImGui::MenuItem("Sobre a Sharp Engine")) {
                m_ShowAboutModal = true;
            }
            if (ImGui::MenuItem("Documentação da Engine")) {
                m_Functions.AddLog("[INFO] Documentação: https://sharpengine.dev");
            }
            ImGui::EndMenu();
        }

        ImGui::EndMenuBar();
    }
}

void EditorView::RenderTopModeBar(float fontScale) {
    float barH = 26.0f * fontScale;
    float tabW = 90.0f * fontScale;

    // Centered Godot 4 Mode Tabs: [ 2D ] [ 3D ] [ Script ] [ Arquivos ]
    float totalTabsWidth = tabW * 4.0f + ImGui::GetStyle().ItemSpacing.x * 3.0f;
    float availW = ImGui::GetContentRegionAvail().x;
    float startX = std::max(0.0f, (availW - totalTabsWidth) * 0.5f);

    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + startX);

    auto renderModeTab = [&](const char* label, WorkspaceMode mode) {
        bool active = (m_WorkspaceMode == mode);
        const ImVec2 tabPos = ImGui::GetCursorScreenPos();
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.60f, 0.73f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.149f, 0.176f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.70f, 0.74f, 0.79f, 1.0f));
        }

        if (ImGui::Button(label, ImVec2(tabW, barH))) {
            SetWorkspaceMode(mode);
        }
        if (active) {
            const ImVec2 tabEnd(tabPos.x + tabW, tabPos.y + barH);
            ImGui::GetWindowDrawList()->AddRectFilled(
                ImVec2(tabPos.x + 12.0f * fontScale, tabEnd.y - 2.0f * fontScale),
                ImVec2(tabEnd.x - 12.0f * fontScale, tabEnd.y),
                IM_COL32(0, 180, 216, 255), 1.0f * fontScale);
        }

        ImGui::PopStyleColor(2);
    };

    renderModeTab("2D", WorkspaceMode::Mode2D);
    ImGui::SameLine();
    renderModeTab("3D", WorkspaceMode::Mode3D);
    ImGui::SameLine();
    renderModeTab("Script", WorkspaceMode::Script);
    ImGui::SameLine();
    renderModeTab("Arquivos", WorkspaceMode::AssetLib);
}

void EditorView::RenderToolbar(float fontScale) {
    float btnH = std::max(24.0f * fontScale, ImGui::GetFrameHeight());

    // Play controls
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.42f, 0.25f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.55f, 0.32f, 1.0f));
    if (ImGui::Button("▶ Executar", ImVec2(80.0f * fontScale, btnH))) {
        m_Functions.SetPlayState(Functions::EditorPlayState::Playing);
    }
    ImGui::PopStyleColor(2);

    ImGui::SameLine();

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.48f, 0.36f, 0.10f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.62f, 0.46f, 0.12f, 1.0f));
    if (ImGui::Button("⏸ Pausar", ImVec2(74.0f * fontScale, btnH))) {
        m_Functions.SetPlayState(Functions::EditorPlayState::Paused);
    }
    ImGui::PopStyleColor(2);

    ImGui::SameLine();

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.45f, 0.16f, 0.18f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.60f, 0.20f, 0.23f, 1.0f));
    if (ImGui::Button("⏹ Parar", ImVec2(70.0f * fontScale, btnH))) {
        m_Functions.SetPlayState(Functions::EditorPlayState::Stopped);
    }
    ImGui::PopStyleColor(2);

    ImGui::SameLine(0, 10.0f * fontScale);

    // 4. Viewport Zoom / Reset Controls
    if (ImGui::Button("-##ZoomOut", ImVec2(26.0f * fontScale, btnH))) {
        AdjustViewportZoom(-0.15f);
    }
    ImGui::SameLine();
    if (ImGui::Button("+##ZoomIn", ImVec2(26.0f * fontScale, btnH))) {
        AdjustViewportZoom(0.15f);
    }
    ImGui::SameLine();
    if (ImGui::Button("⟲", ImVec2(32.0f * fontScale, btnH))) {
        m_ViewportZoom = 1.0f;
        m_ViewportPan[0] = 0.0f;
        m_ViewportPan[1] = 0.0f;
        m_Camera3DYaw = -0.785398f;
        m_Camera3DPitch = 0.523599f;
        m_Camera3DDistance = 8.0f;
    }

    ImGui::SameLine(0, 10.0f * fontScale);

    // 5. Mini Assistant Toggle
    const char* assistLabel = m_ShowMiniAssistant ? "🤖 [✓]" : "🤖 [ ]";
    if (ImGui::Button(assistLabel, ImVec2(60.0f * fontScale, btnH))) {
        m_ShowMiniAssistant = !m_ShowMiniAssistant;
    }

    // Project info and save / hub actions on the right
    float availX = ImGui::GetContentRegionAvail().x;
    std::string projName = m_Functions.GetCurrentProject().name.empty() ? "Projeto Sem Nome" : m_Functions.GetCurrentProject().name;
    std::string rightInfo = projName + " | " + std::to_string(static_cast<int>(m_FpsSmoothed + 0.5f)) + " FPS";
    const float actionWidth = 74.0f * fontScale + 120.0f * fontScale + 2.0f * ImGui::GetStyle().ItemSpacing.x;
    const float infoW = ImGui::CalcTextSize(rightInfo.c_str()).x;
    if (availX > actionWidth + infoW + 10.0f * fontScale) {
        ImGui::SameLine(ImGui::GetWindowWidth() - actionWidth - infoW - 18.0f * fontScale);
        ImGui::TextColored(ImVec4(0.00f, 0.706f, 0.847f, 1.0f), "%s", rightInfo.c_str());
    }
    ImGui::SameLine(ImGui::GetWindowWidth() - actionWidth - 12.0f * fontScale);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.48f, 0.58f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.0f, 0.60f, 0.73f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.98f, 1.0f, 1.0f));
    if (ImGui::Button("💾 Salvar", ImVec2(74.0f * fontScale, btnH))) m_Functions.SaveProject();
    ImGui::PopStyleColor(3);
    ImGui::SameLine();
    if (ImGui::Button("← Hub", ImVec2(120.0f * fontScale, btnH))) CloseProject();
}

const char* EditorView::GetNodeIcon(const std::string& type) const {
    if (type == "SceneRoot") return "◎";
    if (type == "Sprite2D") return "▣";
    if (type == "MeshInstance3D") return "◆";
    if (type == "Camera2D" || type == "Camera3D") return "◉";
    if (type == "RigidBody2D" || type == "CollisionShape2D") return "⚡";
    if (type == "Light3D") return "☼";
    if (type == "Control" || type == "Label" || type == "Button") return "▤";
    return "●";
}

void EditorView::RenderSceneHierarchy(float width, float height, float fontScale) {
    ImGui::BeginChild("SceneHierarchyPanel", ImVec2(width, height), true);

    ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "CENA");
    ImGui::SameLine(width - 120.0f * fontScale);
    if (ImGui::Button("+ Adicionar Nó", ImVec2(110.0f * fontScale, ImGui::GetFrameHeight()))) {
        m_ShowAddNodePopup = true;
    }

    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##HierarchySearch", "Filtrar nós...", m_HierarchyFilter, sizeof(m_HierarchyFilter));

    ImGui::Separator();

    auto root = m_Functions.GetRootNode();
    if (root) {
        RenderHierarchyRecursive(root, fontScale);
    } else {
        ImGui::TextDisabled("Cena vazia.");
    }

    // Modal to add nodes
    if (m_ShowAddNodePopup) {
        ImGui::OpenPopup("Adicionar Nó");
    }

    if (ImGui::BeginPopupModal("Adicionar Nó", &m_ShowAddNodePopup, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.00f, 0.706f, 0.847f, 1.0f), "Selecione o tipo de nó para adicionar:");
        ImGui::Separator();

        auto addNodeButton = [&](const char* typeName) {
            if (ImGui::Button(typeName, ImVec2(130.0f * fontScale, 26.0f * fontScale))) {
                auto targetParent = m_Functions.GetSelectedNode() ? m_Functions.GetSelectedNode() : m_Functions.GetRootNode();
                m_Functions.AddNode(targetParent, std::string(typeName) + "_" + std::to_string(std::rand() % 100), typeName);
                m_ShowAddNodePopup = false;
                ImGui::CloseCurrentPopup();
            }
        };

        ImGui::TextColored(ImVec4(0.38f, 0.85f, 0.55f, 1.0f), "Nós 2D:");
        addNodeButton("Node2D");
        ImGui::SameLine();
        addNodeButton("Sprite2D");
        addNodeButton("Camera2D");
        ImGui::SameLine();
        addNodeButton("RigidBody2D");

        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.40f, 0.78f, 1.0f, 1.0f), "Nós 3D:");
        addNodeButton("Node3D");
        ImGui::SameLine();
        addNodeButton("MeshInstance3D");
        addNodeButton("Camera3D");
        ImGui::SameLine();
        addNodeButton("Light3D");

        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.30f, 1.0f), "Interface de Usuário:");
        addNodeButton("Control");
        ImGui::SameLine();
        addNodeButton("Label");
        addNodeButton("Button");

        ImGui::Spacing();
        ImGui::Separator();
        if (ImGui::Button("Cancelar", ImVec2(-1, 26.0f * fontScale))) {
            m_ShowAddNodePopup = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    // Modal to rename node
    if (m_ShowRenameModal) {
        ImGui::OpenPopup("Renomear Nó");
    }

    if (ImGui::BeginPopupModal("Renomear Nó", &m_ShowRenameModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.00f, 0.706f, 0.847f, 1.0f), "Novo nome do nó:");
        ImGui::InputText("##RenameNodeInput", m_RenameNodeBuf, sizeof(m_RenameNodeBuf));
        ImGui::Spacing();
        if (ImGui::Button("Confirmar", ImVec2(90.0f * fontScale, 24.0f * fontScale))) {
            m_Functions.RenameNode(m_NodeToRenameId, m_RenameNodeBuf);
            m_ShowRenameModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(90.0f * fontScale, 24.0f * fontScale))) {
            m_ShowRenameModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::EndChild();
}

void EditorView::RenderHierarchyRecursive(const std::shared_ptr<Functions::SceneNode>& node, float fontScale) {
    if (!node) return;

    std::string filterLower = m_HierarchyFilter;
    std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    if (!filterLower.empty()) {
        std::string nameLower = node->name;
        std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        if (nameLower.find(filterLower) == std::string::npos) {
            bool childMatch = false;
            for (const auto& ch : node->children) {
                if (ch && ch->name.find(filterLower) != std::string::npos) {
                    childMatch = true;
                    break;
                }
            }
            if (!childMatch) return;
        }
    }

    ImGui::PushID(static_cast<int>(node->id));

    // Godot Node Icon
    const char* iconStr = (node->id == m_Functions.GetRootNode()->id) ? "◎" : GetNodeIcon(node->type);
    ImGui::TextColored(ImVec4(0.00f, 0.706f, 0.847f, 1.0f), "%s", iconStr);
    ImGui::SameLine();

    // Node Tree Item
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (node->children.empty()) {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }
    if (m_Functions.GetSelectedNodeId() == node->id) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }

    bool isOpen = ImGui::TreeNodeEx((void*)(intptr_t)node->id, flags, "%s", node->name.c_str());

    if (ImGui::IsItemClicked()) {
        m_Functions.SelectNode(node->id);
    }

    // Right-click context menu (Godot style: Duplicar, Renomear, Excluir, Adicionar Filho)
    bool isRoot = (m_Functions.GetRootNode() && node->id == m_Functions.GetRootNode()->id);
    if (ImGui::BeginPopupContextItem()) {
        if (ImGui::MenuItem("Adicionar Filho...")) {
            m_Functions.SelectNode(node->id);
            m_ShowAddNodePopup = true;
        }
        if (!isRoot) {
            if (ImGui::MenuItem("Renomear")) {
                m_NodeToRenameId = node->id;
                std::strncpy(m_RenameNodeBuf, node->name.c_str(), sizeof(m_RenameNodeBuf) - 1);
                m_ShowRenameModal = true;
            }
            if (ImGui::MenuItem("Duplicar")) {
                m_Functions.DuplicateNode(node->id);
            }
            if (ImGui::MenuItem("Excluir")) {
                m_Functions.RemoveNode(node->id);
                ImGui::EndPopup();
                if (isOpen) ImGui::TreePop();
                ImGui::PopID();
                return;
            }
        }
        ImGui::EndPopup();
    }

    // Right-aligned subtle Eye (👁) and Lock (🔒) buttons
    float rightEdge = ImGui::GetWindowContentRegionMax().x;
    ImGui::SameLine(rightEdge - 36.0f * fontScale);

    // Eye button
    const char* eyeIcon = node->visible ? "👁" : "○";
    ImVec4 eyeCol = node->visible ? ImVec4(0.3f, 0.85f, 0.5f, 1.0f) : ImVec4(0.5f, 0.5f, 0.5f, 0.6f);
    ImGui::PushStyleColor(ImGuiCol_Text, eyeCol);
    if (ImGui::SmallButton(eyeIcon)) {
        node->visible = !node->visible;
    }
    ImGui::PopStyleColor();

    ImGui::SameLine(rightEdge - 18.0f * fontScale);

    // Lock button
    bool isLocked = m_LockedNodes[node->id];
    const char* lockIcon = isLocked ? "🔒" : "🔓";
    ImVec4 lockCol = isLocked ? ImVec4(0.95f, 0.75f, 0.20f, 1.0f) : ImVec4(0.45f, 0.48f, 0.55f, 0.6f);
    ImGui::PushStyleColor(ImGuiCol_Text, lockCol);
    if (ImGui::SmallButton(lockIcon)) {
        m_LockedNodes[node->id] = !isLocked;
    }
    ImGui::PopStyleColor();

    if (isOpen) {
        for (const auto& child : node->children) {
            RenderHierarchyRecursive(child, fontScale);
        }
        ImGui::TreePop();
    }

    ImGui::PopID();
}

void EditorView::RenderSceneToTexture(int width, int height) {
    if (width <= 0) width = 320;
    if (height <= 0) height = 240;

    // Check resize
    if (!m_ViewportFramebuffer || m_ViewportFramebuffer->GetWidth() != width || m_ViewportFramebuffer->GetHeight() != height) {
        m_ViewportFramebuffer = std::make_unique<Engine::Framebuffer>(width, height, Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
        m_ViewportDepthBuffer = std::make_unique<Engine::DepthBuffer>(width, height, 1.0f);
        m_Renderer2D = std::make_unique<Engine::SoftwareRenderer2D>(m_ViewportFramebuffer.get());
        m_Renderer3D = std::make_unique<Engine::SoftwareRenderer3D>(m_ViewportFramebuffer.get(), m_ViewportDepthBuffer.get());

        // Update CPU texture wrapper for ImGuiSoftwareRenderer
        std::vector<uint8_t> initialPixels(width * height * 4, 0);
        m_ViewportCpuTexture = std::make_shared<Renderer::Texture2D>(width, height, initialPixels);

        if (m_ViewportImTextureID != 0) {
            ImGuiSoftwareRenderer::UnregisterTexture(m_ViewportImTextureID);
        }
        m_ViewportImTextureID = ImGuiSoftwareRenderer::RegisterTexture(m_ViewportCpuTexture);

#if defined(ANDROID) || defined(__ANDROID__)
        if (m_ViewportTextureId == 0) {
            glGenTextures(1, &m_ViewportTextureId);
        }
        glBindTexture(GL_TEXTURE_2D, m_ViewportTextureId);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, m_ViewportFramebuffer->GetColorBuffer());
        glBindTexture(GL_TEXTURE_2D, 0);
#endif
        m_LastViewportW = width;
        m_LastViewportH = height;
    }

    Renderer::Color clearColor(0.051f, 0.067f, 0.090f, 1.0f);
    m_ViewportFramebuffer->Clear(clearColor);
    m_ViewportDepthBuffer->Clear(1.0f);

    bool is2DMode = (m_WorkspaceMode == WorkspaceMode::Mode2D || m_Functions.GetViewMode() == Functions::EditorViewMode::Mode2D);

    if (is2DMode) {
        // --- Real 2D Software Rendering ---
        m_Camera2D.viewportSize = Math::Vector2(static_cast<float>(width), static_cast<float>(height));
        m_Camera2D.zoom = m_ViewportZoom;
        m_Camera2D.position = Math::Vector2(-m_ViewportPan[0] / m_ViewportZoom, -m_ViewportPan[1] / m_ViewportZoom);

        m_Renderer2D->BeginBatch(m_Camera2D);

        // Render reference grid lines
        float gridStep = 40.0f;
        Renderer::Color gridCol(0.188f, 0.212f, 0.239f, 0.42f);
        for (float x = -800.0f; x <= 800.0f; x += gridStep) {
            Math::Vector2 p0 = m_Camera2D.WorldToScreen(Math::Vector2(x, -600.0f));
            Math::Vector2 p1 = m_Camera2D.WorldToScreen(Math::Vector2(x, 600.0f));
            m_Renderer2D->DrawLine(p0, p1, gridCol);
        }
        for (float y = -600.0f; y <= 600.0f; y += gridStep) {
            Math::Vector2 p0 = m_Camera2D.WorldToScreen(Math::Vector2(-800.0f, y));
            Math::Vector2 p1 = m_Camera2D.WorldToScreen(Math::Vector2(800.0f, y));
            m_Renderer2D->DrawLine(p0, p1, gridCol);
        }

        // Render 2D axes (X Red, Y Green)
        Math::Vector2 ax0 = m_Camera2D.WorldToScreen(Math::Vector2(-1000.0f, 0.0f));
        Math::Vector2 ax1 = m_Camera2D.WorldToScreen(Math::Vector2(1000.0f, 0.0f));
        m_Renderer2D->DrawLine(ax0, ax1, Renderer::Color(0.937f, 0.267f, 0.267f, 0.8f));

        Math::Vector2 ay0 = m_Camera2D.WorldToScreen(Math::Vector2(0.0f, -1000.0f));
        Math::Vector2 ay1 = m_Camera2D.WorldToScreen(Math::Vector2(0.0f, 1000.0f));
        m_Renderer2D->DrawLine(ay0, ay1, Renderer::Color(0.133f, 0.773f, 0.369f, 0.8f));

        // Traverse Scene Tree and rasterize nodes
        std::function<void(const std::shared_ptr<Functions::SceneNode>&)> draw2DRecursive;
        draw2DRecursive = [&](const std::shared_ptr<Functions::SceneNode>& node) {
            if (!node || !node->visible) return;

            Math::Vector2 worldPos(node->position[0], node->position[1]);
            Math::Vector2 screenPos = m_Camera2D.WorldToScreen(worldPos);

            float quadW = 48.0f * std::abs(node->scale[0]) * m_ViewportZoom;
            float quadH = 48.0f * std::abs(node->scale[1]) * m_ViewportZoom;

            Renderer::Color tint(node->color[0], node->color[1], node->color[2], node->color[3]);

            if (node->type == "Sprite2D" || node->type == "Node2D" || node->type == "Control" ||
                node->type == "Label" || node->type == "Button") {
                // Colored / textured quad
                m_Renderer2D->DrawQuad(screenPos, Math::Vector2(quadW, quadH), tint);
                m_Renderer2D->DrawWireRect(
                    static_cast<int32_t>(screenPos.x - quadW * 0.5f),
                    static_cast<int32_t>(screenPos.y - quadH * 0.5f),
                    static_cast<int32_t>(quadW),
                    static_cast<int32_t>(quadH),
                    Renderer::Color(0.7f, 0.8f, 0.95f, 0.7f)
                );
            }

            // Outline for collision / physics bodies
            if (node->hasCollision || node->isRigidBody) {
                m_Renderer2D->DrawWireRect(
                    static_cast<int32_t>(screenPos.x - quadW * 0.5f - 3.0f),
                    static_cast<int32_t>(screenPos.y - quadH * 0.5f - 3.0f),
                    static_cast<int32_t>(quadW + 6.0f),
                    static_cast<int32_t>(quadH + 6.0f),
                    Renderer::Color(0.2f, 0.9f, 0.4f, 0.9f)
                );
            }

            for (const auto& ch : node->children) {
                draw2DRecursive(ch);
            }
        };

        auto root = m_Functions.GetRootNode();
        if (root) {
            for (const auto& ch : root->children) {
                draw2DRecursive(ch);
            }
        }

        m_Renderer2D->EndBatch();

    } else {
        // --- Real 3D Software Rendering ---
        float aspect = static_cast<float>(width) / static_cast<float>(height);

        // Orbit camera calculations
        float camX = m_Camera3DFocus.x + m_Camera3DDistance * std::cos(m_Camera3DPitch) * std::sin(m_Camera3DYaw);
        float camY = m_Camera3DFocus.y + m_Camera3DDistance * std::sin(m_Camera3DPitch);
        float camZ = m_Camera3DFocus.z + m_Camera3DDistance * std::cos(m_Camera3DPitch) * std::cos(m_Camera3DYaw);

        m_Camera3D.position = Math::Vector3(camX, camY, camZ);
        m_Camera3D.target = m_Camera3DFocus;
        m_Camera3D.up = Math::Vector3(0.0f, 1.0f, 0.0f);
        m_Camera3D.fov = 1.04719755f; // 60 deg
        m_Camera3D.aspectRatio = aspect;
        m_Camera3D.nearPlane = 0.1f;
        m_Camera3D.farPlane = 500.0f;

        m_Renderer3D->SetLightDirection(Math::Vector3(0.5f, 1.0f, 0.5f));
        m_Renderer3D->SetAmbientIntensity(0.35f);
        m_Renderer3D->SetCullMode(Renderer::CullMode::Back);

        // Render reference ground plane / grid on XZ plane
        Math::Transform3D planeTransform(Math::Vector3(0.0f, -0.01f, 0.0f), Math::Quaternion::Identity(), Math::Vector3(1.0f, 1.0f, 1.0f));
        m_Renderer3D->DrawMesh(m_PlaneMesh, planeTransform, m_Camera3D, Renderer::Color(0.086f, 0.106f, 0.137f, 1.0f));

        // Traverse 3D Scene Nodes and rasterize geometry
        std::function<void(const std::shared_ptr<Functions::SceneNode>&)> draw3DRecursive;
        draw3DRecursive = [&](const std::shared_ptr<Functions::SceneNode>& node) {
            if (!node || !node->visible) return;

            if (node->type == "MeshInstance3D" || node->type == "Node3D") {
                Math::Vector3 pos(node->position[0], node->position[1], node->position[2]);
                Math::Vector3 rotDeg(node->rotation[0], node->rotation[1], node->rotation[2]);
                Math::Vector3 rotRad(rotDeg.x * 0.01745329f, rotDeg.y * 0.01745329f, rotDeg.z * 0.01745329f);
                Math::Vector3 scl(std::max(0.01f, node->scale[0]), std::max(0.01f, node->scale[1]), std::max(0.01f, node->scale[2]));

                Math::Transform3D transform(pos, rotRad, scl);
                Renderer::Color tint(node->color[0], node->color[1], node->color[2], node->color[3]);

                m_Renderer3D->DrawMesh(m_CubeMesh, transform, m_Camera3D, tint);
            }

            for (const auto& ch : node->children) {
                draw3DRecursive(ch);
            }
        };

        auto root = m_Functions.GetRootNode();
        if (root) {
            for (const auto& ch : root->children) {
                draw3DRecursive(ch);
            }
        }
    }

    // Sync Framebuffer pixels to CPU texture (for ImGuiSoftwareRenderer)
    std::memcpy(m_ViewportCpuTexture->GetData(), m_ViewportFramebuffer->GetColorBuffer(), width * height * 4);

    // Sync to GPU texture when OpenGL is enabled
#if defined(ANDROID) || defined(__ANDROID__)
    if (m_ViewportTextureId != 0) {
        glBindTexture(GL_TEXTURE_2D, m_ViewportTextureId);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, m_ViewportFramebuffer->GetColorBuffer());
        glBindTexture(GL_TEXTURE_2D, 0);
    }
#endif
}

void EditorView::RenderViewport(float width, float height, float fontScale) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("ViewportPanel", ImVec2(width, height), true, ImGuiWindowFlags_NoScrollbar);

    ImVec2 screenOrigin = ImGui::GetCursorScreenPos();
    ImVec2 viewSize = ImGui::GetContentRegionAvail();
    if (viewSize.x <= 1.0f) viewSize.x = 320.0f;
    if (viewSize.y <= 1.0f) viewSize.y = 240.0f;

    // 1. Real 2D / 3D Scene Rendering to Texture
    RenderSceneToTexture(static_cast<int>(viewSize.x), static_cast<int>(viewSize.y));

    // 2. Display Viewport Texture via ImGui::Image
    ImTextureID texIDToDisplay = (m_ViewportTextureId != 0) ? (ImTextureID)(intptr_t)m_ViewportTextureId : m_ViewportImTextureID;
    ImGui::Image(texIDToDisplay, viewSize);
    const ImVec2 contentCursor = ImGui::GetCursorScreenPos();

    // Navigation (Mouse + Touch gestures)
    if (ImGui::IsItemHovered()) {
        float wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0.0f) {
            AdjustViewportZoom(wheel * 0.1f);
        }

        // Pan: Middle button (Desktop) or 2-finger drag
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
            ImVec2 delta = ImGui::GetIO().MouseDelta;
            m_ViewportPan[0] += delta.x;
            m_ViewportPan[1] += delta.y;
        }

        // Orbit 3D: Right button or 1-finger drag
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
            ImVec2 delta = ImGui::GetIO().MouseDelta;
            if (m_WorkspaceMode == WorkspaceMode::Mode2D || m_Functions.GetViewMode() == Functions::EditorViewMode::Mode2D) {
                m_ViewportPan[0] += delta.x;
                m_ViewportPan[1] += delta.y;
            } else {
                m_Camera3DYaw += delta.x * 0.01f;
                m_Camera3DPitch = std::clamp(m_Camera3DPitch - delta.y * 0.01f, -1.4f, 1.4f);
            }
        }
    }

    // 3. Interactive Transformation Gizmos
    auto selectedNode = m_Functions.GetSelectedNode();
    bool is2DMode = (m_WorkspaceMode == WorkspaceMode::Mode2D || m_Functions.GetViewMode() == Functions::EditorViewMode::Mode2D);

    if (selectedNode && selectedNode->id != m_Functions.GetRootNode()->id && !m_LockedNodes[selectedNode->id]) {
        if (is2DMode) {
            RenderGizmo2D(selectedNode, screenOrigin, viewSize, fontScale);
        } else {
            RenderGizmo3D(selectedNode, screenOrigin, viewSize, fontScale);
        }
    }

    // 4. Viewport Overlay Header (Godot 4 style)
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const char* modeLabel = is2DMode ? "2D" : "3D";
    std::ostringstream overlayText;
    const float zoomPercent = is2DMode
        ? m_ViewportZoom * 100.0f
        : (8.0f / m_Camera3DDistance) * 100.0f;
    overlayText << modeLabel << "  |  " << static_cast<int>(m_FpsSmoothed + 0.5f)
                << " FPS  |  " << static_cast<int>(zoomPercent) << "%";
    const std::string infoStr = overlayText.str();
    const ImVec2 textSize = ImGui::CalcTextSize(infoStr.c_str());
    const ImVec2 overlayP0(screenOrigin.x + 8.0f * fontScale, screenOrigin.y + 8.0f * fontScale);
    const ImVec2 overlayP1(overlayP0.x + textSize.x + 16.0f * fontScale,
                           overlayP0.y + textSize.y + 8.0f * fontScale);
    drawList->AddRectFilled(overlayP0, overlayP1, IM_COL32(13, 17, 23, 220), 6.0f * fontScale);
    drawList->AddRect(overlayP0, overlayP1, IM_COL32(48, 54, 61, 220), 6.0f * fontScale);
    drawList->AddText(ImVec2(overlayP0.x + 8.0f * fontScale, overlayP0.y + 4.0f * fontScale),
                      IM_COL32(240, 246, 252, 245), infoStr.c_str());

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 18.0f * fontScale);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f * fontScale, 4.0f * fontScale));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.106f, 0.137f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.0f, 0.60f, 0.73f, 1.0f));
    const float zoomButtonSize = 34.0f * fontScale;
    const float zoomButtonsWidth = zoomButtonSize * 2.0f + 4.0f * fontScale;
    const ImVec2 zoomPos(screenOrigin.x + viewSize.x - zoomButtonsWidth - 8.0f * fontScale,
                         screenOrigin.y + viewSize.y - zoomButtonSize - 8.0f * fontScale);
    ImGui::SetCursorScreenPos(zoomPos);
    if (ImGui::Button("+##ViewportZoomIn", ImVec2(zoomButtonSize, zoomButtonSize))) {
        AdjustViewportZoom(0.15f);
    }
    ImGui::SameLine(0.0f, 4.0f * fontScale);
    if (ImGui::Button("-##ViewportZoomOut", ImVec2(zoomButtonSize, zoomButtonSize))) {
        AdjustViewportZoom(-0.15f);
    }
    ImGui::SetCursorScreenPos(contentCursor);
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);

    ImGui::EndChild();
    ImGui::PopStyleVar();
}

void EditorView::RenderGizmo2D(const std::shared_ptr<Functions::SceneNode>& node, const ImVec2& screenOrigin, const ImVec2& /*viewSize*/, float fontScale) {
    if (!node) return;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImVec2 mousePos = ImGui::GetIO().MousePos;
    bool mouseDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);

    Math::Vector2 worldPos(node->position[0], node->position[1]);
    Math::Vector2 screenNodePos = m_Camera2D.WorldToScreen(worldPos);
    ImVec2 center(screenOrigin.x + screenNodePos.x, screenOrigin.y + screenNodePos.y);

    float quadW = 48.0f * std::abs(node->scale[0]) * m_ViewportZoom;
    float quadH = 48.0f * std::abs(node->scale[1]) * m_ViewportZoom;
    float halfW = quadW * 0.5f;
    float halfH = quadH * 0.5f;

    ImVec2 corners[4] = {
        ImVec2(center.x - halfW, center.y - halfH),
        ImVec2(center.x + halfW, center.y - halfH),
        ImVec2(center.x + halfW, center.y + halfH),
        ImVec2(center.x - halfW, center.y + halfH)
    };

    // Draw selection rectangle & corner handles
    drawList->AddRect(corners[0], corners[2], COLOR_SELECTION, 2.0f, 0, 1.5f);

    float handleR = 4.0f * fontScale;
    for (int i = 0; i < 4; ++i) {
        drawList->AddRectFilled(
            ImVec2(corners[i].x - handleR, corners[i].y - handleR),
            ImVec2(corners[i].x + handleR, corners[i].y + handleR),
            IM_COL32(255, 255, 255, 255)
        );
        drawList->AddRect(
            ImVec2(corners[i].x - handleR, corners[i].y - handleR),
            ImVec2(corners[i].x + handleR, corners[i].y + handleR),
            COLOR_SELECTION,
            0.0f, 0, 1.0f
        );
    }

    // Interactive Translation Arrows: X (Red), Y (Green)
    float arrowLen = 50.0f * fontScale;
    ImVec2 xEnd(center.x + arrowLen, center.y);
    ImVec2 yEnd(center.x, center.y - arrowLen);

    drawList->AddLine(center, xEnd, COLOR_AXIS_X, 2.5f);
    drawList->AddTriangleFilled(xEnd, ImVec2(xEnd.x - 8.0f, xEnd.y - 4.0f), ImVec2(xEnd.x - 8.0f, xEnd.y + 4.0f), COLOR_AXIS_X);

    drawList->AddLine(center, yEnd, COLOR_AXIS_Y, 2.5f);
    drawList->AddTriangleFilled(yEnd, ImVec2(yEnd.x - 4.0f, yEnd.y + 8.0f), ImVec2(yEnd.x + 4.0f, yEnd.y + 8.0f), COLOR_AXIS_Y);

    // Center handle
    drawList->AddCircleFilled(center, 4.0f * fontScale, COLOR_SELECTION);

    // Hit-testing and Dragging Logic
    if (mouseDown && !m_IsDraggingGizmo) {
        if (std::hypot(mousePos.x - xEnd.x, mousePos.y - xEnd.y) < 14.0f * fontScale) {
            m_IsDraggingGizmo = true;
            m_ActiveGizmoAxis = GizmoAxis::X;
            m_GizmoDragStartMouse = mousePos;
            m_GizmoInitialPos[0] = node->position[0];
        } else if (std::hypot(mousePos.x - yEnd.x, mousePos.y - yEnd.y) < 14.0f * fontScale) {
            m_IsDraggingGizmo = true;
            m_ActiveGizmoAxis = GizmoAxis::Y;
            m_GizmoDragStartMouse = mousePos;
            m_GizmoInitialPos[1] = node->position[1];
        } else if (std::hypot(mousePos.x - center.x, mousePos.y - center.y) < 12.0f * fontScale) {
            m_IsDraggingGizmo = true;
            m_ActiveGizmoAxis = GizmoAxis::Center;
            m_GizmoDragStartMouse = mousePos;
            m_GizmoInitialPos[0] = node->position[0];
            m_GizmoInitialPos[1] = node->position[1];
        }
    }

    if (m_IsDraggingGizmo) {
        if (mouseDown) {
            float deltaMouseX = (mousePos.x - m_GizmoDragStartMouse.x) / m_ViewportZoom;
            float deltaMouseY = (mousePos.y - m_GizmoDragStartMouse.y) / m_ViewportZoom;

            if (m_ActiveGizmoAxis == GizmoAxis::X) {
                node->position[0] = m_GizmoInitialPos[0] + deltaMouseX;
            } else if (m_ActiveGizmoAxis == GizmoAxis::Y) {
                node->position[1] = m_GizmoInitialPos[1] - deltaMouseY;
            } else if (m_ActiveGizmoAxis == GizmoAxis::Center) {
                node->position[0] = m_GizmoInitialPos[0] + deltaMouseX;
                node->position[1] = m_GizmoInitialPos[1] - deltaMouseY;
            }
        } else {
            m_IsDraggingGizmo = false;
            m_ActiveGizmoAxis = GizmoAxis::None;
        }
    }
}

void EditorView::RenderGizmo3D(const std::shared_ptr<Functions::SceneNode>& node, const ImVec2& screenOrigin, const ImVec2& viewSize, float fontScale) {
    if (!node) return;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImVec2 mousePos = ImGui::GetIO().MousePos;
    bool mouseDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);

    Math::Vector3 worldPos(node->position[0], node->position[1], node->position[2]);

    auto projectWorldToScreen = [&](const Math::Vector3& pt) -> ImVec2 {
        Math::Matrix4x4 vp = m_Camera3D.GetViewProjectionMatrix();
        Math::Vector4 clip = vp * Math::Vector4(pt, 1.0f);
        if (clip.w <= 0.001f) clip.w = 0.001f;
        float invW = 1.0f / clip.w;
        float ndcX = clip.x * invW;
        float ndcY = clip.y * invW;
        float sx = screenOrigin.x + (ndcX + 1.0f) * 0.5f * viewSize.x;
        float sy = screenOrigin.y + (1.0f - ndcY) * 0.5f * viewSize.y;
        return ImVec2(sx, sy);
    };

    ImVec2 origin2D = projectWorldToScreen(worldPos);
    float axisLen = 1.2f;

    ImVec2 xEnd = projectWorldToScreen(worldPos + Math::Vector3(axisLen, 0, 0));
    ImVec2 yEnd = projectWorldToScreen(worldPos + Math::Vector3(0, axisLen, 0));
    ImVec2 zEnd = projectWorldToScreen(worldPos + Math::Vector3(0, 0, axisLen));

    // Draw 3D axis arrows: X (Red), Y (Green), Z (Blue)
    drawList->AddLine(origin2D, xEnd, COLOR_AXIS_X, 2.5f);
    drawList->AddCircleFilled(xEnd, 5.0f * fontScale, COLOR_AXIS_X);

    drawList->AddLine(origin2D, yEnd, COLOR_AXIS_Y, 2.5f);
    drawList->AddCircleFilled(yEnd, 5.0f * fontScale, COLOR_AXIS_Y);

    drawList->AddLine(origin2D, zEnd, COLOR_AXIS_Z, 2.5f);
    drawList->AddCircleFilled(zEnd, 5.0f * fontScale, COLOR_AXIS_Z);

    drawList->AddCircleFilled(origin2D, 4.0f * fontScale, COLOR_SELECTION);

    // Hit-testing and 3D Dragging
    if (mouseDown && !m_IsDraggingGizmo) {
        if (std::hypot(mousePos.x - xEnd.x, mousePos.y - xEnd.y) < 14.0f * fontScale) {
            m_IsDraggingGizmo = true;
            m_ActiveGizmoAxis = GizmoAxis::X;
            m_GizmoDragStartMouse = mousePos;
            m_GizmoInitialPos[0] = node->position[0];
        } else if (std::hypot(mousePos.x - yEnd.x, mousePos.y - yEnd.y) < 14.0f * fontScale) {
            m_IsDraggingGizmo = true;
            m_ActiveGizmoAxis = GizmoAxis::Y;
            m_GizmoDragStartMouse = mousePos;
            m_GizmoInitialPos[1] = node->position[1];
        } else if (std::hypot(mousePos.x - zEnd.x, mousePos.y - zEnd.y) < 14.0f * fontScale) {
            m_IsDraggingGizmo = true;
            m_ActiveGizmoAxis = GizmoAxis::Z;
            m_GizmoDragStartMouse = mousePos;
            m_GizmoInitialPos[2] = node->position[2];
        }
    }

    if (m_IsDraggingGizmo) {
        if (mouseDown) {
            float deltaMouseX = (mousePos.x - m_GizmoDragStartMouse.x) * 0.02f;
            float deltaMouseY = (mousePos.y - m_GizmoDragStartMouse.y) * 0.02f;

            if (m_ActiveGizmoAxis == GizmoAxis::X) {
                node->position[0] = m_GizmoInitialPos[0] + deltaMouseX;
            } else if (m_ActiveGizmoAxis == GizmoAxis::Y) {
                node->position[1] = m_GizmoInitialPos[1] - deltaMouseY;
            } else if (m_ActiveGizmoAxis == GizmoAxis::Z) {
                node->position[2] = m_GizmoInitialPos[2] + deltaMouseX;
            }
        } else {
            m_IsDraggingGizmo = false;
            m_ActiveGizmoAxis = GizmoAxis::None;
        }
    }
}

void EditorView::RenderScriptWorkspace(float width, float height, float fontScale) {
    m_ScriptEditor.Render(width, height, fontScale);
}

void EditorView::RenderAssetLibWorkspace(float width, float height, float fontScale) {
    ImGui::BeginChild("AssetLibWorkspacePanel", ImVec2(width, height), true);

    ImGui::TextColored(ImVec4(0.00f, 0.706f, 0.847f, 1.0f), "NAVEGADOR DE ARQUIVOS E ASSETS DO PROJETO");
    ImGui::Separator();

    float folderColW = 180.0f * fontScale;
    float filesColW = width - folderColW - ImGui::GetStyle().ItemSpacing.x * 2.0f;

    // Left Column: Asset folders
    ImGui::BeginChild("AssetFoldersNav", ImVec2(folderColW, height - 36.0f * fontScale), true);
    const char* folders[] = {
        "Assets", "Assets/3D", "Assets/Images", "Assets/Videos",
        "Assets/Audio", "Assets/Fonts", "Scenes", "Scripts"
    };

    for (int i = 0; i < 8; ++i) {
        bool isSelected = (m_SelectedFolder == folders[i]);
        if (isSelected) {
            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.0f, 0.706f, 0.847f, 0.35f));
        }
        if (ImGui::Selectable(folders[i], isSelected)) {
            m_SelectedFolder = folders[i];
            m_ActiveAssetCategory = std::max(0, i - 1);
        }
        if (isSelected) {
            ImGui::PopStyleColor();
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // Right Column: Files Grid
    ImGui::BeginChild("AssetFilesNavGrid", ImVec2(filesColW, height - 36.0f * fontScale), true);
    auto files = m_Functions.GetAssetFiles(m_SelectedFolder);
    if (files.empty()) {
        ImGui::TextDisabled("Nenhum arquivo encontrado em %s/", m_SelectedFolder.c_str());
    } else {
        float fileBtnW = 120.0f * fontScale;
        for (const auto& file : files) {
            if (ImGui::Button(file.c_str(), ImVec2(fileBtnW, 30.0f * fontScale))) {
                m_Functions.AddLog("[FILES] Selecionado: " + file);
            }
            ImGui::SameLine();
        }
        ImGui::NewLine();
    }
    ImGui::EndChild();

    ImGui::EndChild();
}

void EditorView::RenderInspector(float width, float height, float fontScale) {
    ImGui::BeginChild("InspectorPanel", ImVec2(width, height), true);

    ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "INSPETOR");
    ImGui::Separator();

    auto selected = m_Functions.GetSelectedNode();
    if (selected) {
        char nameBuf[128];
        std::strncpy(nameBuf, selected->name.c_str(), sizeof(nameBuf) - 1);
        nameBuf[sizeof(nameBuf) - 1] = '\0';

        ImGui::TextColored(ImVec4(0.941f, 0.965f, 0.988f, 1.0f), "%s", selected->name.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("[%s]", selected->type.c_str());
        ImGui::Text("Nome:");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputText("##NodeNameInput", nameBuf, sizeof(nameBuf))) {
            selected->name = nameBuf;
        }

        ImGui::TextDisabled("Tipo: %s | ID: %u", selected->type.c_str(), selected->id);
        ImGui::Separator();

        // 1. Transform Section (Godot style with Reset ⟲ buttons)
        if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
            auto drawVectorControl = [fontScale](const char* label, float* values, float speed,
                                                 float minValue, float maxValue, float resetValue) {
                ImGui::TextDisabled("%s", label);
                ImGui::PushID(label);
                const char* axisLabels[] = {"X", "Y", "Z"};
                const ImVec4 axisColors[] = {
                    ImVec4(0.937f, 0.267f, 0.267f, 1.0f),
                    ImVec4(0.133f, 0.773f, 0.369f, 1.0f),
                    ImVec4(0.231f, 0.510f, 0.965f, 1.0f)
                };
                const float resetWidth = 26.0f * fontScale;
                for (int axis = 0; axis < 3; ++axis) {
                    ImGui::PushID(axis);
                    ImGui::TextColored(axisColors[axis], "%s", axisLabels[axis]);
                    ImGui::SameLine(0.0f, 8.0f * fontScale);
                    ImGui::SetNextItemWidth(std::max(30.0f * fontScale,
                        ImGui::GetContentRegionAvail().x - resetWidth - ImGui::GetStyle().ItemSpacing.x));
                    ImGui::DragFloat("##AxisValue", &values[axis], speed, minValue, maxValue, "%.3f");
                    ImGui::SameLine();
                    if (ImGui::SmallButton("↺##AxisReset")) values[axis] = resetValue;
                    ImGui::PopID();
                }
                ImGui::PopID();
            };

            drawVectorControl("Posição", selected->position, 0.5f, -100000.0f, 100000.0f, 0.0f);
            drawVectorControl("Rotação", selected->rotation, 1.0f, -360.0f, 360.0f, 0.0f);
            drawVectorControl("Escala", selected->scale, 0.05f, 0.001f, 100.0f, 1.0f);
        }

        // 2. Visual / Material Section
        if (ImGui::CollapsingHeader("Visual / Material", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Visível", &selected->visible);
            ImGui::ColorEdit4("Cor Base", selected->color);

            ImGui::Text("Textura:");
            char texBuf[256];
            std::strncpy(texBuf, selected->texturePath.c_str(), sizeof(texBuf) - 1);
            texBuf[sizeof(texBuf) - 1] = '\0';
            if (ImGui::InputTextWithHint("##TexPath", "Assets/Images/...", texBuf, sizeof(texBuf))) {
                selected->texturePath = texBuf;
            }

            ImGui::Text("Malha 3D:");
            char meshBuf[256];
            std::strncpy(meshBuf, selected->meshPath.c_str(), sizeof(meshBuf) - 1);
            meshBuf[sizeof(meshBuf) - 1] = '\0';
            if (ImGui::InputTextWithHint("##MeshPath", "Assets/3D/...", meshBuf, sizeof(meshBuf))) {
                selected->meshPath = meshBuf;
            }
        }

        // 3. Physics Section (Body Type, Mass, Colliders)
        if (ImGui::CollapsingHeader("Física", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Habilitar Colisor", &selected->hasCollision);
            ImGui::Checkbox("Habilitar Corpo Rígido", &selected->isRigidBody);

            int bt = static_cast<int>(selected->bodyType);
            const char* bodyTypes[] = { "Estático (Static)", "Dinâmico (Dynamic)", "Cinemático (Kinematic)" };
            if (ImGui::Combo("Tipo de Corpo", &bt, bodyTypes, 3)) {
                selected->bodyType = static_cast<Functions::PhysicsBodyType>(bt);
            }

            ImGui::DragFloat("Massa", &selected->mass, 0.1f, 0.01f, 100.0f);
            ImGui::SliderFloat("Atrito", &selected->friction, 0.0f, 1.0f);
            ImGui::SliderFloat("Elasticidade", &selected->bounce, 0.0f, 1.0f);

            const char* shapes[] = { "Box (Caixa)", "Circle/Sphere (Esfera)", "Capsule (Cápsula)" };
            ImGui::Combo("Forma do Colisor", &selected->collisionShape, shapes, 3);
        }

        // 4. Script Section
        if (ImGui::CollapsingHeader("Scripts", ImGuiTreeNodeFlags_DefaultOpen)) {
            char scriptBuf[256];
            std::strncpy(scriptBuf, selected->scriptPath.c_str(), sizeof(scriptBuf) - 1);
            scriptBuf[sizeof(scriptBuf) - 1] = '\0';
            if (ImGui::InputTextWithHint("##ScriptPath", "Scripts/Player.sharp", scriptBuf, sizeof(scriptBuf))) {
                selected->scriptPath = scriptBuf;
            }

            if (ImGui::Button("Abrir no Editor", ImVec2(-1, 26.0f * fontScale))) {
                if (!selected->scriptPath.empty()) {
                    m_ScriptEditor.OpenScript(selected->scriptPath);
                }
                SetWorkspaceMode(WorkspaceMode::Script);
            }
        }
    } else {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.85f, 1.0f), "Nenhum nó selecionado.");
        ImGui::TextDisabled("Selecione um nó na Hierarquia à esquerda para inspecionar e editar propriedades.");
    }

    ImGui::EndChild();
}

void EditorView::RenderBottomPanel(float width, float height, float fontScale) {
    ImGui::BeginChild("BottomDockPanel", ImVec2(width, height), true);

    if (ImGui::BeginTabBar("GodotBottomTabBar")) {
        // Tab 1: [ 📁 Arquivos ]
        if (ImGui::BeginTabItem("📁 Arquivos")) {
            float treeColW = 160.0f * fontScale;
            float gridColW = ImGui::GetContentRegionAvail().x - treeColW - ImGui::GetStyle().ItemSpacing.x;

            // Column 1: Folder Tree
            ImGui::BeginChild("FileSystemFolderTree", ImVec2(treeColW, 0), true);
            const char* folders[] = {
                "Assets", "Assets/3D", "Assets/Images", "Assets/Videos",
                "Assets/Audio", "Assets/Fonts", "Scenes", "Scripts"
            };

            for (int i = 0; i < 8; ++i) {
                bool isSelected = (m_SelectedFolder == folders[i]);
                if (isSelected) {
                    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.0f, 0.706f, 0.847f, 0.35f));
                }
                if (ImGui::Selectable(folders[i], isSelected)) {
                    m_SelectedFolder = folders[i];
                    m_ActiveAssetCategory = std::max(0, i - 1);
                }
                if (isSelected) {
                    ImGui::PopStyleColor();
                }
            }
            ImGui::EndChild();

            ImGui::SameLine();

            // Column 2: Files Grid
            ImGui::BeginChild("FileSystemFilesGrid", ImVec2(gridColW, 0), true);
            auto files = m_Functions.GetAssetFiles(m_SelectedFolder);
            if (files.empty()) {
                ImGui::TextDisabled("Nenhum arquivo encontrado em %s/", m_SelectedFolder.c_str());
            } else {
                float fileBtnW = 110.0f * fontScale;
                for (const auto& file : files) {
                    if (ImGui::Button(file.c_str(), ImVec2(fileBtnW, 26.0f * fontScale))) {
                        m_Functions.AddLog("[FILESYSTEM] Arquivo selecionado: " + file);
                        auto sel = m_Functions.GetSelectedNode();
                        if (sel) {
                            if (m_SelectedFolder == "Assets/Images") {
                                sel->texturePath = m_SelectedFolder + "/" + file;
                            } else if (m_SelectedFolder == "Assets/3D") {
                                sel->meshPath = m_SelectedFolder + "/" + file;
                            } else if (m_SelectedFolder == "Scripts") {
                                sel->scriptPath = m_SelectedFolder + "/" + file;
                            }
                        }
                    }
                    ImGui::SameLine();
                }
                ImGui::NewLine();
            }
            ImGui::EndChild();

            ImGui::EndTabItem();
        }

        // Tab 2: [ 📋 Console ]
        if (ImGui::BeginTabItem("📋 Console")) {
            if (ImGui::SmallButton("Limpar")) {
                m_Functions.ClearLogs();
            }
            ImGui::SameLine();
            ImGui::TextDisabled("(%zu mensagens)", m_Functions.GetLogs().size());
            ImGui::Separator();

            ImGui::BeginChild("ConsoleScroll", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);
            for (const auto& log : m_Functions.GetLogs()) {
                const size_t badgeEnd = log.empty() || log.front() != '[' ? std::string::npos : log.find(']');
                if (badgeEnd != std::string::npos) {
                    const std::string badge = log.substr(0, badgeEnd + 1);
                    ImVec4 badgeColor(0.545f, 0.580f, 0.620f, 1.0f);
                    if (badge == "[ERRO]" || badge == "[ERROR]") {
                        badgeColor = ImVec4(0.937f, 0.267f, 0.267f, 1.0f);
                    } else if (badge == "[AVISO]" || badge == "[WARN]") {
                        badgeColor = ImVec4(0.98f, 0.75f, 0.20f, 1.0f);
                    } else if (badge == "[INFO]") {
                        badgeColor = ImVec4(0.0f, 0.706f, 0.847f, 1.0f);
                    }
                    ImGui::TextColored(badgeColor, "%s", badge.c_str());
                    ImGui::SameLine(0.0f, 6.0f * fontScale);
                    ImGui::TextUnformatted(log.c_str() + badgeEnd + 1);
                } else {
                    ImGui::TextUnformatted(log.c_str());
                }
            }
            if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
                ImGui::SetScrollHereY(1.0f);
            }
            ImGui::EndChild();

            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }

    ImGui::EndChild();
}

void EditorView::RenderMiniAssistant(float width, float height, float fontScale) {
    ImGui::BeginChild("MiniAssistantPanel", ImVec2(width, height), true);

    ImGui::TextColored(ImVec4(0.00f, 0.85f, 0.95f, 1.0f), "ASSISTENTE");
    ImGui::Separator();

    float historyH = height - 70.0f * fontScale;
    ImGui::BeginChild("AssistantHistory", ImVec2(0, historyH), false);
    for (const auto& msg : m_AssistantHistory) {
        ImGui::TextWrapped("%s", msg.c_str());
        ImGui::Spacing();
    }
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();

    ImGui::Separator();

    ImGui::SetNextItemWidth(width - 45.0f * fontScale);
    bool enter = ImGui::InputText("##AssistInput", m_AssistantInput, sizeof(m_AssistantInput), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button(">", ImVec2(28.0f * fontScale, ImGui::GetFrameHeight())) || enter) {
        if (std::strlen(m_AssistantInput) > 0) {
            std::string userPrompt = m_AssistantInput;
            m_AssistantHistory.push_back("Você: " + userPrompt);
            m_AssistantHistory.push_back("Assistente: Compreendi! Integrado ao pipeline 2D/3D.");
            m_AssistantInput[0] = '\0';
        }
    }

    ImGui::EndChild();
}

} // namespace Sharp::Interface
