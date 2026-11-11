#include "Interface/Editor/EditorView.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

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
    if (m_ViewportTextureID != 0) {
        ImGuiSoftwareRenderer::UnregisterTexture(m_ViewportTextureID);
        m_ViewportTextureID = 0;
    }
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

void EditorView::UpdateViewportTexture(int width, int height) {
    if (width <= 0 || height <= 0) return;

    if (!m_ViewportFramebuffer || m_ViewportWidth != width || m_ViewportHeight != height) {
        m_ViewportWidth = width;
        m_ViewportHeight = height;

        m_ViewportFramebuffer = std::make_shared<Renderer::Framebuffer>(
            width, height, Renderer::Color(0.08f, 0.10f, 0.14f, 1.0f)
        );
        m_ViewportDepthBuffer = std::make_shared<Renderer::DepthBuffer>(width, height);
        m_SoftwareRenderer2D = std::make_unique<Renderer::SoftwareRenderer2D>(m_ViewportFramebuffer);
        m_SoftwareRenderer3D = std::make_unique<Renderer::SoftwareRenderer3D>(m_ViewportFramebuffer, m_ViewportDepthBuffer);

        std::vector<uint8_t> initialPixels(static_cast<size_t>(width * height * 4), 255);
        m_ViewportTexture = std::make_shared<Renderer::Texture2D>(width, height, std::move(initialPixels));

        if (m_ViewportTextureID != 0) {
            ImGuiSoftwareRenderer::UnregisterTexture(m_ViewportTextureID);
        }
        m_ViewportTextureID = ImGuiSoftwareRenderer::RegisterTexture(m_ViewportTexture);
    }
}

void EditorView::RenderEngineScene2D(int width, int height) {
    if (!m_SoftwareRenderer2D || !m_ViewportFramebuffer || width <= 0 || height <= 0) return;

    // Viewport background: sharp dark grid theme
    m_SoftwareRenderer2D->Clear(Renderer::Color(0.07f, 0.09f, 0.12f, 1.0f));

    // Render 2D Engine Grid (Cartesian axes and grid lines)
    const int gridSize = 32;
    int centerX = width / 2;
    int centerY = height / 2;

    Renderer::Color gridSubtle(0.12f, 0.15f, 0.20f, 0.8f);
    for (int x = centerX % gridSize; x < width; x += gridSize) {
        m_SoftwareRenderer2D->DrawLine(x, 0, x, height, gridSubtle);
    }
    for (int y = centerY % gridSize; y < height; y += gridSize) {
        m_SoftwareRenderer2D->DrawLine(0, y, width, y, gridSubtle);
    }

    // Engine Axes (X: Red, Y: Green)
    m_SoftwareRenderer2D->DrawLine(0, centerY, width, centerY, Renderer::Color(0.85f, 0.25f, 0.25f, 0.9f));
    m_SoftwareRenderer2D->DrawLine(centerX, 0, centerX, height, Renderer::Color(0.25f, 0.85f, 0.35f, 0.9f));

    // Render Scene Nodes from Project (e.g. Sprite2D or custom colored nodes)
    auto root = m_Functions.GetRootNode();
    if (root) {
        for (const auto& child : root->children) {
            float posX = static_cast<float>(centerX) + child->position[0];
            float posY = static_cast<float>(centerY) - child->position[1];
            float szX = 48.0f * (child->scale[0] > 0.0f ? child->scale[0] : 1.0f);
            float szY = 48.0f * (child->scale[1] > 0.0f ? child->scale[1] : 1.0f);

            Renderer::Color nodeColor(child->color[0], child->color[1], child->color[2], child->color[3]);
            if (nodeColor.a < 0.05f) {
                nodeColor = Renderer::Color(0.0f, 0.706f, 0.847f, 0.9f);
            }

            m_SoftwareRenderer2D->DrawQuad(
                Math::Vector2{posX - szX * 0.5f, posY - szY * 0.5f},
                Math::Vector2{szX, szY},
                nodeColor
            );
            m_SoftwareRenderer2D->DrawWireRect(
                static_cast<int32_t>(posX - szX * 0.5f),
                static_cast<int32_t>(posY - szY * 0.5f),
                static_cast<int32_t>(szX),
                static_cast<int32_t>(szY),
                Renderer::Color(1.0f, 1.0f, 1.0f, 0.7f)
            );
        }
    }

    // Copy rendered Framebuffer to Texture2D for ImGui display
    if (m_ViewportTexture && m_ViewportFramebuffer) {
        const uint8_t* srcData = m_ViewportFramebuffer->GetData();
        uint8_t* dstData = m_ViewportTexture->GetData();
        if (srcData && dstData) {
            std::memcpy(dstData, srcData, static_cast<size_t>(width * height * 4));
        }
    }
}

