#include "Interface/Editor/EditorView.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <sstream>

namespace Sharp::Interface {

namespace {
    const char* kNodeTypes[] = {
        "Node2D",
        "Sprite2D",
        "Camera2D",
        "Node3D",
        "MeshInstance3D",
        "Camera3D",
        "Light3D"
    };
    constexpr int kNodeTypeCount = sizeof(kNodeTypes) / sizeof(kNodeTypes[0]);

    const char* kAssetFolders[] = {
        "3D",
        "Images",
        "Videos",
        "Audio",
        "Fonts",
        "Scenes",
        "Scripts"
    };
    constexpr int kAssetFolderCount = sizeof(kAssetFolders) / sizeof(kAssetFolders[0]);
}

EditorView::EditorView() {
    AddLog("[INFO] Sharp Engine Editor inicializado.");
    m_AssistantHistory.push_back({"", "Olá! Sou o Mini Assistente da Sharp Engine. Como posso ajudar com sua cena, nós ou componentes?"});
}

bool EditorView::OpenProject(const std::string& projectPath) {
    bool ok = m_Functions.LoadProject(projectPath);
    if (ok) {
        m_ShouldReturnToHub = false;
        AddLog("[INFO] Projeto carregado: " + m_Functions.GetCurrentProject().name);
        AddLog("[INFO] Renderizador 2D/3D pronto.");
        AddLog("[INFO] Pasta de assets indexada.");
    } else {
        AddLog("[ERRO] Falha ao carregar projeto: " + projectPath);
    }
    return ok;
}

void EditorView::CloseProject() {
    m_Functions.CloseProject();
    m_ShouldReturnToHub = false;
    AddLog("[INFO] Projeto fechado.");
}

void EditorView::AddLog(const std::string& message) {
    m_Logs.push_back(message);
    if (m_Logs.size() > 200) {
        m_Logs.erase(m_Logs.begin(), m_Logs.begin() + 50);
    }
}

void EditorView::ClearLogs() {
    m_Logs.clear();
}

void EditorView::Update(float /*deltaTime*/) {
    // Logic updates for play state, simulation or animations if needed
}

void EditorView::UpdateAndRender() {
    ImGuiIO& io = ImGui::GetIO();
    UpdateAndRender(io.DeltaTime > 0.0f ? io.DeltaTime : (1.0f / 60.0f));
}

void EditorView::UpdateAndRender(float deltaTime) {
    Update(deltaTime);

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);

    ImGuiWindowFlags rootWindowFlags = ImGuiWindowFlags_MenuBar |
                                       ImGuiWindowFlags_NoDecoration |
                                       ImGuiWindowFlags_NoMove |
                                       ImGuiWindowFlags_NoResize |
                                       ImGuiWindowFlags_NoSavedSettings |
                                       ImGuiWindowFlags_NoBringToFrontOnFocus;

