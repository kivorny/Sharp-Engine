#include "Interface/Editor/EditorView.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include <cmath>
#include <algorithm>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <functional>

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

    // 1. Botão na extrema esquerda [ ← Voltar ao Hub ] que chama CloseProject()
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.22f, 0.32f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.32f, 0.46f, 1.0f));
    if (ImGui::Button("← Voltar ao Hub", ImVec2(120.0f * fontScale, btnH))) {
        CloseProject();
    }
    ImGui::PopStyleColor(2);

    ImGui::SameLine();

    // 2. Botão [ 💾 Salvar ] que chama m_Functions.SaveProject()
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.45f, 0.30f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.60f, 0.40f, 1.0f));
    if (ImGui::Button("💾 Salvar", ImVec2(76.0f * fontScale, btnH))) {
        m_Functions.SaveProject();
    }
    ImGui::PopStyleColor(2);

    ImGui::SameLine(0, 12.0f * fontScale);

    // 3. Alternador de modo [ 2D ] e [ 3D ] com destaque ciano neon
    bool is2D = (m_Functions.GetViewMode() == Functions::EditorViewMode::Mode2D);
    bool is3D = (m_Functions.GetViewMode() == Functions::EditorViewMode::Mode3D);

    if (is2D) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.00f, 0.706f, 0.847f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.02f, 0.05f, 0.10f, 1.0f));
    }
    if (ImGui::Button("[ 2D ]", ImVec2(btnW, btnH))) {
        m_Functions.SetViewMode(Functions::EditorViewMode::Mode2D);
    }
    if (is2D) {
        ImGui::PopStyleColor(2);
    }

    ImGui::SameLine();

    if (is3D) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.00f, 0.706f, 0.847f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.02f, 0.05f, 0.10f, 1.0f));
    }
    if (ImGui::Button("[ 3D ]", ImVec2(btnW, btnH))) {
        m_Functions.SetViewMode(Functions::EditorViewMode::Mode3D);
    }
    if (is3D) {
        ImGui::PopStyleColor(2);
    }

    ImGui::SameLine(0, 12.0f * fontScale);

    // 4. Controles de Execução: [ ▶ Executar ], [ ⏸ Pausar ], [ ⏹ Parar ]
    auto playState = m_Functions.GetPlayState();

    if (playState == Functions::EditorPlayState::Playing) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.58f, 0.28f, 1.0f));
    }
    if (ImGui::Button("▶ Executar", ImVec2(84.0f * fontScale, btnH))) {
        m_Functions.SetPlayState(Functions::EditorPlayState::Playing);
    }
    if (playState == Functions::EditorPlayState::Playing) {
        ImGui::PopStyleColor();
    }

    ImGui::SameLine();

    if (playState == Functions::EditorPlayState::Paused) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.55f, 0.10f, 1.0f));
    }
    if (ImGui::Button("⏸ Pausar", ImVec2(76.0f * fontScale, btnH))) {
        m_Functions.SetPlayState(Functions::EditorPlayState::Paused);
    }
    if (playState == Functions::EditorPlayState::Paused) {
        ImGui::PopStyleColor();
    }

    ImGui::SameLine();

    if (ImGui::Button("⏹ Parar", ImVec2(68.0f * fontScale, btnH))) {
        m_Functions.SetPlayState(Functions::EditorPlayState::Stopped);
    }

    ImGui::SameLine(0, 12.0f * fontScale);

    // 5. Navegação no Viewport: botões [ - ], [ + ] e [ ⟲ Reset ] para Zoom e Pan
    if (ImGui::Button("-##ZoomOut", ImVec2(28.0f * fontScale, btnH))) {
        m_ViewportZoom = std::max(0.2f, m_ViewportZoom - 0.15f);
    }
    ImGui::SameLine();
    if (ImGui::Button("+##ZoomIn", ImVec2(28.0f * fontScale, btnH))) {
        m_ViewportZoom = std::min(4.0f, m_ViewportZoom + 0.15f);
    }
    ImGui::SameLine();
    if (ImGui::Button("⟲ Reset", ImVec2(62.0f * fontScale, btnH))) {
        m_ViewportZoom = 1.0f;
        m_ViewportPan[0] = 0.0f;
        m_ViewportPan[1] = 0.0f;
    }

    ImGui::SameLine(0, 12.0f * fontScale);

    // 6. Alternador [ 🤖 Assistente ] para abrir/fechar o Mini Assistente
    const char* assistLabel = m_ShowMiniAssistant ? "🤖 Assistente [✓]" : "🤖 Assistente [ ]";
    if (ImGui::Button(assistLabel, ImVec2(120.0f * fontScale, btnH))) {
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
    ImGui::SameLine(width - 86.0f * fontScale);
    if (ImGui::Button("+ Novo Nó", ImVec2(78.0f * fontScale, ImGui::GetFrameHeight()))) {
        m_ShowAddNodePopup = true;
    }

    // Busca de nós por texto
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##HierarchySearch", "Buscar nó...", m_HierarchyFilter, sizeof(m_HierarchyFilter));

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

        auto addNodeButton = [&](const char* typeName) {
            if (ImGui::Button(typeName, ImVec2(140.0f * fontScale, 26.0f * fontScale))) {
                auto targetParent = m_Functions.GetSelectedNode() ? m_Functions.GetSelectedNode() : m_Functions.GetRootNode();
                m_Functions.AddNode(targetParent, std::string(typeName) + "_" + std::to_string(std::rand() % 100), typeName);
                m_ShowAddNodePopup = false;
                ImGui::CloseCurrentPopup();
            }
        };

        ImGui::TextColored(ImVec4(0.38f, 0.85f, 0.55f, 1.0f), "2D:");
        addNodeButton("Node2D");
        ImGui::SameLine();
        addNodeButton("Sprite2D");
        addNodeButton("Camera2D");
        ImGui::SameLine();
        addNodeButton("RigidBody2D");

        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.40f, 0.78f, 1.0f, 1.0f), "3D:");
        addNodeButton("Node3D");
        ImGui::SameLine();
        addNodeButton("MeshInstance3D");
        addNodeButton("Camera3D");
        ImGui::SameLine();
        addNodeButton("Light3D");

        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.30f, 1.0f), "UI:");
        addNodeButton("Control");
        ImGui::SameLine();
        addNodeButton("Label");
        addNodeButton("Button");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (ImGui::Button("Cancelar", ImVec2(-1, 28.0f * fontScale))) {
            m_ShowAddNodePopup = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    ImGui::EndChild();
}