void EditorView::RenderEngineScene3D(int width, int height) {
    if (!m_SoftwareRenderer3D || !m_ViewportFramebuffer || width <= 0 || height <= 0) return;

    // Viewport background: 3D space theme
    m_SoftwareRenderer3D->Clear(Renderer::Color(0.06f, 0.08f, 0.11f, 1.0f), 1.0f);

    Camera3D camera;
    camera.position = Math::Vector3{0.0f, 2.0f, 4.5f};
    camera.target = Math::Vector3{0.0f, 0.0f, 0.0f};
    camera.up = Math::Vector3{0.0f, 1.0f, 0.0f};
    camera.aspectRatio = static_cast<float>(width) / static_cast<float>(height > 0 ? height : 1);
    camera.fov = 1.04719755f; // ~60 degrees in radians

    // Draw 3D Ground Plane Mesh
    auto planeMesh = Geometry::Mesh3D::CreatePlane(6.0f, 6.0f);
    Math::Matrix4x4 groundModel = Math::Matrix4x4::Translation(0.0f, -0.6f, 0.0f);
    m_SoftwareRenderer3D->DrawMesh(planeMesh, groundModel, camera, Renderer::Color(0.18f, 0.22f, 0.28f, 1.0f));

    // Draw 3D Mesh in Scene (Cube / MeshInstance3D)
    auto meshCube = Geometry::Mesh3D::CreateCube(1.2f);
    Math::Transform3D cubeTransform(
        Math::Vector3(0.0f, 0.4f, 0.0f),
        Math::Quaternion::FromEuler(0.35f, 0.55f, 0.0f),
        Math::Vector3(1.0f, 1.0f, 1.0f)
    );
    m_SoftwareRenderer3D->DrawMesh(meshCube, cubeTransform, camera, Renderer::Color(0.0f, 0.706f, 0.847f, 1.0f));

    // Copy rendered Framebuffer to Texture2D for ImGui display
    if (m_ViewportTexture && m_ViewportFramebuffer) {
        const uint8_t* srcData = m_ViewportFramebuffer->GetData();
        uint8_t* dstData = m_ViewportTexture->GetData();
        if (srcData && dstData) {
            std::memcpy(dstData, srcData, static_cast<size_t>(width * height * 4));
        }
    }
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
    float topBarH = 0.0f;
    RenderTopBar(scale, topBarH);

    // 2. Compute non-touching layout for Left Hub, Right Hub, Central Viewport, and Bottom Bar
    // Margins ensure no elements touch the top bar or screen edges
    const float marginX = 8.0f * scale;
    const float marginY = 8.0f * scale;
    const float gap = 8.0f * scale;

    float availableTopY = 6.0f * scale + topBarH + marginY;
    float availableBottomY = io.DisplaySize.y - marginY;
    float contentH = std::max(60.0f * scale, availableBottomY - availableTopY);

    // Left and Right Hubs span between below Top Bar (plus margin) and above screen bottom (plus margin)
    // Left Hub width: ~22% of screen width clamped
    float hubW = std::clamp(io.DisplaySize.x * 0.22f, 160.0f * scale, 300.0f * scale);
    float hubH = contentH;

    // Left Hub: Pos (marginX, availableTopY)
    m_LeftHubPos = ImVec2(marginX, availableTopY);
    m_LeftHubSize = ImVec2(hubW, hubH);

    // Right Hub: Pos (io.DisplaySize.x - marginX - hubW, availableTopY)
    m_RightHubPos = ImVec2(io.DisplaySize.x - marginX - hubW, availableTopY);
    m_RightHubSize = ImVec2(hubW, hubH);

    // Center area between Left Hub and Right Hub
    float centerStartX = m_LeftHubPos.x + m_LeftHubSize.x + gap;
    float centerEndX = m_RightHubPos.x - gap;
    float centerW = std::max(60.0f * scale, centerEndX - centerStartX);

    // Bottom Bar height: smaller than Top Bar (around 60% of top bar height)
    float bottomBarH = std::max(32.0f * scale, topBarH * 0.60f);

    // Central Viewport height: from availableTopY down to above Bottom Bar (with gap)
    float viewportH = std::max(60.0f * scale, contentH - bottomBarH - gap);

    m_CentralViewportPos = ImVec2(centerStartX, availableTopY);
    m_CentralViewportSize = ImVec2(centerW, viewportH);

    // Bottom Bar position: directly below the Central Viewport with gap, matching center width
    m_BottomBarPos = ImVec2(centerStartX, availableTopY + viewportH + gap);
    m_BottomBarSize = ImVec2(centerW, bottomBarH);

    // Render Left Hub, Central Viewport, Bottom Bar, and Right Hub
    RenderLeftHub(m_LeftHubPos, m_LeftHubSize, scale);
    RenderRightHub(m_RightHubPos, m_RightHubSize, scale);
    RenderCentralViewport(m_CentralViewportPos, m_CentralViewportSize, scale);
    RenderBottomBar(m_BottomBarPos, m_BottomBarSize, scale);

    // 3. Render Floating Hubs and Modals
    RenderHamburgerMenuModal(scale);
    RenderProjectHub(scale);
    RenderExportHub(scale);
    RenderRestartConfirmModal(scale);
    RenderExitConfirmModal(scale);

    ImGui::End();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

void EditorView::RenderLeftHub(const ImVec2& pos, const ImVec2& size, float scale) {
    ImGui::SetCursorScreenPos(pos);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.086f, 0.106f, 0.137f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale, 8.0f * scale));

    if (ImGui::BeginChild("##LeftEditorHub", size, true, ImGuiWindowFlags_None)) {
        // Hub Header
        ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "Cena & Nós");
        ImGui::Separator();
        ImGui::Spacing();

        // Scene Hierarchy List
        auto root = m_Functions.GetRootNode();
        if (root) {
            uint32_t selectedId = m_Functions.GetSelectedNodeId();
            for (const auto& child : root->children) {
                bool isSelected = (child->id == selectedId);
                std::string label = child->name + " (" + child->type + ")";
                if (ImGui::Selectable(label.c_str(), isSelected)) {
                    m_Functions.SelectNode(child->id);
                }
            }
        }
    }
    ImGui::EndChild();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

