#include "Interface/Editor/EditorView.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include "Engine/2D/Input/Input.hpp"
#include "Functions/Editor/Tools/3D/SceneTools.hpp"
#include "Functions/Editor/EditorFunctions.hpp"

#include <cassert>
#include <cmath>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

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
    std::istringstream skyLine(sceneText.substr(skyStart, skyEnd - skyStart));
    std::vector<std::string> skyFields;
    skyFields.assign(
        std::istream_iterator<std::string>{skyLine},
        std::istream_iterator<std::string>{});
    constexpr size_t cloudQualityField = 35;
    assert(skyFields.size() > cloudQualityField);
    std::ostringstream legacySkyLine;
    for (size_t i = 0; i < cloudQualityField; ++i)
        legacySkyLine << skyFields[i] << ' ';
    {
        std::ofstream legacyScene(scenePath);
        legacyScene << sceneText.substr(0, skyStart) << legacySkyLine.str()
                    << sceneText.substr(skyEnd);
    }
    Sharp::Functions::EditorFunctions legacySettingsEditor;
    assert(legacySettingsEditor.LoadProject(testProjectPath.string()));
    assert(legacySettingsEditor.GetSky3DSettings().cloudQuality ==
           Sharp::Renderer::CloudQuality::Balanced);
    std::filesystem::remove_all(testProjectPath);

    // Agua criada agora ja nasce com ondas visiveis (altura 0.30,
    // choppiness 0.55) em vez do espelho quase parado de antes.
    uint32_t nextNodeId = 1;
    const auto water = Sharp::Functions::EditorTools::CreateEditorNode3D(
        nextNodeId, "Água", Sharp::Functions::EditorTools::kWater3DType);
    assert(water);
    assert(water->waterWaveSpeed == 0.9f);
    assert(water->waterWaveHeight == 0.30f);
    assert(water->waterWaveScale == 0.8f);
    assert(water->waterChoppiness == 0.55f);
    assert(water->waterSpecularIntensity == 1.6f);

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
        const auto scenePanelPos = editor.GetMobilePanelPos();
        const auto scenePanelSize = editor.GetMobilePanelSize();
        assert(scenePanelSize.x >= 240.0f && scenePanelSize.x < 390.0f);
        assert(scenePanelSize.y >= 180.0f && scenePanelSize.y < 844.0f * 0.65f);
        assert(scenePanelSize.x < 390.0f * 0.80f);
        assert(scenePanelPos.x >= 0.0f && scenePanelPos.x + scenePanelSize.x <= 390.0f);
        assert(scenePanelPos.y >= 0.0f && scenePanelPos.y + scenePanelSize.y <= 844.0f);

        Sharp::Input::Input::SetMousePosition(
            Sharp::Math::Vector2{scenePanelPos.x + scenePanelSize.x * 0.5f, scenePanelPos.y + 20.0f});
        Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, true);
        RenderFrame(editor, 390, 844);
        assert(editor.GetMobilePanelPos().x == scenePanelPos.x);
        assert(editor.GetMobilePanelPos().y == scenePanelPos.y);
        Sharp::Input::Input::SetMousePosition(
            Sharp::Math::Vector2{scenePanelPos.x + scenePanelSize.x * 0.5f + 24.0f,
                                scenePanelPos.y + 24.0f});
        RenderFrame(editor, 390, 844);
        Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, false);
        RenderFrame(editor, 390, 844);
        const auto movedPanelPos = editor.GetMobilePanelPos();
        assert(movedPanelPos.x > scenePanelPos.x);

        const auto beforeResize = editor.GetMobilePanelSize();
        Sharp::Input::Input::SetMousePosition(
            Sharp::Math::Vector2{movedPanelPos.x + beforeResize.x - 76.0f - 16.0f - 15.0f,
                                movedPanelPos.y + 20.0f});
        Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, true);
        RenderFrame(editor, 390, 844);
        Sharp::Input::Input::SetMousePosition(
            Sharp::Math::Vector2{movedPanelPos.x + beforeResize.x - 76.0f - 16.0f - 15.0f + 30.0f,
                                movedPanelPos.y + 50.0f});
        RenderFrame(editor, 390, 844);
        Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, false);
        RenderFrame(editor, 390, 844);
        const auto resizedPanel = editor.GetMobilePanelSize();
        assert(resizedPanel.x > beforeResize.x);
        assert(resizedPanel.y > beforeResize.y);

        editor.SetMobilePanel(EditorMobilePanel::Inspector);
        RenderFrame(editor, 390, 844);
        assert(editor.GetMobilePanel() == EditorMobilePanel::Inspector);
        assert(editor.GetMobilePanelSize().x == resizedPanel.x);
        assert(editor.GetMobilePanelSize().y == resizedPanel.y);
        editor.SetMobilePanel(EditorMobilePanel::None);

        editor.SetActiveBottomBarTab(BottomBarTab::Console);
        RenderFrame(editor, 390, 844);
        const auto initialBottomHubPos = editor.GetBottomHubPos();
        const auto initialBottomHubSize = editor.GetBottomHubSize();
        Sharp::Input::Input::SetMousePosition(
            Sharp::Math::Vector2{initialBottomHubPos.x + initialBottomHubSize.x * 0.5f,
                                initialBottomHubPos.y + 14.0f});
        Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, true);
        RenderFrame(editor, 390, 844);
        RenderFrame(editor, 390, 844);
        assert(editor.GetBottomHubSize().y == initialBottomHubSize.y);
        Sharp::Input::Input::SetMousePosition(
            Sharp::Math::Vector2{initialBottomHubPos.x + initialBottomHubSize.x * 0.5f,
                                initialBottomHubPos.y - 10.0f});
        RenderFrame(editor, 390, 844);
        Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, false);
        RenderFrame(editor, 390, 844);
        assert(editor.GetBottomHubSize().y > initialBottomHubSize.y);
        editor.SetActiveBottomBarTab(BottomBarTab::None);

        RenderFrame(editor, 1024, 720);
        assert(editor.GetLeftHubSize().x > 0.0f);
        assert(editor.GetRightHubSize().x > 0.0f);
        // Touch-friendly side panels: node tree 22% (min 180px), inspector 24% (min 200px, max 32%).
        assert(editor.GetLeftHubSize().x >= 180.0f);
        assert(std::abs(editor.GetLeftHubSize().x - 1024.0f * 0.22f) < 1.0f);
        assert(editor.GetRightHubSize().x >= 200.0f);
        assert(std::abs(editor.GetRightHubSize().x - 1024.0f * 0.24f) < 1.0f);
        editor.SetRightHubSize(1000.0f, 0.0f);
        RenderFrame(editor, 1024, 720);
        assert(editor.GetRightHubSize().x <= 1024.0f * 0.32f + 1.0f);
        editor.SetRightHubSize(0.0f, 0.0f);
        RenderFrame(editor, 800, 720);
        assert(editor.GetLeftHubSize().x >= 180.0f);
        assert(editor.GetRightHubSize().x >= 200.0f);
        RenderFrame(editor, 1024, 720);
        assert(editor.GetCentralViewportSize().x > 1024.0f * 0.5f);

        editor.SetWorkspaceMode(WorkspaceMode::Mode3D);
        RenderFrame(editor, 960, 540);
        auto root = Sharp::Functions::EditorTools::CreateCena3DScene(nextNodeId);
        root->AddChild(water);
        editor.GetFunctions().SetRootNode(root);
        editor.GetFunctions().SelectNode(water->id);
        water->waterWaveSpeed = 3.0f;
        water->waterWaveHeight = 0.7f;
        RenderFrame(editor, 960, 540);
        assert(water->waterWaveSpeed == 3.0f);
        assert(water->waterWaveHeight == 0.7f);

        // Árvore de cena no celular: linhas com altura de toque
        // (mínimo 96*scale, ~144 px com scale 1.5) e ícones maiores,
        // para o dedo acertar o nó certo; no desktop a linha continua
        // com 48 px. A área clicável é a linha inteira (TreeNode com
        // SpanAvailWidth), então a altura da linha é o alvo de toque.
        // A árvore só é desenhada com cena aberta (path não vazio),
        // por isso a cena é criada pelo fluxo do app e a raiz do
        // teste (com a água) é recolocada em seguida.
        editor.GetFunctions().CreateNewScene3D("Cena3D.shcn");
        editor.GetFunctions().SetRootNode(root);
        editor.GetFunctions().SelectNode(water->id);
        editor.SetMobilePanel(EditorMobilePanel::Scene);
        ImGuiSoftwareRenderer::SetScaleFactor(1.5f);
        RenderFrame(editor, 390, 844);
        assert(editor.GetLastSceneTreeRowHeight() >= 96.0f * 1.5f - 0.01f);
        ImGuiSoftwareRenderer::SetScaleFactor(1.0f);
        RenderFrame(editor, 390, 844);
        assert(editor.GetLastSceneTreeRowHeight() >= 48.0f - 0.01f);
        assert(editor.GetLastSceneTreeRowHeight() < 96.0f);
        editor.SetMobilePanel(EditorMobilePanel::None);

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