    // Dark industrial graphite identity (#0d1117 / #161b22) with neon cyan highlights (#00b4d8 / #0077b6)
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.051f, 0.067f, 0.090f, 1.0f)); // #0d1117
    ImGui::PushStyleColor(ImGuiCol_MenuBarBg, ImVec4(0.086f, 0.106f, 0.133f, 1.0f)); // #161b22
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.94f, 0.96f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.19f, 0.23f, 0.30f, 0.65f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.14f, 0.20f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.0f, 0.467f, 0.714f, 0.85f)); // #0077b6
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.0f, 0.706f, 0.847f, 1.0f)); // #00b4d8
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.12f, 0.18f, 0.26f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.0f, 0.467f, 0.714f, 0.70f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.0f, 0.706f, 0.847f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.07f, 0.09f, 0.13f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.12f, 0.17f, 0.24f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.15f, 0.22f, 0.32f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Tab, ImVec4(0.086f, 0.106f, 0.133f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TabHovered, ImVec4(0.0f, 0.467f, 0.714f, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_TabActive, ImVec4(0.0f, 0.706f, 0.847f, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_TabUnfocused, ImVec4(0.06f, 0.08f, 0.11f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TabUnfocusedActive, ImVec4(0.10f, 0.15f, 0.22f, 1.0f));

    float scale = (io.FontGlobalScale > 0.0f) ? io.FontGlobalScale : 1.0f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.0f * scale, 4.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f * scale, 4.0f * scale));

    ImGui::Begin("Sharp Engine Editor", nullptr, rootWindowFlags);

    // 1. Barra de Menus Superior
    RenderTopMenuBar();

    // 2. Toolbar Superior
    float totalW = ImGui::GetContentRegionAvail().x;
    RenderToolbar(totalW, scale);

    // Dynamic layout calculations
    float totalAvailH = ImGui::GetContentRegionAvail().y;
    bool isCompactScreen = (totalW / scale < 800.0f);

    float bottomPanelH = std::clamp(totalAvailH * 0.28f, 90.0f * scale, 220.0f * scale);
    float middleH = totalAvailH - bottomPanelH - (4.0f * scale);
    if (middleH < 120.0f * scale) middleH = 120.0f * scale;

    float hierarchyW = isCompactScreen ? totalW * 0.26f : std::clamp(totalW * 0.20f, 160.0f * scale, 240.0f * scale);
    float inspectorW = isCompactScreen ? totalW * 0.28f : std::clamp(totalW * 0.24f, 190.0f * scale, 280.0f * scale);
    float assistantW = m_ShowMiniAssistant ? (isCompactScreen ? 0.0f : std::clamp(totalW * 0.16f, 140.0f * scale, 200.0f * scale)) : 0.0f;
    float viewportW = totalW - hierarchyW - inspectorW - (assistantW > 0.0f ? assistantW + 4.0f * scale : 0.0f) - (8.0f * scale);
    if (viewportW < 140.0f * scale) viewportW = 140.0f * scale;

    // 3. Middle Area (Hierarchy | Viewport | Inspector | [MiniAssistant])
    RenderSceneHierarchy(hierarchyW, middleH, scale);
    ImGui::SameLine();
    RenderViewport(viewportW, middleH, scale);
    ImGui::SameLine();
    RenderInspector(inspectorW, middleH, scale);

    if (m_ShowMiniAssistant && assistantW > 0.0f) {
        ImGui::SameLine();
        RenderMiniAssistant(assistantW, middleH, scale);
    }

    // 4. Bottom Area (Asset Browser & Console)
    RenderBottomPanel(totalW, bottomPanelH, scale);

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(18);
}

