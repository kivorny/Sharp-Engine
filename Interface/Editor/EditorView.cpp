#include "Interface/Editor/EditorView.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include <cmath>
#include <algorithm>
#include <cstring>
#include <iomanip>
#include <sstream>

namespace Sharp::Interface {

EditorView::EditorView() {
    m_AssistantHistory.push_back("Mini Assistente: Olá! Estou pronto para ajudar com nós, scripts ou configurações da cena.");
}

bool EditorView::OpenProject(const std::string& projectPath) {
    m_ShouldReturnToHub = false;
    bool ok = m_Functions.LoadProject(projectPath);
    if (ok) {
        m_AssistantHistory.push_back("Mini Assistente: Projeto aberto! Experimente adicionar nós 2D ou 3D na Hierarquia.");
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

    // Dark industrial styling: graphite #0d1117 / #161b22 with cyan neon accents #00b4d8 / #0077b6
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.051f, 0.067f, 0.090f, 1.0f)); // #0d1117
    ImGui::PushStyleColor(ImGuiCol_MenuBarBg, ImVec4(0.086f, 0.106f, 0.133f, 1.0f)); // #161b22
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.00f, 0.467f, 0.714f, 0.45f));   // neon cyan subtle
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.00f, 0.706f, 0.847f, 0.65f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.00f, 0.706f, 0.847f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.12f, 0.18f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.00f, 0.467f, 0.714f, 0.80f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.00f, 0.706f, 0.847f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.07f, 0.09f, 0.12f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.10f, 0.14f, 0.20f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.12f, 0.18f, 0.28f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Tab, ImVec4(0.07f, 0.09f, 0.13f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_TabHovered, ImVec4(0.00f, 0.467f, 0.714f, 0.70f));
    ImGui::PushStyleColor(ImGuiCol_TabActive, ImVec4(0.00f, 0.467f, 0.714f, 1.0f));

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f * scale, 6.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f * scale, 6.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f * scale);

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);

    ImGuiWindowFlags mainFlags = ImGuiWindowFlags_MenuBar |
                                 ImGuiWindowFlags_NoTitleBar |
                                 ImGuiWindowFlags_NoResize |
                                 ImGuiWindowFlags_NoMove |
                                 ImGuiWindowFlags_NoCollapse |
                                 ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::Begin("SharpEngineMainWindow", nullptr, mainFlags);

    // 1. Top Menu Bar
    RenderTopMenuBar();

    // 2. Action Toolbar
    RenderToolbar(scale);

    ImGui::Separator();

    // Available screen space for panels
    ImVec2 contentSize = ImGui::GetContentRegionAvail();
    float totalW = contentSize.x;
    float totalH = contentSize.y;

    // Layout configuration
    // Mobile landscape / compact detection
    bool isCompact = (totalW < 800.0f * scale);

    float bottomH = std::clamp(totalH * 0.28f, 110.0f * scale, 220.0f * scale);
    float upperH = totalH - bottomH - ImGui::GetStyle().ItemSpacing.y;

    float leftW = isCompact ? std::clamp(totalW * 0.24f, 150.0f * scale, 200.0f * scale)
                            : std::clamp(totalW * 0.20f, 190.0f * scale, 280.0f * scale);

    float rightW = isCompact ? std::clamp(totalW * 0.26f, 160.0f * scale, 220.0f * scale)
                             : std::clamp(totalW * 0.24f, 220.0f * scale, 340.0f * scale);

    float assistantW = (m_ShowMiniAssistant && !isCompact) ? std::clamp(totalW * 0.16f, 150.0f * scale, 220.0f * scale) : 0.0f;

    float centerW = totalW - leftW - rightW - assistantW - (ImGui::GetStyle().ItemSpacing.x * (m_ShowMiniAssistant && !isCompact ? 3.0f : 2.0f));
    if (centerW < 180.0f * scale) centerW = 180.0f * scale;

    // Left Panel: Scene Hierarchy
    RenderSceneHierarchy(leftW, upperH, scale);

    ImGui::SameLine();

    // Center Panel: Viewport
    RenderViewport(centerW, upperH, scale);

    ImGui::SameLine();

    // Right Panel: Inspector
    RenderInspector(rightW, upperH, scale);

    if (m_ShowMiniAssistant && !isCompact) {
        ImGui::SameLine();
        RenderMiniAssistant(assistantW, upperH, scale);
    }

    // Bottom Panel: Assets Navigator & Console
    RenderBottomPanel(totalW, bottomH, scale);

    ImGui::End();

    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(14);
}

