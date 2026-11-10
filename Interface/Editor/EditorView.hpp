#pragma once

#include "Functions/Editor/EditorFunctions.hpp"
#include "Interface/Editor/ScriptEditorView.hpp"
#include "Engine/Core/Framebuffer.hpp"
#include "Engine/EngineAliases.hpp"
#include "Engine/2D/SoftwareRenderer2D.hpp"
#include "Engine/3D/SoftwareRenderer3D.hpp"
#include "Engine/2D/Camera2D.hpp"
#include "Engine/3D/Camera3D.hpp"
#include "Engine/3D/Geometry/Mesh3D.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"

#include <string>
#include <vector>
#include <memory>
#include <unordered_map>

namespace Sharp::Interface {

enum class WorkspaceMode {
    Mode2D,
    Mode3D,
    Script,
    AssetLib
};

class EditorView {
public:
    EditorView();
    ~EditorView();

    // Project lifecycle
    bool OpenProject(const std::string& projectPath);
    void CloseProject();

    // Loop
    void Update(float deltaTime);
    void UpdateAndRender();
    void UpdateAndRender(float deltaTime);

    // Flow control back to Project Hub
    [[nodiscard]] bool ShouldReturnToHub() const noexcept { return m_ShouldReturnToHub; }
    void ClearReturnToHub() noexcept { m_ShouldReturnToHub = false; }

    // Direct access for testing
    Functions::EditorFunctions& GetFunctions() noexcept { return m_Functions; }
    const Functions::EditorFunctions& GetFunctions() const noexcept { return m_Functions; }

    [[nodiscard]] bool IsMiniAssistantOpen() const noexcept { return m_ShowMiniAssistant; }
    void SetMiniAssistantOpen(bool open) noexcept { m_ShowMiniAssistant = open; }

    // Workspace modes
    [[nodiscard]] WorkspaceMode GetWorkspaceMode() const noexcept { return m_WorkspaceMode; }
    void SetWorkspaceMode(WorkspaceMode mode);

    // Rendering pipeline accessors for tests & inspection
    void RenderSceneToTexture(int width, int height);
    [[nodiscard]] Sharp::Engine::Framebuffer* GetViewportFramebuffer() const noexcept { return m_ViewportFramebuffer.get(); }
    [[nodiscard]] Sharp::Engine::SoftwareRenderer2D* GetRenderer2D() const noexcept { return m_Renderer2D.get(); }
    [[nodiscard]] Sharp::Engine::SoftwareRenderer3D* GetRenderer3D() const noexcept { return m_Renderer3D.get(); }
    [[nodiscard]] const Sharp::Engine::Camera2D& GetEditorCamera2D() const noexcept { return m_Camera2D; }
    [[nodiscard]] const Sharp::Engine::Camera3D& GetEditorCamera3D() const noexcept { return m_Camera3D; }
    [[nodiscard]] unsigned int GetViewportTextureId() const noexcept { return m_ViewportTextureId; }
    [[nodiscard]] ImTextureID GetViewportImTextureID() const noexcept { return m_ViewportImTextureID; }

    // Public member aliases requested by architecture specification
    std::unique_ptr<Sharp::Engine::Framebuffer> m_ViewportFramebuffer;
    std::unique_ptr<Sharp::Engine::SoftwareRenderer2D> m_Renderer2D;
    std::unique_ptr<Sharp::Engine::SoftwareRenderer3D> m_Renderer3D;
    Sharp::Engine::Camera2D m_Camera2D;
    Sharp::Engine::Camera3D m_Camera3D;
    unsigned int m_ViewportTextureId = 0;

private:
    void RenderTopMenuBar();
    void RenderTopModeBar(float fontScale);
    void RenderToolbar(float fontScale);
    void RenderSceneHierarchy(float width, float height, float fontScale);
    void RenderHierarchyRecursive(const std::shared_ptr<Functions::SceneNode>& node, float fontScale);
    void RenderViewport(float width, float height, float fontScale);
    void RenderScriptWorkspace(float width, float height, float fontScale);
    void RenderAssetLibWorkspace(float width, float height, float fontScale);
    void RenderInspector(float width, float height, float fontScale);
    void RenderBottomPanel(float width, float height, float fontScale);
    void RenderMiniAssistant(float width, float height, float fontScale);
    void AdjustViewportZoom(float amount);

    // Interactive Gizmo helpers
    void RenderGizmo2D(const std::shared_ptr<Functions::SceneNode>& node, const ImVec2& screenOrigin, const ImVec2& viewSize, float fontScale);
    void RenderGizmo3D(const std::shared_ptr<Functions::SceneNode>& node, const ImVec2& screenOrigin, const ImVec2& viewSize, float fontScale);

    // Node Tree icon & styling helper
    const char* GetNodeIcon(const std::string& type) const;

    // Mobile touch scale calculator helper
    float CalculateMobileScale(int width, int height);

    Functions::EditorFunctions m_Functions;
    ScriptEditorView m_ScriptEditor;
    bool m_ShouldReturnToHub = false;

    // Viewport depth buffer
    std::unique_ptr<Sharp::Engine::DepthBuffer> m_ViewportDepthBuffer;

    // OpenGL & ImGui Texture descriptors
    std::shared_ptr<Sharp::Renderer::Texture2D> m_ViewportCpuTexture;
    ImTextureID m_ViewportImTextureID = 0;
    int m_LastViewportW = 0;
    int m_LastViewportH = 0;

    // 3D Geometry Primitives cache
    Sharp::Geometry::Mesh3D m_CubeMesh;
    Sharp::Geometry::Mesh3D m_PlaneMesh;

    // Viewport camera / pan & zoom simulation
    float m_ViewportZoom = 1.0f;
    float m_ViewportPan[2] = {0.0f, 0.0f};
    bool m_IsPanning = false;

    // 3D camera orbit controls
    float m_Camera3DYaw = -0.785398f;    // -45 deg
    float m_Camera3DPitch = 0.523599f;   // 30 deg
    float m_Camera3DDistance = 8.0f;
    Sharp::Math::Vector3 m_Camera3DFocus{0.0f, 0.0f, 0.0f};

    // Workspace mode
    WorkspaceMode m_WorkspaceMode = WorkspaceMode::Mode2D;

    // Interactive Gizmo State
    enum class GizmoAxis { None, X, Y, Z, Center };
    GizmoAxis m_ActiveGizmoAxis = GizmoAxis::None;
    bool m_IsDraggingGizmo = false;
    ImVec2 m_GizmoDragStartMouse{0, 0};
    float m_GizmoInitialPos[3] = {0, 0, 0};

    // UI state
    bool m_ShowAddNodePopup = false;
    bool m_ShowAboutModal = false;
    bool m_ShowProjectSettingsModal = false;
    bool m_ShowMiniAssistant = false;
    bool m_ShowRenameModal = false;
    uint32_t m_NodeToRenameId = 0;
    char m_RenameNodeBuf[128] = "";

    // Hierarchy filter
    char m_HierarchyFilter[64] = "";

    // Locked nodes map (ID -> isLocked)
    std::unordered_map<uint32_t, bool> m_LockedNodes;

    // Asset browser active category & selected folder
    int m_ActiveAssetCategory = 0;
    std::string m_SelectedFolder = "Assets";

    // Mini assistant prompt & dialogue
    char m_AssistantInput[256] = "";
    std::vector<std::string> m_AssistantHistory;

    // FPS Counter smoothing
    float m_FpsSmoothed = 60.0f;
};

} // namespace Sharp::Interface
