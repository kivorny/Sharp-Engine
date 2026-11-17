#include "Interface/Editor/EditorView.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include "Functions/Editor/Tools/SceneTools.hpp"
#include "Functions/Editor/EditorFunctions.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace {

void RenderFrame(Sharp::Interface::EditorView& editor, int width, int height) {
    Sharp::Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, width, height);
    editor.UpdateAndRender();
    ImGui::Render();
}

} // namespace

int main() {
    using namespace Sharp::Interface;

    const auto testProjectPath = std::filesystem::temp_directory_path() /
        ("sharp-cloud-quality-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(testProjectPath);
    {
        std::ofstream projectFile(testProjectPath / "project.sharp");
        projectFile << "name=CloudQualityTest\n";
    }

    Sharp::Functions::EditorFunctions skySettingsEditor;
    assert(skySettingsEditor.LoadProject(testProjectPath.string()));
    auto cloudSettings = skySettingsEditor.GetSky3DSettings();
    cloudSettings.cloudQuality = Sharp::Renderer::CloudQuality::High;
    skySettingsEditor.UpdateSky3DSettings(cloudSettings);
    assert(skySettingsEditor.SaveProject());

    Sharp::Functions::EditorFunctions savedSettingsEditor;
    assert(savedSettingsEditor.LoadProject(testProjectPath.string()));
    assert(savedSettingsEditor.GetSky3DSettings().cloudQuality ==
           Sharp::Renderer::CloudQuality::High);

    const auto scenePath = testProjectPath / "scene.sharp";
    std::ifstream sceneInput(scenePath);
    const std::string sceneText((std::istreambuf_iterator<char>(sceneInput)),
                                std::istreambuf_iterator<char>());
    const size_t skyStart = sceneText.rfind("SKY ");
    const size_t skyEnd = sceneText.find('\n', skyStart);
    assert(skyStart != std::string::npos && skyEnd != std::string::npos);
    const size_t qualityStart = sceneText.find_last_of(" \t", skyEnd - 1);
    assert(qualityStart != std::string::npos && qualityStart > skyStart);
    {
        std::ofstream legacyScene(scenePath);
        legacyScene << sceneText.substr(0, qualityStart)
                    << sceneText.substr(skyEnd);
    }
    Sharp::Functions::EditorFunctions legacySettingsEditor;
    assert(legacySettingsEditor.LoadProject(testProjectPath.string()));
    assert(legacySettingsEditor.GetSky3DSettings().cloudQuality ==
           Sharp::Renderer::CloudQuality::Balanced);
    std::filesystem::remove_all(testProjectPath);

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

        editor.SetWorkspaceMode(WorkspaceMode::Mode3D);
        RenderFrame(editor, 960, 540);
        const auto viewportTexture = editor.GetViewportTexture();
        assert(viewportTexture && viewportTexture->IsValid());
        size_t visiblePreviewPixels = 0;
        for (int y = 0; y < viewportTexture->GetHeight(); ++y) {
            for (int x = 0; x < viewportTexture->GetWidth(); ++x) {
                const Sharp::Renderer::Color32 pixel = viewportTexture->GetPixel(x, y);
                if (pixel.r < 90 && pixel.g > 100 && pixel.b > 120) {
                    ++visiblePreviewPixels;
                }
            }
        }
        assert(visiblePreviewPixels > 10);
    }
    ImGuiSoftwareRenderer::Shutdown();
    std::cout << "Mobile editor layout tests passed." << std::endl;
    return 0;
}