void EditorView::RenderRightHub(const ImVec2& pos, const ImVec2& size, float scale) {
    ImGui::SetCursorScreenPos(pos);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.086f, 0.106f, 0.137f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale, 8.0f * scale));

    if (ImGui::BeginChild("##RightEditorHub", size, true, ImGuiWindowFlags_None)) {
        // Hub Header
        ImGui::TextColored(ImVec4(0.0f, 0.706f, 0.847f, 1.0f), "Inspetor");
        ImGui::Separator();
        ImGui::Spacing();

        auto selected = m_Functions.GetSelectedNode();
        if (selected) {
            ImGui::Text("Nome: %s", selected->name.c_str());
            ImGui::Text("Tipo: %s", selected->type.c_str());
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Text("Transform:");
            ImGui::Text("  Pos: (%.1f, %.1f, %.1f)", selected->position[0], selected->position[1], selected->position[2]);
            ImGui::Text("  Rot: (%.1f, %.1f, %.1f)", selected->rotation[0], selected->rotation[1], selected->rotation[2]);
            ImGui::Text("  Esc: (%.1f, %.1f, %.1f)", selected->scale[0], selected->scale[1], selected->scale[2]);
        } else {
            ImGui::TextDisabled("Nenhum nó selecionado");
        }
    }
    ImGui::EndChild();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

