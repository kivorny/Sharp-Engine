#pragma once

#include "Functions/Editor/EditorFunctions.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include <string>
#include <vector>
#include <memory>

namespace Sharp::Interface {

class EditorView {
public:
    EditorView();
    ~EditorView() = default;

    // Project lifecycle
    bool OpenProject(const std::string& projectPath);
    void CloseProject();

    // Editor transitions
    [[nodiscard]] bool ShouldReturnToHub() const noexcept { return m_ShouldReturnToHub; }
    void ResetReturnToHub() noexcept { m_ShouldReturnToHub = false; }

    // Update and Render
    void Update(float deltaTime);
    void UpdateAndRender();
    void UpdateAndRender(float deltaTime);

    // Direct access to editor logic for testing or state inspections
    Editor::EditorFunctions& GetFunctions() noexcept { return m_Functions; }
    const Editor::EditorFunctions& GetFunctions() const noexcept { return m_Functions; }

    void AddLog(const std::string& message);
    void ClearLogs();

private:
    void RenderTopMenuBar();
    void RenderToolbar(float windowWidth, float scale);
    void RenderSceneHierarchy(float width, float height, float scale);
    void RenderSceneHierarchyNode(const std::shared_ptr<Editor::SceneNode>& node, float scale);
    void RenderViewport(float width, float height, float scale);
    void RenderInspector(float width, float height, float scale);
    void RenderBottomPanel(float width, float height, float scale);
    void RenderMiniAssistant(float width, float height, float scale);

    Editor::EditorFunctions m_Functions;
    bool m_ShouldReturnToHub = false;

    // Viewport camera/grid state
    float m_ViewportZoom = 1.0f;
    float m_ViewportPanX = 0.0f;
    float m_ViewportPanY = 0.0f;

    // Hierarchy modal / popups
    bool m_ShowAddNodePopup = false;
    char m_NewNodeName[64] = "Node";
    int m_SelectedNodeTypeIndex = 0;

    // Console logs
    std::vector<std::string> m_Logs;

    // Mini assistant state
    bool m_ShowMiniAssistant = true;
    char m_AssistantInput[256] = "";
    std::vector<std::pair<std::string, std::string>> m_AssistantHistory; // pair<user, bot>

    // Bottom panel navigation
    int m_BottomPanelTab = 0; // 0 = Assets, 1 = Console
    int m_AssetSubfolderIndex = 0; // 0=3D, 1=Images, 2=Videos, 3=Audio, 4=Fonts, 5=Scenes, 6=Scripts
};

} // namespace Sharp::Interface