void EditorView::RenderTopMenuBar() {
    if (ImGui::BeginMenuBar()) {
        if (ImGui::BeginMenu("Arquivo")) {
            if (ImGui::MenuItem("Salvar Cena", "Ctrl+S")) {
                m_Functions.SaveProject();
            }
            if (ImGui::MenuItem("Novo Projeto")) {
                CloseProject();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Sair")) {
                CloseProject();
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Editar")) {
            if (ImGui::MenuItem("Desfazer", "Ctrl+Z")) {
                m_Functions.AddLog("[INFO] Desfazer acionado.");
            }
            if (ImGui::MenuItem("Refazer", "Ctrl+Y")) {
                m_Functions.AddLog("[INFO] Refazer acionado.");
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Projeto")) {
            if (ImGui::MenuItem("Configurações do Projeto")) {
                m_ShowProjectSettingsModal = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Voltar ao Hub de Projetos")) {
                CloseProject();
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Cena")) {
            if (ImGui::MenuItem("Nova Cena")) {
                m_Functions.AddLog("[INFO] Nova cena criada.");
            }
            if (ImGui::MenuItem("Adicionar Nó...")) {
                m_ShowAddNodePopup = true;
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Ajuda")) {
            if (ImGui::MenuItem("Sobre a Sharp Engine")) {
                m_ShowAboutModal = true;
            }
            if (ImGui::MenuItem("Documentação")) {
                m_Functions.AddLog("[INFO] Abrindo documentação da Sharp Engine.");
            }
            ImGui::EndMenu();
        }

        ImGui::EndMenuBar();
    }
}

void EditorView::RenderToolbar(float fontScale) {
    float btnH = std::max(26.0f * fontScale, ImGui::GetFrameHeight());
    float btnW = 54.0f * fontScale;

    // Viewport Mode Buttons: [ 2D ] and [ 3D ]
    bool is2D = (m_Functions.GetViewMode() == Functions::EditorViewMode::Mode2D);
    bool is3D = (m_Functions.GetViewMode() == Functions::EditorViewMode::Mode3D);

    if (is2D) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.00f, 0.467f, 0.714f, 1.0f));
    }
    if (ImGui::Button("[ 2D ]", ImVec2(btnW, btnH))) {
        m_Functions.SetViewMode(Functions::EditorViewMode::Mode2D);
    }
    if (is2D) {
        ImGui::PopStyleColor();
    }

    ImGui::SameLine();

    if (is3D) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.00f, 0.467f, 0.714f, 1.0f));
    }
    if (ImGui::Button("[ 3D ]", ImVec2(btnW, btnH))) {
        m_Functions.SetViewMode(Functions::EditorViewMode::Mode3D);
    }
    if (is3D) {
        ImGui::PopStyleColor();
    }

    ImGui::SameLine(0, 16.0f * fontScale);

    // Playback Controls
    auto playState = m_Functions.GetPlayState();

    if (playState == Functions::EditorPlayState::Playing) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.58f, 0.28f, 1.0f));
    }
    if (ImGui::Button("▶ Executar", ImVec2(90.0f * fontScale, btnH))) {
        m_Functions.SetPlayState(Functions::EditorPlayState::Playing);
    }
    if (playState == Functions::EditorPlayState::Playing) {
        ImGui::PopStyleColor();
    }

    ImGui::SameLine();

    if (playState == Functions::EditorPlayState::Paused) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.55f, 0.10f, 1.0f));
    }
    if (ImGui::Button("⏸ Pausar", ImVec2(80.0f * fontScale, btnH))) {
        m_Functions.SetPlayState(Functions::EditorPlayState::Paused);
    }
    if (playState == Functions::EditorPlayState::Paused) {
        ImGui::PopStyleColor();
    }

    ImGui::SameLine();

    if (ImGui::Button("⏹ Parar", ImVec2(74.0f * fontScale, btnH))) {
        m_Functions.SetPlayState(Functions::EditorPlayState::Stopped);
    }

    ImGui::SameLine();

    // Toggle Mini Assistant button
    const char* assistLabel = m_ShowMiniAssistant ? "Assistente [✓]" : "Assistente [ ]";
    if (ImGui::Button(assistLabel, ImVec2(100.0f * fontScale, btnH))) {
        m_ShowMiniAssistant = !m_ShowMiniAssistant;
    }

    // Right side: Project Name + smoothed FPS
    float availX = ImGui::GetContentRegionAvail().x;
    std::string projName = m_Functions.GetCurrentProject().name.empty() ? "Projeto Sem Nome" : m_Functions.GetCurrentProject().name;
    std::string rightInfo = projName + " | " + std::to_string(static_cast<int>(m_FpsSmoothed + 0.5f)) + " FPS";
    float infoW = ImGui::CalcTextSize(rightInfo.c_str()).x;

    if (availX > infoW + 10.0f * fontScale) {
        ImGui::SameLine(ImGui::GetWindowWidth() - infoW - 16.0f * fontScale);
        ImGui::TextColored(ImVec4(0.00f, 0.706f, 0.847f, 1.0f), "%s", rightInfo.c_str());
    }
}

