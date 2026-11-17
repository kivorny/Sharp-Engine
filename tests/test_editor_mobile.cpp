#include "Interface/Editor/EditorView.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"

#include <cassert>
#include <iostream>

namespace {

void RenderFrame(Sharp::Interface::EditorView& editor, int width, int height) {
    Sharp::Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, width, height);
    editor.UpdateAndRender();
    ImGui::Render();
}

} // namespace

int main() {
    using namespace Sharp::Interface;

    ImGuiSoftwareRenderer::Init(1024, 720);
    {
        EditorView editor;
        RenderFrame(editor, 390, 844);

        assert(editor.GetLeftHubSize().x == 0.0f);
        assert(editor.GetRightHubSize().x == 0.0f);
        assert(editor.GetCentralViewportSize().x > 320.0f);
        assert(editor.GetBottomBarSize().x > 320.0f);

        editor.SetMobilePanel(EditorMobilePanel::Scene);
        RenderFrame(editor, 390, 844);
        assert(editor.GetMobilePanel() == EditorMobilePanel::Scene);

        editor.SetMobilePanel(EditorMobilePanel::Inspector);
        RenderFrame(editor, 390, 844);
        assert(editor.GetMobilePanel() == EditorMobilePanel::Inspector);
        editor.SetMobilePanel(EditorMobilePanel::None);

        RenderFrame(editor, 1024, 720);
        assert(editor.GetLeftHubSize().x > 0.0f);
        assert(editor.GetRightHubSize().x > 0.0f);
        assert(editor.GetCentralViewportSize().x > 0.0f);
    }
    ImGuiSoftwareRenderer::Shutdown();
    std::cout << "Mobile editor layout tests passed." << std::endl;
    return 0;
}