void EditorView::RenderTopMenuBar() {
    if (ImGui::BeginMenuBar()) {
        if (ImGui::BeginMenu("Arquivo")) {
            if (ImGui::MenuItem("Salvar Cena", "Ctrl+S")) {
                m_Functions.SaveProject();
                AddLog("[INFO] Cena salva com sucesso.");
            }
            if (ImGui::MenuItem("Novo Projeto")) {
                m_ShouldReturnToHub = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Sair")) {
                m_ShouldReturnToHub = true;
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Editar")) {
            if (ImGui::MenuItem("Desfazer", "Ctrl+Z")) {
                AddLog("[INFO] Desfazer acionado.");
            }
            if (ImGui::MenuItem("Refazer", "Ctrl+Y")) {
                AddLog("[INFO] Refazer acionado.");
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Projeto")) {
            if (ImGui::MenuItem("Configurações do Projeto")) {
                AddLog("[INFO] Abrindo configurações do projeto...");
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Voltar ao Hub de Projetos")) {
                m_ShouldReturnToHub = true;
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Cena")) {
            if (ImGui::MenuItem("Nova Cena")) {
                m_Functions.LoadProject(m_Functions.GetProjectPath());
                AddLog("[INFO] Nova cena criada.");
            }
            if (ImGui::MenuItem("Adicionar Nó")) {
                m_ShowAddNodePopup = true;
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Ajuda")) {
            if (ImGui::MenuItem("Sobre a Sharp Engine")) {
                AddLog("[INFO] Sharp Engine v0.1.0-alpha - Simplicidade, Velocidade e Precisão.");
            }
            if (ImGui::MenuItem("Documentação")) {
                AddLog("[INFO] Consulte https://github.com para documentação oficial.");
            }
            ImGui::EndMenu();
        }

        ImGui::EndMenuBar();
    }
}

void EditorView::RenderToolbar(float /*windowWidth*/, float scale) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 screenPos = ImGui::GetCursorScreenPos();
    float toolbarH = std::max(36.0f * scale, ImGui::GetFrameHeight() * 1.35f);
    float availW = ImGui::GetContentRegionAvail().x;
    ImVec2 toolbarEnd(screenPos.x + availW, screenPos.y + toolbarH);

    dl->AddRectFilled(screenPos, toolbarEnd, IM_COL32(22, 27, 34, 255), 4.0f * scale);
    dl->AddRect(screenPos, toolbarEnd, IM_COL32(48, 54, 61, 200), 4.0f * scale, 0, 1.0f);

    float contentY = screenPos.y + (toolbarH - ImGui::GetFrameHeight()) * 0.5f;
    ImGui::SetCursorScreenPos(ImVec2(screenPos.x + 8.0f * scale, contentY));

    // Mode toggles: [ 2D ] / [ 3D ]
    bool is2D = (m_Functions.GetViewMode() == Editor::EditorViewMode::Mode2D);
    if (is2D) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.467f, 0.714f, 1.0f)); // neon blue
    }
    if (ImGui::Button(" 2D ", ImVec2(44.0f * scale, 0))) {
        m_Functions.SetViewMode(Editor::EditorViewMode::Mode2D);
    }
    if (is2D) {
        ImGui::PopStyleColor();
    }

    ImGui::SameLine(0, 4.0f * scale);

    bool is3D = (m_Functions.GetViewMode() == Editor::EditorViewMode::Mode3D);
    if (is3D) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.467f, 0.714f, 1.0f));
    }
    if (ImGui::Button(" 3D ", ImVec2(44.0f * scale, 0))) {
        m_Functions.SetViewMode(Editor::EditorViewMode::Mode3D);
    }
    if (is3D) {
        ImGui::PopStyleColor();
    }

    ImGui::SameLine(0, 16.0f * scale);

    // Playback Controls: [ ▶ Executar ], [ ⏸ Pausar ], [ ⏹ Parar ]
    bool isPlaying = (m_Functions.GetPlayState() == Editor::EditorPlayState::Playing);
    bool isPaused = (m_Functions.GetPlayState() == Editor::EditorPlayState::Paused);

    if (isPlaying) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.55f, 0.34f, 1.0f));
    if (ImGui::Button(" ▶ Executar ", ImVec2(0, 0))) {
        m_Functions.SetPlayState(Editor::EditorPlayState::Playing);
        AddLog("[PLAY] Execução iniciada.");
    }
    if (isPlaying) ImGui::PopStyleColor();

    ImGui::SameLine(0, 4.0f * scale);

    if (isPaused) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.65f, 0.15f, 1.0f));
    if (ImGui::Button(" ⏸ Pausar ", ImVec2(0, 0))) {
        if (m_Functions.GetPlayState() == Editor::EditorPlayState::Playing) {
            m_Functions.SetPlayState(Editor::EditorPlayState::Paused);
            AddLog("[PLAY] Execução pausada.");
        } else if (m_Functions.GetPlayState() == Editor::EditorPlayState::Paused) {
            m_Functions.SetPlayState(Editor::EditorPlayState::Playing);
            AddLog("[PLAY] Execução retomada.");
        }
    }
    if (isPaused) ImGui::PopStyleColor();

    ImGui::SameLine(0, 4.0f * scale);

    if (ImGui::Button(" ⏹ Parar ", ImVec2(0, 0))) {
        m_Functions.SetPlayState(Editor::EditorPlayState::Stopped);
        AddLog("[PLAY] Execução parada.");
    }

    ImGui::SameLine(0, 12.0f * scale);

    // Assistant toggle button
    const char* assistText = m_ShowMiniAssistant ? "Assistente: ON" : "Assistente: OFF";
    if (ImGui::Button(assistText)) {
        m_ShowMiniAssistant = !m_ShowMiniAssistant;
    }

    // Right-aligned engine info & project name + FPS counter
    ImGuiIO& io = ImGui::GetIO();
    float fps = io.Framerate > 0.0f ? io.Framerate : 60.0f;
    std::string projName = m_Functions.GetCurrentProject().name.empty() ? "Projeto" : m_Functions.GetCurrentProject().name;
    std::ostringstream rightInfo;
    rightInfo << projName << " | FPS: " << std::fixed << std::setprecision(1) << fps;
    std::string rightStr = rightInfo.str();

    float textW = ImGui::CalcTextSize(rightStr.c_str()).x;
    float rightX = toolbarEnd.x - textW - 12.0f * scale;
    if (rightX > ImGui::GetCursorPosX() + 10.0f * scale) {
        ImGui::SameLine(rightX - screenPos.x);
        ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "%s", rightStr.c_str());
    }

    ImGui::SetCursorScreenPos(ImVec2(screenPos.x, toolbarEnd.y + 4.0f * scale));
}