namespace {
bool NodeMatchesFilter(const std::shared_ptr<Functions::SceneNode>& node, const std::string& filterLower) {
    if (!node) return false;
    if (filterLower.empty()) return true;

    std::string nameLower = node->name;
    std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (nameLower.find(filterLower) != std::string::npos) return true;

    std::string typeLower = node->type;
    std::transform(typeLower.begin(), typeLower.end(), typeLower.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (typeLower.find(filterLower) != std::string::npos) return true;

    for (const auto& child : node->children) {
        if (NodeMatchesFilter(child, filterLower)) return true;
    }
    return false;
}
} // namespace

void EditorView::RenderHierarchyRecursive(const std::shared_ptr<Functions::SceneNode>& node, float fontScale) {
    if (!node) return;

    std::string filterLower = m_HierarchyFilter;
    std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    if (!filterLower.empty() && !NodeMatchesFilter(node, filterLower)) {
        return;
    }

    ImGui::PushID(static_cast<int>(node->id));

    // Botão de visibilidade
    const char* visIcon = node->visible ? "●" : "○";
    ImVec4 visColor = node->visible ? ImVec4(0.3f, 0.85f, 0.5f, 1.0f) : ImVec4(0.5f, 0.5f, 0.5f, 0.7f);
    ImGui::PushStyleColor(ImGuiCol_Text, visColor);
    if (ImGui::SmallButton(visIcon)) {
        node->visible = !node->visible;
    }
    ImGui::PopStyleColor();

    ImGui::SameLine();

    // Botão de excluir nó não-raiz
    bool isRoot = (node->id == m_Functions.GetRootNode()->id);
    if (!isRoot) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f, 0.35f, 0.35f, 0.8f));
        if (ImGui::SmallButton("×")) {
            m_Functions.RemoveNode(node->id);
            ImGui::PopStyleColor();
            ImGui::PopID();
            return;
        }
        ImGui::PopStyleColor();
        ImGui::SameLine();
    }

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
        if (!isRoot) {
            if (ImGui::MenuItem("Remover Nó")) {
                m_Functions.RemoveNode(node->id);
                ImGui::EndPopup();
                if (isOpen) ImGui::TreePop();
                ImGui::PopID();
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

    ImGui::PopID();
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

    // Interactive Node Drawing
    bool is2DMode = (m_Functions.GetViewMode() == Functions::EditorViewMode::Mode2D);
    uint32_t selectedId = m_Functions.GetSelectedNodeId();
    uint32_t clickedNodeId = 0;
    ImVec2 mousePos = ImGui::GetIO().MousePos;
    bool isMouseClicked = ImGui::IsMouseClicked(0) && ImGui::IsWindowHovered();

    // Pan interaction: middle mouse or dragging on empty area
    if (ImGui::IsWindowHovered()) {
        float wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0.0f) {
            m_ViewportZoom = std::clamp(m_ViewportZoom + wheel * 0.1f, 0.2f, 4.0f);
        }
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Right) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
            ImVec2 delta = ImGui::GetIO().MouseDelta;
            m_ViewportPan[0] += delta.x;
            m_ViewportPan[1] += delta.y;
        }
    }

    auto drawHandles = [&](const ImVec2& minP, const ImVec2& maxP) {
        float hSize = 4.0f * fontScale;
        ImU32 hCol = IM_COL32(0, 240, 255, 255);
        ImU32 hBorder = IM_COL32(10, 20, 30, 255);

        ImVec2 corners[4] = {
            ImVec2(minP.x, minP.y),
            ImVec2(maxP.x, minP.y),
            ImVec2(maxP.x, maxP.y),
            ImVec2(minP.x, maxP.y)
        };
        for (int c = 0; c < 4; ++c) {
            drawList->AddRectFilled(ImVec2(corners[c].x - hSize, corners[c].y - hSize),
                                    ImVec2(corners[c].x + hSize, corners[c].y + hSize), hCol, 1.0f);
            drawList->AddRect(ImVec2(corners[c].x - hSize, corners[c].y - hSize),
                              ImVec2(corners[c].x + hSize, corners[c].y + hSize), hBorder, 1.0f);
        }
    };

    std::function<void(const std::shared_ptr<Functions::SceneNode>&)> renderNodeRecursive;
    renderNodeRecursive = [&](const std::shared_ptr<Functions::SceneNode>& node) {
        if (!node || !node->visible) return;

        bool isSelected = (node->id == selectedId);
        float nx = center.x + node->position[0] * m_ViewportZoom;
        float ny = center.y + node->position[1] * m_ViewportZoom;
        float nz = node->position[2];

        ImU32 nodeColor = IM_COL32(
            static_cast<int>(node->color[0] * 255),
            static_cast<int>(node->color[1] * 255),
            static_cast<int>(node->color[2] * 255),
            static_cast<int>(node->color[3] * 255)
        );

        if (is2DMode) {
            if (node->type == "Node2D" || node->type == "Sprite2D" || node->type == "Control" || node->type == "Label" || node->type == "Button") {
                float halfW = 24.0f * std::abs(node->scale[0]) * m_ViewportZoom;
                float halfH = 24.0f * std::abs(node->scale[1]) * m_ViewportZoom;
                ImVec2 pMin(nx - halfW, ny - halfH);
                ImVec2 pMax(nx + halfW, ny + halfH);

                drawList->AddRectFilled(pMin, pMax, nodeColor, 2.0f);
                drawList->AddRect(pMin, pMax, IM_COL32(200, 220, 255, 180), 2.0f);

                // Floating label
                std::string fLabel = node->name;
                drawList->AddText(ImVec2(pMin.x, pMin.y - 14.0f * fontScale), IM_COL32(220, 230, 245, 220), fLabel.c_str());

                if (node->hasCollision || node->isRigidBody) {
                    // Contorno verde para RigidBody2D / Collider2D
                    drawList->AddRect(ImVec2(pMin.x - 3.0f, pMin.y - 3.0f), ImVec2(pMax.x + 3.0f, pMax.y + 3.0f),
                                      IM_COL32(50, 230, 100, 220), 2.0f, 0, 1.5f);
                }

                if (isSelected) {
                    drawList->AddRect(ImVec2(pMin.x - 2.0f, pMin.y - 2.0f), ImVec2(pMax.x + 2.0f, pMax.y + 2.0f),
                                      IM_COL32(0, 240, 255, 255), 2.0f, 0, 2.0f);
                    drawHandles(pMin, pMax);
                }

                if (isMouseClicked && mousePos.x >= pMin.x && mousePos.x <= pMax.x && mousePos.y >= pMin.y && mousePos.y <= pMax.y) {
                    clickedNodeId = node->id;
                }
            } else if (node->type == "Camera2D") {
                // Mira ciano para Camera2D
                float r = 16.0f * m_ViewportZoom;
                drawList->AddCircle(ImVec2(nx, ny), r, IM_COL32(0, 220, 240, 220), 24, 1.8f);
                drawList->AddLine(ImVec2(nx - r * 1.4f, ny), ImVec2(nx + r * 1.4f, ny), IM_COL32(0, 220, 240, 200), 1.5f);
                drawList->AddLine(ImVec2(nx, ny - r * 1.4f), ImVec2(nx, ny + r * 1.4f), IM_COL32(0, 220, 240, 200), 1.5f);
                drawList->AddText(ImVec2(nx + r + 4.0f, ny - 7.0f), IM_COL32(0, 220, 240, 220), node->name.c_str());

                if (isSelected) {
                    drawList->AddCircle(ImVec2(nx, ny), r + 4.0f, IM_COL32(0, 255, 255, 255), 24, 2.0f);
                    drawHandles(ImVec2(nx - r, ny - r), ImVec2(nx + r, ny + r));
                }

                if (isMouseClicked && std::hypot(mousePos.x - nx, mousePos.y - ny) <= r + 6.0f) {
                    clickedNodeId = node->id;
                }
            } else if (node->type == "RigidBody2D") {
                float halfW = 20.0f * std::abs(node->scale[0]) * m_ViewportZoom;
                float halfH = 20.0f * std::abs(node->scale[1]) * m_ViewportZoom;
                ImVec2 pMin(nx - halfW, ny - halfH);
                ImVec2 pMax(nx + halfW, ny + halfH);

                drawList->AddRect(pMin, pMax, IM_COL32(50, 230, 100, 240), 2.0f, 0, 2.0f);
                drawList->AddText(ImVec2(pMin.x, pMin.y - 14.0f * fontScale), IM_COL32(50, 230, 100, 240), node->name.c_str());

                if (isSelected) {
                    drawList->AddRect(ImVec2(pMin.x - 2.0f, pMin.y - 2.0f), ImVec2(pMax.x + 2.0f, pMax.y + 2.0f),
                                      IM_COL32(0, 240, 255, 255), 2.0f, 0, 2.0f);
                    drawHandles(pMin, pMax);
                }

                if (isMouseClicked && mousePos.x >= pMin.x && mousePos.x <= pMax.x && mousePos.y >= pMin.y && mousePos.y <= pMax.y) {
                    clickedNodeId = node->id;
                }
            }
        } else {
            // 3D Viewport Drawing
            // Simple isometric / perspective projection
            float px3D = nx + nz * 0.4f * m_ViewportZoom;
            float py3D = ny - nz * 0.25f * m_ViewportZoom;

            if (node->type == "MeshInstance3D" || node->type == "Node3D") {
                // Desenhar cubo wireframe em perspectiva para MeshInstance3D
                float s = 22.0f * std::abs(node->scale[0]) * m_ViewportZoom;
                float depthOffX = s * 0.5f;
                float depthOffY = -s * 0.35f;

                ImVec2 frontP[4] = {
                    ImVec2(px3D - s, py3D - s),
                    ImVec2(px3D + s, py3D - s),
                    ImVec2(px3D + s, py3D + s),
                    ImVec2(px3D - s, py3D + s)
                };
                ImVec2 backP[4] = {
                    ImVec2(frontP[0].x + depthOffX, frontP[0].y + depthOffY),
                    ImVec2(frontP[1].x + depthOffX, frontP[1].y + depthOffY),
                    ImVec2(frontP[2].x + depthOffX, frontP[2].y + depthOffY),
                    ImVec2(frontP[3].x + depthOffX, frontP[3].y + depthOffY)
                };

                // Back face & connecting edges
                drawList->AddQuad(backP[0], backP[1], backP[2], backP[3], IM_COL32(70, 90, 130, 160), 1.2f);
                for (int i = 0; i < 4; ++i) {
                    drawList->AddLine(frontP[i], backP[i], IM_COL32(70, 90, 130, 180), 1.2f);
                }
                // Front face
                drawList->AddQuad(frontP[0], frontP[1], frontP[2], frontP[3], nodeColor, 1.8f);
                drawList->AddText(ImVec2(frontP[0].x, frontP[0].y - 14.0f * fontScale), IM_COL32(220, 230, 245, 220), node->name.c_str());

                ImVec2 boundMin(std::min(frontP[0].x, backP[0].x), std::min(frontP[0].y, backP[0].y));
                ImVec2 boundMax(std::max(frontP[2].x, backP[2].x), std::max(frontP[2].y, backP[2].y));

                if (isSelected) {
                    drawList->AddRect(ImVec2(boundMin.x - 3.0f, boundMin.y - 3.0f),
                                      ImVec2(boundMax.x + 3.0f, boundMax.y + 3.0f),
                                      IM_COL32(0, 240, 255, 255), 2.0f, 0, 2.0f);
                    drawHandles(boundMin, boundMax);
                }

                if (isMouseClicked && mousePos.x >= boundMin.x && mousePos.x <= boundMax.x && mousePos.y >= boundMin.y && mousePos.y <= boundMax.y) {
                    clickedNodeId = node->id;
                }
            } else if (node->type == "Camera3D") {
                // Pirâmide / frustum para Camera3D
                float sz = 16.0f * m_ViewportZoom;
                ImVec2 apex(px3D, py3D - sz);
                ImVec2 base[4] = {
                    ImVec2(px3D - sz * 1.3f, py3D + sz * 0.8f),
                    ImVec2(px3D + sz * 1.3f, py3D + sz * 0.8f),
                    ImVec2(px3D + sz * 0.9f, py3D + sz * 1.4f),
                    ImVec2(px3D - sz * 0.9f, py3D + sz * 1.4f)
                };
                drawList->AddLine(apex, base[0], IM_COL32(0, 200, 240, 220), 1.5f);
                drawList->AddLine(apex, base[1], IM_COL32(0, 200, 240, 220), 1.5f);
                drawList->AddLine(apex, base[2], IM_COL32(0, 200, 240, 220), 1.5f);
                drawList->AddLine(apex, base[3], IM_COL32(0, 200, 240, 220), 1.5f);
                drawList->AddQuad(base[0], base[1], base[2], base[3], IM_COL32(0, 200, 240, 180), 1.5f);
                drawList->AddText(ImVec2(apex.x - sz, apex.y - 14.0f * fontScale), IM_COL32(0, 200, 240, 220), node->name.c_str());

                ImVec2 boundMin(px3D - sz * 1.3f, py3D - sz);
                ImVec2 boundMax(px3D + sz * 1.3f, py3D + sz * 1.4f);

                if (isSelected) {
                    drawList->AddRect(ImVec2(boundMin.x - 3.0f, boundMin.y - 3.0f),
                                      ImVec2(boundMax.x + 3.0f, boundMax.y + 3.0f),
                                      IM_COL32(0, 240, 255, 255), 2.0f, 0, 2.0f);
                    drawHandles(boundMin, boundMax);
                }

                if (isMouseClicked && mousePos.x >= boundMin.x && mousePos.x <= boundMax.x && mousePos.y >= boundMin.y && mousePos.y <= boundMax.y) {
                    clickedNodeId = node->id;
                }
            } else if (node->type == "Light3D") {
                // Ícone de luz para Light3D (sol/estrela)
                float r = 12.0f * m_ViewportZoom;
                drawList->AddCircleFilled(ImVec2(px3D, py3D), r, IM_COL32(255, 210, 60, 240), 16);
                for (int ray = 0; ray < 8; ++ray) {
                    float a = ray * (3.14159f / 4.0f);
                    drawList->AddLine(ImVec2(px3D + std::cos(a) * (r + 2.0f), py3D + std::sin(a) * (r + 2.0f)),
                                      ImVec2(px3D + std::cos(a) * (r + 7.0f), py3D + std::sin(a) * (r + 7.0f)),
                                      IM_COL32(255, 220, 80, 220), 1.5f);
                }
                drawList->AddText(ImVec2(px3D + r + 6.0f, py3D - 8.0f), IM_COL32(255, 210, 60, 220), node->name.c_str());

                ImVec2 boundMin(px3D - r - 7.0f, py3D - r - 7.0f);
                ImVec2 boundMax(px3D + r + 7.0f, py3D + r + 7.0f);

                if (isSelected) {
                    drawList->AddRect(ImVec2(boundMin.x - 3.0f, boundMin.y - 3.0f),
                                      ImVec2(boundMax.x + 3.0f, boundMax.y + 3.0f),
                                      IM_COL32(0, 240, 255, 255), 2.0f, 0, 2.0f);
                    drawHandles(boundMin, boundMax);
                }

                if (isMouseClicked && std::hypot(mousePos.x - px3D, mousePos.y - py3D) <= r + 8.0f) {
                    clickedNodeId = node->id;
                }
            }
        }

        for (const auto& child : node->children) {
            renderNodeRecursive(child);
        }
    };

    auto root = m_Functions.GetRootNode();
    if (root) {
        for (const auto& child : root->children) {
            renderNodeRecursive(child);
        }
    }

    if (clickedNodeId != 0) {
        m_Functions.SelectNode(clickedNodeId);
    }

    // Compact Top Overlay Bar
    ImVec2 overlayP0(screenPos.x + 8.0f * fontScale, screenPos.y + 8.0f * fontScale);
    ImVec2 overlayP1(overlayP0.x + 280.0f * fontScale, overlayP0.y + 26.0f * fontScale);
    drawList->AddRectFilled(overlayP0, overlayP1, IM_COL32(18, 24, 38, 220), 4.0f * fontScale);
    drawList->AddRect(overlayP0, overlayP1, IM_COL32(0, 180, 216, 120), 4.0f * fontScale);

    const char* modeStr = is2DMode ? "2D Workspace" : "3D Workspace";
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

        // Section: Properties / Visual
        if (ImGui::CollapsingHeader("Visual", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Visível", &selected->visible);
            ImGui::ColorEdit4("Modulação / Cor", selected->color);
        }

        ImGui::Spacing();

        // Section: Physics
        if (ImGui::CollapsingHeader("Física", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Ativar Colisão (Collider)", &selected->hasCollision);
            ImGui::Checkbox("Corpo Rígido (RigidBody)", &selected->isRigidBody);
        }

        ImGui::Spacing();

        // Section: Script
        if (ImGui::CollapsingHeader("Script", ImGuiTreeNodeFlags_DefaultOpen)) {
            char scriptBuf[256];
            std::strncpy(scriptBuf, selected->scriptPath.c_str(), sizeof(scriptBuf) - 1);
            scriptBuf[sizeof(scriptBuf) - 1] = '\0';
            ImGui::Text("Caminho do Script:");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::InputTextWithHint("##ScriptPath", "Ex: Scripts/Player.sharp", scriptBuf, sizeof(scriptBuf))) {
                selected->scriptPath = scriptBuf;
            }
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
                "Assets/Audio", "Assets/Fonts", "Scenes", "Scripts"
            };

            float tabBtnW = 86.0f * fontScale;
            float tabBtnH = 24.0f * fontScale;

            for (int i = 0; i < 7; ++i) {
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
                if (i < 6) ImGui::SameLine();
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
                if (log.rfind("[ERRO]", 0) == 0 || log.rfind("[ERROR]", 0) == 0) {
                    ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", log.c_str()); // vermelho
                } else if (log.rfind("[AVISO]", 0) == 0 || log.rfind("[WARN]", 0) == 0) {
                    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.25f, 1.0f), "%s", log.c_str()); // amarelo
                } else if (log.rfind("[INFO]", 0) == 0) {
                    ImGui::TextColored(ImVec4(0.00f, 0.75f, 0.95f, 1.0f), "%s", log.c_str()); // ciano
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