void EditorView::RenderSceneHierarchy(float width, float height, float fontScale) {
    ImGui::BeginChild("SceneHierarchyPanel", ImVec2(width, height), true);

    ImGui::TextColored(ImVec4(0.00f, 0.706f, 0.847f, 1.0f), "HIERARQUIA DA CENA");
    ImGui::SameLine(ImGui::GetWindowWidth() - 72.0f * fontScale);
    if (ImGui::Button("+ Nó", ImVec2(56.0f * fontScale, ImGui::GetFrameHeight()))) {
        m_ShowAddNodePopup = true;
    }

    ImGui::Separator();

    auto root = m_Functions.GetRootNode();
    if (root) {
        RenderHierarchyRecursive(root, fontScale);
    } else {
        ImGui::TextDisabled("Cena vazia.");
    }

    // Modal / Popup to add nodes
    if (m_ShowAddNodePopup) {
        ImGui::OpenPopup("Adicionar Novo Nó");
    }

    if (ImGui::BeginPopupModal("Adicionar Novo Nó", &m_ShowAddNodePopup, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.00f, 0.706f, 0.847f, 1.0f), "Selecione o tipo de nó para adicionar:");
        ImGui::Separator();

        const char* nodeTypes[] = {
            "Node2D", "Sprite2D", "Camera2D",
            "Node3D", "MeshInstance3D", "Camera3D", "Light3D"
        };

        for (const char* t : nodeTypes) {
            if (ImGui::Button(t, ImVec2(180.0f * fontScale, 28.0f * fontScale))) {
                auto targetParent = m_Functions.GetSelectedNode() ? m_Functions.GetSelectedNode() : m_Functions.GetRootNode();
                m_Functions.AddNode(targetParent, std::string(t) + "_" + std::to_string(std::rand() % 100), t);
                m_ShowAddNodePopup = false;
                ImGui::CloseCurrentPopup();
            }
        }

        ImGui::Spacing();
        if (ImGui::Button("Cancelar", ImVec2(180.0f * fontScale, 28.0f * fontScale))) {
            m_ShowAddNodePopup = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    ImGui::EndChild();
}

void EditorView::RenderHierarchyRecursive(const std::shared_ptr<Functions::SceneNode>& node, float fontScale) {
    if (!node) return;

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (node->children.empty()) {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }
    if (m_Functions.GetSelectedNodeId() == node->id) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }

    std::string label = node->name + " (" + node->type + ")";
    bool isOpen = ImGui::TreeNodeEx((void*)(intptr_t)node->id, flags, "%s", label.c_str());

    if (ImGui::IsItemClicked()) {
        m_Functions.SelectNode(node->id);
    }

    // Context menu on node
    if (ImGui::BeginPopupContextItem()) {
        if (ImGui::MenuItem("Adicionar Filho...")) {
            m_Functions.SelectNode(node->id);
            m_ShowAddNodePopup = true;
        }
        if (node->id != m_Functions.GetRootNode()->id) {
            if (ImGui::MenuItem("Remover Nó")) {
                m_Functions.RemoveNode(node->id);
                ImGui::EndPopup();
                if (isOpen) ImGui::TreePop();
                return;
            }
        }
        ImGui::EndPopup();
    }

    if (isOpen) {
        for (const auto& child : node->children) {
            RenderHierarchyRecursive(child, fontScale);
        }
        ImGui::TreePop();
    }
}