void EditorView::RenderSceneHierarchy(float width, float height, float scale) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.086f, 0.106f, 0.133f, 0.85f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f * scale, 6.0f * scale));

    ImGui::BeginChild("SceneHierarchyPanel", ImVec2(width, height), true);

    // Header with title and [+ Nó]
    ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "Cena / Hierarquia");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 48.0f * scale);
    if (ImGui::Button("+ Nó", ImVec2(48.0f * scale, 0))) {
        m_ShowAddNodePopup = true;
    }

    ImGui::Separator();
    ImGui::Spacing();

    // Node Tree
    auto root = m_Functions.GetRootNode();
    if (root) {
        RenderSceneHierarchyNode(root, scale);
    } else {
        ImGui::TextDisabled("Nenhuma cena carregada.");
    }

    // Modal / Popup to add node
    if (m_ShowAddNodePopup) {
        ImGui::OpenPopup("Adicionar Nó na Cena");
    }

    if (ImGui::BeginPopupModal("Adicionar Nó na Cena", &m_ShowAddNodePopup, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "Novo Nó de Cena");
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::Text("Nome:");
        ImGui::InputText("##NodeName", m_NewNodeName, sizeof(m_NewNodeName));

        ImGui::Spacing();
        ImGui::Text("Tipo de Nó:");
        if (ImGui::Combo("##NodeType", &m_SelectedNodeTypeIndex, kNodeTypes, kNodeTypeCount)) {
            // Updated type selection
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Criar Nó", ImVec2(100.0f * scale, 0))) {
            auto sel = m_Functions.GetSelectedNode();
            auto parent = sel ? sel : m_Functions.GetRootNode();
            std::string typeStr = kNodeTypes[m_SelectedNodeTypeIndex];
            std::string nameStr = std::strlen(m_NewNodeName) > 0 ? m_NewNodeName : typeStr;
            m_Functions.AddNode(parent, nameStr, typeStr);
            AddLog("[INFO] Nó adicionado: " + nameStr + " (" + typeStr + ")");
            m_ShowAddNodePopup = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(100.0f * scale, 0))) {
            m_ShowAddNodePopup = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void EditorView::RenderSceneHierarchyNode(const std::shared_ptr<Editor::SceneNode>& node, float scale) {
    if (!node) return;

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick;
    if (node->children.empty()) {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }
    if (m_Functions.GetSelectedNodeId() == node->id) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }

    std::string label = node->name + " (" + node->type + ")##Node_" + std::to_string(node->id);
    bool nodeOpen = ImGui::TreeNodeEx((void*)(intptr_t)node->id, flags, "%s", label.c_str());

    if (ImGui::IsItemClicked()) {
        m_Functions.SelectNode(node->id);
    }

    // Context menu for node
    if (ImGui::BeginPopupContextItem()) {
        if (ImGui::MenuItem("Adicionar Filho")) {
            m_Functions.SelectNode(node->id);
            m_ShowAddNodePopup = true;
        }
        if (node->id != 1) { // Cannot delete root
            if (ImGui::MenuItem("Remover Nó")) {
                m_Functions.RemoveNode(node->id);
                AddLog("[INFO] Nó removido: " + node->name);
            }
        }
        ImGui::EndPopup();
    }

    if (nodeOpen) {
        for (const auto& child : node->children) {
            RenderSceneHierarchyNode(child, scale);
        }
        ImGui::TreePop();
    }
}