void EditorView::RenderCentralViewport(const ImVec2& pos, const ImVec2& size, float scale) {
    ImGui::SetCursorScreenPos(pos);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.067f, 0.082f, 0.106f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

    if (ImGui::BeginChild("##CentralEngineViewport", size, true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImVec2 contentSize = ImGui::GetContentRegionAvail();
        int vpW = static_cast<int>(contentSize.x);
        int vpH = static_cast<int>(contentSize.y);

        if (vpW > 4 && vpH > 4) {
            UpdateViewportTexture(vpW, vpH);

            // Render Engine's own 2D or 3D view
            if (m_WorkspaceMode == WorkspaceMode::Mode3D) {
                RenderEngineScene3D(vpW, vpH);
            } else {
                RenderEngineScene2D(vpW, vpH);
            }

            if (m_ViewportTextureID != 0) {
                ImGui::Image(m_ViewportTextureID, contentSize);
            }
        }

        // Viewport Overlay Indicator (shows current engine mode: 2D / 3D)
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 tagPos(pos.x + 10.0f * scale, pos.y + 10.0f * scale);
        const char* modeText = (m_WorkspaceMode == WorkspaceMode::Mode3D) ? "Sharp 3D View" : "Sharp 2D View";
        ImVec2 txtSz = ImGui::CalcTextSize(modeText);
        ImVec2 tagPad(8.0f * scale, 4.0f * scale);

        dl->AddRectFilled(
            tagPos,
            ImVec2(tagPos.x + txtSz.x + tagPad.x * 2.0f, tagPos.y + txtSz.y + tagPad.y * 2.0f),
            IM_COL32(22, 27, 34, 210),
            4.0f * scale
        );
        dl->AddRect(
            tagPos,
            ImVec2(tagPos.x + txtSz.x + tagPad.x * 2.0f, tagPos.y + txtSz.y + tagPad.y * 2.0f),
            IM_COL32(0, 180, 216, 255),
            4.0f * scale,
            0,
            1.0f
        );
        dl->AddText(
            ImVec2(tagPos.x + tagPad.x, tagPos.y + tagPad.y),
            IM_COL32(255, 255, 255, 240),
            modeText
        );
    }
    ImGui::EndChild();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

void EditorView::RenderBottomBar(const ImVec2& pos, const ImVec2& size, float scale) {
    ImGui::SetCursorScreenPos(pos);

    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Bottom Bar Background (matching Top Bar styling, smaller height)
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                      IM_COL32(22, 27, 34, 255), 6.0f * scale);
    dl->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                IM_COL32(48, 54, 61, 255), 6.0f * scale, 0, 1.0f);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale, 4.0f * scale));

    if (ImGui::BeginChild("##EditorBottomBar", size, false, ImGuiWindowFlags_NoScrollbar)) {
        float btnH = std::max(24.0f * scale, size.y - 8.0f * scale);
        ImVec2 optBtnSize(std::min(90.0f * scale, size.x * 0.22f), btnH);

        // Future options slots
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.129f, 0.149f, 0.176f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.188f, 0.220f, 0.263f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.0f, 0.706f, 0.847f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.75f, 0.78f, 0.82f, 1.0f));

        if (ImGui::Button("Opções", optBtnSize)) {
            // Placeholder para configurações futuras
        }
        ImGui::SameLine();
        if (ImGui::Button("Console", optBtnSize)) {
            // Placeholder para console futuro
        }
        ImGui::SameLine();
        if (ImGui::Button("Animação", optBtnSize)) {
            // Placeholder para timeline de animação
        }

        ImGui::PopStyleColor(4);
    }
    ImGui::EndChild();

    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void EditorView::RenderTopBar(float scale, float& outTopBarH) {
    // Generously sized scene top bar for touch screens and mobile displays
    float barH = std::max(52.0f * scale, ImGui::GetFrameHeight() * 1.75f);
    outTopBarH = barH;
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
