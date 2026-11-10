#pragma once

#include "Functions/Editor/EditorFunctions.hpp"
#include <string>
#include <vector>

namespace Sharp::Interface {

class EditorView {
public:
    EditorView();
    ~EditorView() = default;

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

private:
    void RenderTopMenuBar();
    void RenderToolbar(float fontScale);
    void RenderSceneHierarchy(float width, float height, float fontScale);
    void RenderHierarchyRecursive(const std::shared_ptr<Functions::SceneNode>& node, float fontScale);
    void RenderViewport(float width, float height, float fontScale);
    void RenderInspector(float width, float height, float fontScale);
    void RenderBottomPanel(float width, float height, float fontScale);
    void RenderMiniAssistant(float width, float height, float fontScale);

    Functions::EditorFunctions m_Functions;
    bool m_ShouldReturnToHub = false;

    // Viewport camera / pan & zoom simulation
    float m_ViewportZoom = 1.0f;
    float m_ViewportPan[2] = {0.0f, 0.0f};
    bool m_IsPanning = false;

    // UI state
    bool m_ShowAddNodePopup = false;
    bool m_ShowAboutModal = false;
    bool m_ShowProjectSettingsModal = false;
    bool m_ShowMiniAssistant = true;

    // Hierarchy filter
    char m_HierarchyFilter[64] = "";

    // Asset browser active category
    int m_ActiveAssetCategory = 0; // 0: Assets/3D, 1: Images, 2: Videos, 3: Audio, 4: Fonts, 5: Scenes, 6: Scripts

    // Mini assistant prompt & dialogue
    char m_AssistantInput[256] = "";
    std::vector<std::string> m_AssistantHistory;

    // FPS Counter smoothing
    float m_FpsSmoothed = 60.0f;
};

} // namespace Sharp::Interface