void EditorView::RenderViewport(float width, float height, float fontScale) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("ViewportPanel", ImVec2(width, height), true, ImGuiWindowFlags_NoScrollbar);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImVec2 screenPos = ImGui::GetCursorScreenPos();
    ImVec2 viewSize = ImGui::GetContentRegionAvail();
    ImVec2 viewEnd(screenPos.x + viewSize.x, screenPos.y + viewSize.y);

    // Dark slate background for viewport
    drawList->AddRectFilled(screenPos, viewEnd, IM_COL32(11, 15, 23, 255));

    // Procedural Grid
    float gridSize = 32.0f * m_ViewportZoom;
    ImU32 gridColor = IM_COL32(28, 38, 56, 120);
    ImU32 axisColorX = IM_COL32(220, 60, 60, 200);  // Red
    ImU32 axisColorY = IM_COL32(60, 220, 90, 200);  // Green
    ImU32 axisColorZ = IM_COL32(50, 140, 240, 200); // Blue for 3D

    ImVec2 center(screenPos.x + viewSize.x * 0.5f + m_ViewportPan[0],
                  screenPos.y + viewSize.y * 0.5f + m_ViewportPan[1]);

    // Grid vertical lines
    for (float x = std::fmod(center.x - screenPos.x, gridSize); x < viewSize.x; x += gridSize) {
        drawList->AddLine(ImVec2(screenPos.x + x, screenPos.y), ImVec2(screenPos.x + x, viewEnd.y), gridColor);
    }
    // Grid horizontal lines
    for (float y = std::fmod(center.y - screenPos.y, gridSize); y < viewSize.y; y += gridSize) {
        drawList->AddLine(ImVec2(screenPos.x, screenPos.y + y), ImVec2(viewEnd.x, screenPos.y + y), gridColor);
    }

    // Axes
    drawList->AddLine(ImVec2(screenPos.x, center.y), ImVec2(viewEnd.x, center.y), axisColorX, 1.5f);
    drawList->AddLine(ImVec2(center.x, screenPos.y), ImVec2(center.x, viewEnd.y), axisColorY, 1.5f);

    if (m_Functions.GetViewMode() == Functions::EditorViewMode::Mode3D) {
        // Draw diagonal Z-axis projection for 3D depth
        drawList->AddLine(ImVec2(center.x - 120.0f, center.y + 70.0f), ImVec2(center.x + 120.0f, center.y - 70.0f), axisColorZ, 1.5f);
    }

    // Simulated Game Camera Rect bounds (16:9 ratio in center)
    float camW = 240.0f * m_ViewportZoom;
    float camH = 135.0f * m_ViewportZoom;
    ImVec2 camP0(center.x - camW * 0.5f, center.y - camH * 0.5f);
    ImVec2 camP1(center.x + camW * 0.5f, center.y + camH * 0.5f);
    drawList->AddRect(camP0, camP1, IM_COL32(0, 180, 216, 180), 2.0f, 0, 1.5f);
    drawList->AddText(ImVec2(camP0.x + 4.0f, camP0.y + 4.0f), IM_COL32(0, 180, 216, 200), "Câmera (1920x1080)");

    // Compact Top Overlay Bar
    ImVec2 overlayP0(screenPos.x + 8.0f * fontScale, screenPos.y + 8.0f * fontScale);
    ImVec2 overlayP1(overlayP0.x + 280.0f * fontScale, overlayP0.y + 26.0f * fontScale);
    drawList->AddRectFilled(overlayP0, overlayP1, IM_COL32(18, 24, 38, 220), 4.0f * fontScale);
    drawList->AddRect(overlayP0, overlayP1, IM_COL32(0, 180, 216, 120), 4.0f * fontScale);

    const char* modeStr = (m_Functions.GetViewMode() == Functions::EditorViewMode::Mode2D) ? "2D Workspace" : "3D Workspace";
    std::string overlayText = std::string(modeStr) + " | Zoom: " + std::to_string(static_cast<int>(m_ViewportZoom * 100)) + "%";
    drawList->AddText(ImVec2(overlayP0.x + 8.0f * fontScale, overlayP0.y + 4.0f * fontScale), IM_COL32(220, 240, 255, 240), overlayText.c_str());

    ImGui::EndChild();
    ImGui::PopStyleVar();
}