void EditorView::RenderViewport(float width, float height, float scale) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.04f, 0.05f, 0.07f, 1.0f)); // Viewport dark canvas
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));

    ImGui::BeginChild("ViewportPanel", ImVec2(width, height), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImVec2 p1(p0.x + width, p0.y + height);
    ImVec2 center(p0.x + width * 0.5f + m_ViewportPanX, p0.y + height * 0.5f + m_ViewportPanY);

    // Procedural Grid background
    const float gridSize = 32.0f * m_ViewportZoom * scale;
    if (gridSize > 6.0f) {
        float startX = std::fmod(center.x - p0.x, gridSize);
        if (startX < 0) startX += gridSize;
        for (float x = p0.x + startX; x < p1.x; x += gridSize) {
            dl->AddLine(ImVec2(x, p0.y), ImVec2(x, p1.y), IM_COL32(35, 42, 54, 80), 1.0f);
        }
        float startY = std::fmod(center.y - p0.y, gridSize);
        if (startY < 0) startY += gridSize;
        for (float y = p0.y + startY; y < p1.y; y += gridSize) {
            dl->AddLine(ImVec2(p0.x, y), ImVec2(p1.x, y), IM_COL32(35, 42, 54, 80), 1.0f);
        }
    }

    // Axes
    // X Axis (Red)
    dl->AddLine(ImVec2(p0.x, center.y), ImVec2(p1.x, center.y), IM_COL32(235, 87, 87, 180), 1.5f);
    // Y Axis (Green)
    dl->AddLine(ImVec2(center.x, p0.y), ImVec2(center.x, p1.y), IM_COL32(39, 174, 96, 180), 1.5f);

    // If 3D mode, draw subtle Z perspective axis (Blue)
    if (m_Functions.GetViewMode() == Editor::EditorViewMode::Mode3D) {
        dl->AddLine(ImVec2(center.x - 120.0f * scale, center.y + 70.0f * scale),
                    ImVec2(center.x + 120.0f * scale, center.y - 70.0f * scale),
                    IM_COL32(47, 128, 237, 180), 1.5f);
    }

    // Resolution indicator boundary (Simulated Game Window aspect 16:9)
    float gameAspectW = 320.0f * m_ViewportZoom * scale;
    float gameAspectH = 180.0f * m_ViewportZoom * scale;
    ImVec2 gameMin(center.x - gameAspectW * 0.5f, center.y - gameAspectH * 0.5f);
    ImVec2 gameMax(center.x + gameAspectW * 0.5f, center.y + gameAspectH * 0.5f);
    dl->AddRect(gameMin, gameMax, IM_COL32(0, 180, 216, 160), 0.0f, 0, 1.2f);
    dl->AddText(ImVec2(gameMin.x + 4.0f, gameMin.y + 4.0f), IM_COL32(0, 180, 216, 140), "Câmera / Resolução Alvo");

    // Viewport Overlay at top left
    ImVec2 overlayPos(p0.x + 10.0f * scale, p0.y + 10.0f * scale);
    const char* modeText = (m_Functions.GetViewMode() == Editor::EditorViewMode::Mode2D) ? "2D Workspace" : "3D Workspace";
    dl->AddRectFilled(overlayPos, ImVec2(overlayPos.x + 140.0f * scale, overlayPos.y + 24.0f * scale), IM_COL32(13, 17, 23, 200), 4.0f * scale);
    dl->AddText(ImVec2(overlayPos.x + 8.0f * scale, overlayPos.y + 4.0f * scale), IM_COL32(0, 180, 216, 255), modeText);

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void EditorView::RenderInspector(float width, float height, float scale) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.086f, 0.106f, 0.133f, 0.85f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale, 8.0f * scale));

    ImGui::BeginChild("InspectorPanel", ImVec2(width, height), true);

    auto selected = m_Functions.GetSelectedNode();

    if (!selected) {
        ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "Inspetor de Propriedades");
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::Spacing();
        ImGui::TextDisabled("Nenhum nó selecionado na Hierarquia.");
        ImGui::Spacing();
        ImGui::TextWrapped("Selecione um nó na árvore de cena à esquerda para visualizar e editar suas propriedades.");
    } else {
        // Node Header & Renaming
        ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "%s", selected->type.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("#%u", selected->id);
        ImGui::Separator();
        ImGui::Spacing();

        char nameBuffer[128];
        std::strncpy(nameBuffer, selected->name.c_str(), sizeof(nameBuffer) - 1);
        nameBuffer[sizeof(nameBuffer) - 1] = '\0';
        ImGui::Text("Nome:");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputText("##NodeInspectorName", nameBuffer, sizeof(nameBuffer))) {
            selected->name = nameBuffer;
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.24f, 0.80f, 1.0f, 1.0f), "Transform");

        // Position
        float pos[3] = {selected->position.x, selected->position.y, selected->position.z};
        ImGui::Text("Posição:");
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 28.0f * scale);
        if (ImGui::DragFloat3("##Position", pos, 0.1f)) {
            selected->position.x = pos[0];
            selected->position.y = pos[1];
            selected->position.z = pos[2];
        }
        ImGui::SameLine();
        if (ImGui::Button("R##ResetPos", ImVec2(24.0f * scale, 0))) {
            selected->position = Math::Vector3(0.0f, 0.0f, 0.0f);
        }

        // Rotation
        float rot[3] = {selected->rotation.x, selected->rotation.y, selected->rotation.z};
        ImGui::Text("Rotação:");
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 28.0f * scale);
        if (ImGui::DragFloat3("##Rotation", rot, 0.5f)) {
            selected->rotation.x = rot[0];
            selected->rotation.y = rot[1];
            selected->rotation.z = rot[2];
        }
        ImGui::SameLine();
        if (ImGui::Button("R##ResetRot", ImVec2(24.0f * scale, 0))) {
            selected->rotation = Math::Vector3(0.0f, 0.0f, 0.0f);
        }

        // Scale
        float sc[3] = {selected->scale.x, selected->scale.y, selected->scale.z};
        ImGui::Text("Escala:");
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 28.0f * scale);
        if (ImGui::DragFloat3("##Scale", sc, 0.05f)) {
            selected->scale.x = sc[0];
            selected->scale.y = sc[1];
            selected->scale.z = sc[2];
        }
        ImGui::SameLine();
        if (ImGui::Button("R##ResetScale", ImVec2(24.0f * scale, 0))) {
            selected->scale = Math::Vector3(1.0f, 1.0f, 1.0f);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.24f, 0.80f, 1.0f, 1.0f), "Propriedades");

        ImGui::Checkbox("Visível", &selected->visible);
        ImGui::ColorEdit4("Modulação/Cor", selected->color);

        ImGui::Spacing();
        ImGui::TextDisabled("Física / Colisão:");
        ImGui::Checkbox("Ativar Colisão (Collider)", &selected->hasCollision);
        ImGui::Checkbox("Corpo Rígido (RigidBody)", &selected->isRigidBody);
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void EditorView::RenderBottomPanel(float width, float height, float scale) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.086f, 0.106f, 0.133f, 0.85f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f * scale, 6.0f * scale));

    ImGui::BeginChild("BottomPanel", ImVec2(width, height), true);

    if (ImGui::BeginTabBar("BottomPanelTabBar")) {
        if (ImGui::BeginTabItem("Arquivos do Projeto")) {
            m_BottomPanelTab = 0;

            // Folder quick bar: [3D] [Images] [Videos] [Audio] [Fonts] [Scenes] [Scripts]
            for (int i = 0; i < kAssetFolderCount; ++i) {
                if (i > 0) ImGui::SameLine();
                bool isSelected = (m_AssetSubfolderIndex == i);
                if (isSelected) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.467f, 0.714f, 1.0f));
                if (ImGui::Button(kAssetFolders[i])) {
                    m_AssetSubfolderIndex = i;
                }
                if (isSelected) ImGui::PopStyleColor();
            }

            ImGui::Separator();
            ImGui::Spacing();

            // List files in selected subfolder
            std::string folderName = kAssetFolders[m_AssetSubfolderIndex];
            std::vector<std::string> files;
            if (folderName == "Scenes") {
                files = m_Functions.GetScenes();
            } else if (folderName == "Scripts") {
                files = m_Functions.GetScripts();
            } else {
                files = m_Functions.GetAssetFiles(folderName);
            }

            if (files.empty()) {
                ImGui::TextDisabled("Pasta vazia: Assets/%s/", folderName.c_str());
            } else {
                for (const auto& file : files) {
                    ImGui::BulletText("%s", file.c_str());
                }
            }

            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Console")) {
            m_BottomPanelTab = 1;

            if (ImGui::Button("Limpar Console")) {
                ClearLogs();
            }
            ImGui::Separator();

            for (const auto& msg : m_Logs) {
                if (msg.find("[ERRO]") != std::string::npos) {
                    ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", msg.c_str());
                } else if (msg.find("[PLAY]") != std::string::npos) {
                    ImGui::TextColored(ImVec4(0.35f, 0.85f, 0.50f, 1.0f), "%s", msg.c_str());
                } else {
                    ImGui::TextDisabled("%s", msg.c_str());
                }
            }
            if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
                ImGui::SetScrollHereY(1.0f);
            }

            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void EditorView::RenderMiniAssistant(float width, float height, float scale) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.086f, 0.106f, 0.133f, 0.85f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f * scale, 6.0f * scale));

    ImGui::BeginChild("MiniAssistantPanel", ImVec2(width, height), true);

    ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "Mini Assistente");
    ImGui::Separator();
    ImGui::Spacing();

    // Assistant conversation scroll area
    float inputH = ImGui::GetFrameHeight() * 1.5f + 8.0f * scale;
    float convH = ImGui::GetContentRegionAvail().y - inputH;
    if (convH < 60.0f * scale) convH = 60.0f * scale;

    ImGui::BeginChild("AssistantConversation", ImVec2(0, convH), false);
    for (const auto& item : m_AssistantHistory) {
        if (!item.first.empty()) {
            ImGui::TextColored(ImVec4(0.38f, 0.85f, 0.55f, 1.0f), "Você: %s", item.first.c_str());
        }
        if (!item.second.empty()) {
            ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "Assistente:");
            ImGui::TextWrapped("%s", item.second.c_str());
            ImGui::Spacing();
        }
    }
    ImGui::EndChild();

    ImGui::Separator();

    // Input prompt
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 42.0f * scale);
    bool enterPressed = ImGui::InputTextWithHint("##AssistPrompt", "Pergunte algo...", m_AssistantInput, sizeof(m_AssistantInput), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    bool sendClicked = ImGui::Button(">", ImVec2(36.0f * scale, 0));

    if ((enterPressed || sendClicked) && std::strlen(m_AssistantInput) > 0) {
        std::string query = m_AssistantInput;
        std::string response = "Para configurar gravidade e colisões, selecione o nó e ative 'Corpo Rígido' e 'Collider' no painel Inspetor.";
        if (query.find("no") != std::string::npos || query.find("nó") != std::string::npos) {
            response = "Você pode clicar no botão [+ Nó] na Hierarquia para adicionar Node2D, Sprite2D, Node3D ou Camera.";
        } else if (query.find("3d") != std::string::npos || query.find("3D") != std::string::npos) {
            response = "Alterne o Viewport clicando no botão [ 3D ] na Toolbar superior para editar cenas tridimensionais.";
        }
        m_AssistantHistory.push_back({query, response});
        m_AssistantInput[0] = '\0';
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

} // namespace Sharp::Interface