void EditorView::RenderInspector(float width, float height, float fontScale) {
    ImGui::BeginChild("InspectorPanel", ImVec2(width, height), true);

    ImGui::TextColored(ImVec4(0.00f, 0.706f, 0.847f, 1.0f), "INSPETOR DE PROPRIEDADES");
    ImGui::Separator();

    auto selected = m_Functions.GetSelectedNode();
    if (selected) {
        // Node Header & Renaming
        char nameBuf[128];
        std::strncpy(nameBuf, selected->name.c_str(), sizeof(nameBuf) - 1);
        nameBuf[sizeof(nameBuf) - 1] = '\0';

        ImGui::Text("Nome:");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputText("##NodeNameInput", nameBuf, sizeof(nameBuf))) {
            selected->name = nameBuf;
        }

        ImGui::TextDisabled("Tipo de Nó: %s", selected->type.c_str());
        ImGui::TextDisabled("ID Interno: %u", selected->id);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Section: Transform
        if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
            // Position
            ImGui::Text("Posição");
            ImGui::SameLine(width - 50.0f * fontScale);
            if (ImGui::SmallButton("Reset##Pos")) {
                selected->position[0] = selected->position[1] = selected->position[2] = 0.0f;
            }
            ImGui::DragFloat3("##Pos", selected->position, 0.5f);

            // Rotation
            ImGui::Text("Rotação");
            ImGui::SameLine(width - 50.0f * fontScale);
            if (ImGui::SmallButton("Reset##Rot")) {
                selected->rotation[0] = selected->rotation[1] = selected->rotation[2] = 0.0f;
            }
            ImGui::DragFloat3("##Rot", selected->rotation, 1.0f, -360.0f, 360.0f);

            // Scale
            ImGui::Text("Escala");
            ImGui::SameLine(width - 50.0f * fontScale);
            if (ImGui::SmallButton("Reset##Scl")) {
                selected->scale[0] = selected->scale[1] = selected->scale[2] = 1.0f;
            }
            ImGui::DragFloat3("##Scl", selected->scale, 0.05f, 0.001f, 100.0f);
        }

        ImGui::Spacing();

        // Section: Properties
        if (ImGui::CollapsingHeader("Propriedades", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Visível", &selected->visible);
            ImGui::ColorEdit4("Modulação / Cor", selected->color);
            ImGui::Checkbox("Ativar Colisão (Collider)", &selected->hasCollision);
            ImGui::Checkbox("Corpo Rígido (RigidBody)", &selected->isRigidBody);
        }
    } else {
        ImGui::Spacing();
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.85f, 1.0f), "Nenhum nó selecionado na Hierarquia.");
        ImGui::Spacing();
        ImGui::TextDisabled("Clique em um nó na lista à esquerda para visualizar e editar suas propriedades aqui.");
    }

    ImGui::EndChild();
}

void EditorView::RenderBottomPanel(float width, float height, float fontScale) {
    ImGui::BeginChild("BottomBrowserConsolePanel", ImVec2(width, height), true);

    if (ImGui::BeginTabBar("BottomTabBar")) {
        // Tab: Arquivos do Projeto (Assets Browser)
        if (ImGui::BeginTabItem("Arquivos do Projeto")) {
            const char* assetCategories[] = {
                "Assets/3D", "Assets/Images", "Assets/Videos",
                "Assets/Audio", "Assets/Fonts", "Scenes"
            };

            float tabBtnW = 100.0f * fontScale;
            float tabBtnH = 24.0f * fontScale;

            for (int i = 0; i < 6; ++i) {
                bool isActive = (m_ActiveAssetCategory == i);
                if (isActive) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.00f, 0.467f, 0.714f, 1.0f));
                }
                if (ImGui::Button(assetCategories[i], ImVec2(tabBtnW, tabBtnH))) {
                    m_ActiveAssetCategory = i;
                }
                if (isActive) {
                    ImGui::PopStyleColor();
                }
                if (i < 5) ImGui::SameLine();
            }

            ImGui::Separator();

            // List files in the selected folder
            std::string subfolder = assetCategories[m_ActiveAssetCategory];
            auto files = m_Functions.GetAssetFiles(subfolder);

            if (files.empty()) {
                ImGui::TextDisabled("Pasta vazia: %s/", subfolder.c_str());
            } else {
                for (const auto& file : files) {
                    ImGui::Button(file.c_str(), ImVec2(120.0f * fontScale, 28.0f * fontScale));
                    ImGui::SameLine();
                }
                ImGui::NewLine();
            }

            ImGui::EndTabItem();
        }

        // Tab: Console
        if (ImGui::BeginTabItem("Console")) {
            if (ImGui::SmallButton("Limpar Console")) {
                m_Functions.ClearLogs();
            }
            ImGui::SameLine();
            ImGui::TextDisabled("(%zu mensagens de log)", m_Functions.GetLogs().size());
            ImGui::Separator();

            ImGui::BeginChild("ConsoleScroll", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);
            for (const auto& log : m_Functions.GetLogs()) {
                if (log.rfind("[ERROR]", 0) == 0) {
                    ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", log.c_str());
                } else if (log.rfind("[WARN]", 0) == 0) {
                    ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.25f, 1.0f), "%s", log.c_str());
                } else if (log.rfind("[PLAY]", 0) == 0) {
                    ImGui::TextColored(ImVec4(0.2f, 0.9f, 0.4f, 1.0f), "%s", log.c_str());
                } else {
                    ImGui::TextColored(ImVec4(0.85f, 0.90f, 0.95f, 1.0f), "%s", log.c_str());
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

    ImGui::TextColored(ImVec4(0.00f, 0.85f, 0.95f, 1.0f), "MINI ASSISTENTE");
    ImGui::Separator();

    // Quick Command Buttons
    if (ImGui::SmallButton("+ Gravidade")) {
        auto sel = m_Functions.GetSelectedNode();
        if (sel) {
            sel->isRigidBody = true;
            m_Functions.AddLog("[ASSISTENTE] RigidBody e Gravidade ativados no nó " + sel->name);
        } else {
            m_AssistantHistory.push_back("Assistente: Selecione um nó na hierarquia primeiro para aplicar gravidade.");
        }
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("+ Câmera 2D")) {
        m_Functions.AddNode(m_Functions.GetRootNode(), "Camera2D", "Camera2D");
    }

    ImGui::Spacing();

    // Conversation History
    float historyH = height - 90.0f * fontScale;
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

    // Input prompt
    ImGui::SetNextItemWidth(width - 50.0f * fontScale);
    bool enter = ImGui::InputText("##AssistInput", m_AssistantInput, sizeof(m_AssistantInput), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button(">", ImVec2(30.0f * fontScale, ImGui::GetFrameHeight())) || enter) {
        if (std::strlen(m_AssistantInput) > 0) {
            std::string userPrompt = m_AssistantInput;
            m_AssistantHistory.push_back("Você: " + userPrompt);

            std::string promptLower = userPrompt;
            std::transform(promptLower.begin(), promptLower.end(), promptLower.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });

            if (promptLower.find("gravidade") != std::string::npos || promptLower.find("fisica") != std::string::npos) {
                auto sel = m_Functions.GetSelectedNode();
                if (sel) {
                    sel->isRigidBody = true;
                    m_AssistantHistory.push_back("Assistente: Configurei o componente RigidBody para o nó '" + sel->name + "'!");
                } else {
                    m_AssistantHistory.push_back("Assistente: Para aplicar física, selecione um nó na Hierarquia.");
                }
            } else if (promptLower.find("camera") != std::string::npos) {
                m_Functions.AddNode(m_Functions.GetRootNode(), "MainCamera", "Camera2D");
                m_AssistantHistory.push_back("Assistente: Adicionei um nó Camera2D à cena!");
            } else {
                m_AssistantHistory.push_back("Assistente: Entendi! Posso ajudar a criar nós ('camera', 'sprite') ou configurar física ('gravidade').");
            }

            m_AssistantInput[0] = '\0';
        }
    }

    ImGui::EndChild();
}

} // namespace Sharp::Interface
