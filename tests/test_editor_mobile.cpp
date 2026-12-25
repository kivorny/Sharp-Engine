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
#include <thread>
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
        ("sharp-sky-settings-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(testProjectPath);
    {
        std::ofstream projectFile(testProjectPath / "project.sharp");
        projectFile << "name=SkySettingsTest\n";
    }

    Sharp::Functions::EditorFunctions skySettingsEditor;
    assert(skySettingsEditor.LoadProject(testProjectPath.string()));
    auto skySettings = skySettingsEditor.GetSky3DSettings();
    skySettings.sunGlare = 1.3f;
    skySettingsEditor.UpdateSky3DSettings(skySettings);
    assert(skySettingsEditor.SaveProject());

    Sharp::Functions::EditorFunctions savedSettingsEditor;
    assert(savedSettingsEditor.LoadProject(testProjectPath.string()));
    assert(std::abs(savedSettingsEditor.GetSky3DSettings().sunGlare - 1.3f) < 0.001f);

    const auto scenePath = testProjectPath / "scene.sharp";
    std::ifstream sceneInput(scenePath);
    const std::string sceneText((std::istreambuf_iterator<char>(sceneInput)),
                                std::istreambuf_iterator<char>());
    const size_t skyStart = sceneText.rfind("SKY2 ");
    const size_t skyEnd = sceneText.find('\n', skyStart);
    assert(skyStart != std::string::npos && skyEnd != std::string::npos);
    const size_t skyNodeStart = sceneText.rfind("NODE ", skyStart);
    const size_t skyNodeEnd = sceneText.find('\n', skyNodeStart);
    assert(skyNodeStart != std::string::npos && skyNodeEnd != std::string::npos);
    std::istringstream skyNodeHeader(
        sceneText.substr(skyNodeStart, skyNodeEnd - skyNodeStart));
    std::string nodeTag, skyType;
    uint32_t skyNodeId = 0, skyParentId = 0;
    skyNodeHeader >> nodeTag >> skyNodeId >> skyParentId >> skyType;
    assert(nodeTag == "NODE" && skyType == "Sky3D");
    assert(skyParentId != skyNodeId);
    std::istringstream skyLine(sceneText.substr(skyStart, skyEnd - skyStart));
    std::vector<std::string> skyFields;
    skyFields.assign(
        std::istream_iterator<std::string>{skyLine},
        std::istream_iterator<std::string>{});
    assert(skyFields.size() == 36);
    std::ostringstream legacySkyLine;
    legacySkyLine << "SKY ";
    for (size_t i = 1; i <= 13; ++i) legacySkyLine << skyFields[i] << ' ';
    legacySkyLine << "1 0.44 1.25 1200 0.00042 0.0045 0.92 ";
    for (size_t i = 14; i <= 27; ++i) legacySkyLine << skyFields[i] << ' ';
    legacySkyLine << "1 0 1 2 1 1 0.45 1.7 2 1.6 1.2 0.2 ";
    for (size_t i = 28; i < skyFields.size(); ++i)
        legacySkyLine << skyFields[i] << ' ';
    {
        std::ofstream legacyScene(scenePath);
        legacyScene << sceneText.substr(0, skyStart) << legacySkyLine.str()
                    << sceneText.substr(skyEnd)
                    << "NODE 999 " << skyNodeId << " CloudVolume3D LegacyNode\n";
    }
    Sharp::Functions::EditorFunctions legacySettingsEditor;
    assert(legacySettingsEditor.LoadProject(testProjectPath.string()));
    assert(std::abs(legacySettingsEditor.GetSky3DSettings().sunGlare - 1.3f) < 0.001f);
    assert(!Sharp::Functions::EditorTools::FindNodeByType(
        legacySettingsEditor.GetRootNode(), "CloudVolume3D"));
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
        const WorldStreamingSettings settings;
        const auto initialPlan = PlanWorldStreamingRegions(
            Sharp::Math::Vector3{0.0f, 0.0f, 0.0f},
            Sharp::Math::Vector3{0.0f, 0.0f, 1.0f}, settings);
        assert(initialPlan.active.contains(WorldStreamingRegion{0, 0}));
        assert(initialPlan.active.contains(WorldStreamingRegion{0, 2}));
        assert(!initialPlan.active.contains(WorldStreamingRegion{2, 0}));
        assert(initialPlan.prefetch.contains(WorldStreamingRegion{2, 1}));
        assert(initialPlan.prefetch.contains(WorldStreamingRegion{0, 3}));
        assert(!initialPlan.prefetch.contains(WorldStreamingRegion{0, -3}));
        assert(!initialPlan.active.contains(WorldStreamingRegion{0, -3}));
        assert(WorldStreamingRegionForPosition(
                   Sharp::Math::Vector3{-0.1f, 0.0f, -128.1f}, settings.regionSize) ==
               (WorldStreamingRegion{-1, -2}));

        const auto movedPlan = PlanWorldStreamingRegions(
            Sharp::Math::Vector3{640.0f, 0.0f, 0.0f},
            Sharp::Math::Vector3{1.0f, 0.0f, 0.0f}, settings);
        assert(movedPlan.active.contains(WorldStreamingRegion{5, 0}));
        assert(movedPlan.active != initialPlan.active);
    }

    {
        // Streaming por visibilidade: frustum + oclusao + histerese.
        const WorldStreamingSettings settings;
        StreamingCameraView camera;
        camera.position = {0.0f, 0.0f, 0.0f};
        camera.forward = {0.0f, 0.0f, -1.0f};
        const auto boundsAt = [](float x, float y, float z, float r = 1.0f) {
            StreamingObjectBounds b;
            b.center = {x, y, z};
            b.halfExtents = {r, r, r};
            b.radius = r * 1.732f;
            return b;
        };
        // Perto atras da camera: sempre ativo (virada rapida).
        assert(DecideStreamingObjectActive(
            boundsAt(0, 0, 5), 1, camera, settings, false, nullptr, 0, nullptr));
        // Longe atras: dorme.
        assert(!DecideStreamingObjectActive(
            boundsAt(0, 0, 80), 2, camera, settings, true, nullptr, 0, nullptr));
        // Na frente dentro do frustum: ativo; longe demais: dorme.
        assert(DecideStreamingObjectActive(
            boundsAt(0, 0, -100), 3, camera, settings, false, nullptr, 0, nullptr));
        assert(!DecideStreamingObjectActive(
            boundsAt(0, 0, -400), 4, camera, settings, true, nullptr, 0, nullptr));
        // Histerese de distancia: dormindo nao acorda a 285 m,
        // ativo nao dorme a 285 m.
        assert(!DecideStreamingObjectActive(
            boundsAt(0, 0, -285), 5, camera, settings, false, nullptr, 0, nullptr));
        assert(DecideStreamingObjectActive(
            boundsAt(0, 0, -285), 5, camera, settings, true, nullptr, 0, nullptr));
        // Fora do frustum de lado: dorme; grande na borda: ativo.
        assert(!DecideStreamingObjectActive(
            boundsAt(100, 0, -20), 6, camera, settings, true, nullptr, 0, nullptr));
        assert(DecideStreamingObjectActive(
            boundsAt(60, 0, -60, 30.0f), 7, camera, settings, false,
            nullptr, 0, nullptr));
        // Oclusao: parede grande esconde o objeto atras dela.
        StreamingOccluder wall;
        wall.center = {0.0f, 0.0f, -30.0f};
        wall.halfExtents = {10.0f, 10.0f, 1.0f};
        wall.ownerId = 99;
        std::size_t budget = 96;
        assert(!DecideStreamingObjectActive(
            boundsAt(0, 0, -60), 8, camera, settings, true, &wall, 1, &budget));
        // Aparecendo ao lado da parede: ativo.
        assert(DecideStreamingObjectActive(
            boundsAt(25, 0, -60), 9, camera, settings, true, &wall, 1, &budget));
        // Poste fino nao occlui; sem orcamento, fica ativo.
        StreamingOccluder pole;
        pole.center = {0.0f, 0.0f, -30.0f};
        pole.halfExtents = {0.3f, 10.0f, 0.3f};
        pole.ownerId = 98;
        assert(DecideStreamingObjectActive(
            boundsAt(0, 0, -60), 10, camera, settings, true, &pole, 1, &budget));
        std::size_t noBudget = 0;
        assert(DecideStreamingObjectActive(
            boundsAt(0, 0, -60), 11, camera, settings, true, &wall, 1,
            &noBudget));
        // Orcamento de transicoes: acorda o perto primeiro.
        const std::vector<StreamingTransition> transitions{
            {0, false, 200.0f}, {1, true, 50.0f},
            {2, true, 20.0f}, {3, false, 300.0f}};
        const auto selected = SelectStreamingTransitions(transitions, 2);
        assert(selected.size() == 2 && selected[0] == 2 && selected[1] == 1);
        // Persistencia do debug no project.sharp (ida e volta).
        Sharp::Functions::ProjectInfo info;
        info.worldStreaming = true;
        info.worldStreamingDebug = true;
        const auto restored =
            Sharp::Functions::ProjectInfo::FromString(info.Serialize());
        assert(restored.worldStreaming && restored.worldStreamingDebug);
        const auto legacy = Sharp::Functions::ProjectInfo::FromString(
            "name=Antigo\nworldStreaming=1\n");
        assert(legacy.worldStreaming && !legacy.worldStreamingDebug);
    }

    {
        const auto streamingProject = std::filesystem::temp_directory_path() /
            ("sharp-world-streaming-" + std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(streamingProject / "Assets" / "3D");
        {
            std::ofstream projectFile(streamingProject / "project.sharp");
            projectFile << "name=WorldStreamingTest\n";
            projectFile << "worldStreaming=1\n";
            projectFile << "worldStreamingDebug=1\n";
            std::ofstream meshFile(streamingProject / "Assets" / "3D" / "triangle.obj");
            meshFile << "o Triangle\n"
                        "v 0 0 0\n"
                        "v 1 0 0\n"
                        "v 0 1 0\n"
                        "f 1 2 3\n";
            std::ofstream streamedMesh(streamingProject / "Assets" / "3D" / "streamed.obj");
            streamedMesh << "o StreamedTriangle\n"
                            "v 0 0 0\n"
                            "v 1 0 0\n"
                            "v 0 1 0\n"
                            "f 1 2 3\n";
        }

        EditorView streamingEditor;
        assert(streamingEditor.OpenProject(streamingProject.string()));
        streamingEditor.OpenMeshPreviewForTest("Assets/3D/triangle.obj");
        for (int attempt = 0; attempt < 100 &&
             !streamingEditor.IsMeshPreviewLoadedForTest(); ++attempt) {
            RenderFrame(streamingEditor, 640, 480);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        assert(streamingEditor.IsMeshPreviewLoadedForTest());

        streamingEditor.RequestCloseMeshPreview();
        RenderFrame(streamingEditor, 320, 240);
        streamingEditor.GetFunctions().CreateNewScene3D();
        auto streamedModel = streamingEditor.GetFunctions().AddModelToScene(
            "Assets/3D/streamed.obj", {"StreamedTriangle"}, "StreamedModel");
        assert(streamedModel);
        streamingEditor.SetWorkspaceMode(WorkspaceMode::Mode3D);
        for (int attempt = 0; attempt < 120 &&
            !streamingEditor.IsStreamedMeshCachedForTest("Assets/3D/streamed.obj"); ++attempt) {
            RenderFrame(streamingEditor, 320, 240);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        assert(streamingEditor.IsStreamedMeshCachedForTest("Assets/3D/streamed.obj"));
        assert(streamingEditor.GetStreamedMeshBytesForTest() > 0);
        assert(streamingEditor.IsStreamingPositionActiveForTest(
            Sharp::Math::Vector3{0.0f, 0.0f, 0.0f}));
        assert(!streamingEditor.IsStreamingPositionActiveForTest(
            Sharp::Math::Vector3{1024.0f, 0.0f, 0.0f}));

        const auto sceneRoot = streamingEditor.GetFunctions().GetRootNode();
        auto distantNode = std::make_shared<Sharp::Functions::SceneNode>(
            100000, "DistantFocus", "Node3D");
        distantNode->position[0] = 1024.0f;
        sceneRoot->AddChild(distantNode);
        streamingEditor.GetFunctions().SelectNode(distantNode->id);
        streamingEditor.SetCameraPositionForTest(
            Sharp::Math::Vector3{1024.0f, 2.4f, 7.0f});
        RenderFrame(streamingEditor, 320, 240);
        assert(!streamingEditor.IsStreamingPositionActiveForTest(
            Sharp::Math::Vector3{0.0f, 0.0f, 0.0f}));
        // Editando (fora do Play) o streaming nao esconde nem poda:
        // a cena inteira continua visivel/editavel no editor.
        for (int frame = 0; frame < 130; ++frame) {
            RenderFrame(streamingEditor, 320, 240);
        }
        assert(streamingEditor.IsStreamedMeshCachedForTest("Assets/3D/streamed.obj"));
        assert(streamingEditor.GetStreamedMeshBytesForTest() > 0);
        assert(sceneRoot->FindById(streamedModel->id) == streamedModel);
        assert(streamedModel->meshPath == "Assets/3D/streamed.obj");

        streamingEditor.SetCameraPositionForTest(
            Sharp::Math::Vector3{0.0f, 2.4f, 7.0f});
        streamingEditor.GetFunctions().SelectNode(sceneRoot->id);
        for (int attempt = 0; attempt < 120 &&
            !streamingEditor.IsStreamedMeshCachedForTest("Assets/3D/streamed.obj"); ++attempt) {
            RenderFrame(streamingEditor, 320, 240);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        assert(streamingEditor.IsStreamedMeshCachedForTest("Assets/3D/streamed.obj"));
        assert(streamingEditor.GetStreamedMeshBytesForTest() > 0);
        streamingEditor.CloseProject();
        std::filesystem::remove_all(streamingProject);
    }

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

        // Gizmo de transformar no viewport 3D: aparece sobre o nó
        // selecionado (3 alças, uma por eixo), segue a ferramenta
        // escolhida e arrasta o objeto de verdade.
        {
            auto cube = Sharp::Functions::EditorTools::CreateEditorNode3D(
                nextNodeId, "Objeto 3D", "MeshInstance3D");
            assert(cube);
            root->AddChild(cube);
            editor.GetFunctions().SelectNode(cube->id);
            editor.SetWorkspaceMode(WorkspaceMode::Mode3D);
            ImGuiSoftwareRenderer::SetScaleFactor(1.0f);
            RenderFrame(editor, 1280, 800);
            assert(editor.GetLastGizmoHandleCount() == 3);
            const ImVec2 gizmoCenter = editor.GetLastGizmoCenter();
            const ImVec2 vpPos = editor.GetCentralViewportPos();
            const ImVec2 vpSize = editor.GetCentralViewportSize();
            assert(gizmoCenter.x > vpPos.x && gizmoCenter.x < vpPos.x + vpSize.x);
            assert(gizmoCenter.y > vpPos.y && gizmoCenter.y < vpPos.y + vpSize.y);
            editor.SetTransformModeForTest(1);
            RenderFrame(editor, 1280, 800);
            assert(editor.GetTransformMode() == 1);
            assert(editor.GetLastGizmoHandleCount() == 3);
            editor.SetTransformModeForTest(2);
            RenderFrame(editor, 1280, 800);
            assert(editor.GetTransformMode() == 2);
            assert(editor.GetLastGizmoHandleCount() == 3);

            // REGRESSÃO: mover no eixo Z (azul, para frente — encurtado
            // na tela com a câmera padrão). O cubo está na origem, então
            // a ponta da seta Z aparece ~70 px abaixo do centro; arrastar
            // a ponta 60 px para baixo tem que andar o cubo ~1.1 m no
            // eixo Z. Antes, a projeção na tela andava só ~0.83 m e a
            // alça ficava atrás do dedo.
            editor.SetTransformModeForTest(0);
            RenderFrame(editor, 1280, 800);
            const ImVec2 zCenter0 = editor.GetLastGizmoCenter();
            const ImVec2 zTip0 = editor.GetLastGizmoAxisTip(2);
            const float zLen0 = std::sqrt((zTip0.x - zCenter0.x) * (zTip0.x - zCenter0.x) +
                                          (zTip0.y - zCenter0.y) * (zTip0.y - zCenter0.y));
            assert(zLen0 > 20.0f);
            const ImVec2 zDir0((zTip0.x - zCenter0.x) / zLen0, (zTip0.y - zCenter0.y) / zLen0);
            Sharp::Input::Input::SetMousePosition(
                Sharp::Math::Vector2{zTip0.x, zTip0.y});
            Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, true);
            RenderFrame(editor, 1280, 800);
            assert(editor.IsGizmoDragging());
            Sharp::Input::Input::SetMousePosition(
                Sharp::Math::Vector2{zTip0.x + zDir0.x * 60.0f, zTip0.y + zDir0.y * 60.0f});
            RenderFrame(editor, 1280, 800);
            Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, false);
            RenderFrame(editor, 1280, 800);
            assert(!editor.IsGizmoDragging());
            assert(cube->position[2] > 0.95f && cube->position[2] < 1.25f);
            assert(std::abs(cube->position[0]) < 0.03f);
            assert(std::abs(cube->position[1]) < 0.03f);
            // Volta para a origem, para os testes seguintes (mover X,
            // escalar, rotacionar) partirem do estado conhecido.
            cube->position[2] = 0.0f;
            RenderFrame(editor, 1280, 800);

            // Arrastar a ponta do eixo X (mover): o cubo anda para o lado.
            editor.SetTransformModeForTest(0);
            RenderFrame(editor, 1280, 800);
            const ImVec2 xTip = editor.GetLastGizmoAxisTip(0);
            assert(xTip.x > gizmoCenter.x + 20.0f);
            const float startX = cube->position[0];
            Sharp::Input::Input::SetMousePosition(
                Sharp::Math::Vector2{xTip.x, xTip.y});
            Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, true);
            RenderFrame(editor, 1280, 800);
            assert(editor.IsGizmoDragging());
            Sharp::Input::Input::SetMousePosition(
                Sharp::Math::Vector2{xTip.x + 60.0f, xTip.y});
            RenderFrame(editor, 1280, 800);
            Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, false);
            RenderFrame(editor, 1280, 800);
            assert(!editor.IsGizmoDragging());
            assert(cube->position[0] > startX + 0.4f);
            assert(cube->position[0] < startX + 1.6f);
            assert(std::abs(cube->position[1]) < 0.01f);

            // Arrastar a ponta do eixo X (escalar): o cubo cresce.
            editor.SetTransformModeForTest(2);
            RenderFrame(editor, 1280, 800);
            const ImVec2 xTipScale = editor.GetLastGizmoAxisTip(0);
            const float startScaleX = cube->scale[0];
            Sharp::Input::Input::SetMousePosition(
                Sharp::Math::Vector2{xTipScale.x, xTipScale.y});
            Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, true);
            RenderFrame(editor, 1280, 800);
            assert(editor.IsGizmoDragging());
            Sharp::Input::Input::SetMousePosition(
                Sharp::Math::Vector2{xTipScale.x + 60.0f, xTipScale.y});
            RenderFrame(editor, 1280, 800);
            Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, false);
            RenderFrame(editor, 1280, 800);
            assert(cube->scale[0] > startScaleX * 1.1f);
            assert(cube->scale[0] < startScaleX * 1.5f);

            // Arrastar o anel (rotacionar): o cubo gira. O topo do anel
            // fica a um raio da ponta do eixo X (o anel de frente tem o
            // mesmo raio do gizmo na tela).
            // REGRESSÃO: agarrar o topo do círculo visível (anel Z) tem
            // que girar no eixo Z e no sentido do dedo — arrastar para
            // a direita (horário na tela) gira Z NEGATIVO. Antes, o
            // empate na distância medida na tela era ganho pelo anel X
            // (de lado) e o ângulo medido ao redor do centro invertia
            // o giro: o cubo girava +17° no eixo errado.
            editor.SetTransformModeForTest(1);
            RenderFrame(editor, 1280, 800);
            const ImVec2 ringCenter = editor.GetLastGizmoCenter();
            const float ringRadius = std::abs(editor.GetLastGizmoAxisTip(0).x - ringCenter.x);
            assert(ringRadius > 50.0f);
            const ImVec2 ringTop(ringCenter.x, ringCenter.y - ringRadius);
            Sharp::Input::Input::SetMousePosition(
                Sharp::Math::Vector2{ringTop.x, ringTop.y});
            Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, true);
            RenderFrame(editor, 1280, 800);
            assert(editor.IsGizmoDragging());
            Sharp::Input::Input::SetMousePosition(
                Sharp::Math::Vector2{ringTop.x + 120.0f, ringTop.y});
            RenderFrame(editor, 1280, 800);
            Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, false);
            RenderFrame(editor, 1280, 800);
            assert(cube->rotation[2] < -5.0f);
            assert(std::abs(cube->rotation[0]) < 1.5f);
            assert(std::abs(cube->rotation[1]) < 1.5f);
            assert(std::abs(cube->position[0] - (startX + 0.95f)) < 0.6f);

            // REGRESSÃO: mover o filho de um pai rotacionado (yaw 90°) e
            // escalado (2x) — o delta do mundo tem que voltar para o
            // espaço local com rotação E escala do pai. Antes só a
            // rotação era corrigida: o filho andava o dobro no local.
            {
                auto parent = Sharp::Functions::EditorTools::CreateEditorNode3D(
                    nextNodeId, "Grupo", "Node3D");
                assert(parent);
                parent->rotation[1] = 90.0f;
                parent->scale[0] = 2.0f;
                parent->scale[1] = 2.0f;
                parent->scale[2] = 2.0f;
                root->AddChild(parent);
                auto child = Sharp::Functions::EditorTools::CreateEditorNode3D(
                    nextNodeId, "Filho", "MeshInstance3D");
                assert(child);
                parent->AddChild(child);
                editor.GetFunctions().SelectNode(child->id);
                editor.SetTransformModeForTest(0);
                RenderFrame(editor, 1280, 800);
                assert(editor.GetLastGizmoHandleCount() == 3);
                const ImVec2 childCenter = editor.GetLastGizmoCenter();
                const ImVec2 childXTip = editor.GetLastGizmoAxisTip(0);
                // O filho está na origem do mundo (pai na origem): o
                // centro do gizmo é o centro da tela do viewport.
                assert(std::abs(childXTip.x - childCenter.x) > 50.0f);
                Sharp::Input::Input::SetMousePosition(
                    Sharp::Math::Vector2{childXTip.x, childXTip.y});
                Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, true);
                RenderFrame(editor, 1280, 800);
                assert(editor.IsGizmoDragging());
                Sharp::Input::Input::SetMousePosition(
                    Sharp::Math::Vector2{childXTip.x + 60.0f, childXTip.y});
                RenderFrame(editor, 1280, 800);
                Sharp::Input::Input::SetMouseButtonState(Sharp::Input::MouseButton::Left, false);
                RenderFrame(editor, 1280, 800);
                assert(!editor.IsGizmoDragging());
                // 60 px no mundo viram 60 * metros-por-pixel no eixo X
                // do mundo; no local do filho (yaw 90° + escala 2) isso
                // é metade no eixo Z local, e zero em X e Y.
                const float camDist = editor.GetCameraPosition().Length();
                const float vpH = editor.GetCentralViewportSize().y;
                const float expectedLocalZ =
                    60.0f * (2.0f * camDist * 0.57735027f / vpH) / 2.0f;
                assert(std::abs(child->position[2] - expectedLocalZ) < 0.08f);
                assert(std::abs(child->position[0]) < 0.03f);
                assert(std::abs(child->position[1]) < 0.03f);
                // Esconde o grupo de teste: sem isso os dois cubos a mais
                // ficariam na frente da água e o teste de pixels visíveis
                // da água no fim do arquivo falharia.
                parent->visible = false;
                editor.GetFunctions().SelectNode(cube->id);
            }

            // Com um nó sem transform (a raiz Cena3D), o gizmo some.
            editor.GetFunctions().SelectNode(root->id);
            RenderFrame(editor, 1280, 800);
            assert(editor.GetLastGizmoHandleCount() == 0);
            editor.GetFunctions().SelectNode(cube->id);
        }

        // Modal "Opções do Nó" no celular: abre com todos os rótulos
        // legíveis e sem precisar rolar (antes, o padding da árvore
        // vazava para o modal e o texto dos botões saía cortado).
        {
            editor.GetFunctions().SelectNode(water->id);
            editor.SetMobilePanel(EditorMobilePanel::Scene);
            ImGuiSoftwareRenderer::SetScaleFactor(1.5f);
            RenderFrame(editor, 390, 844);
            editor.OpenSceneNodeActionsForTest(water->id);
            RenderFrame(editor, 390, 844);
            RenderFrame(editor, 390, 844);
            assert(editor.IsSceneNodeActionsPopupOpen());
            assert(editor.GetLastSceneNodeActionsScrollMaxY() <= 0.01f);
            ImGuiSoftwareRenderer::SetScaleFactor(1.0f);
            editor.SetMobilePanel(EditorMobilePanel::None);
        }

        const auto viewportTexture = editor.GetViewportTexture();
        assert(viewportTexture && viewportTexture->IsValid());
        // A água reflete o céu e é renderizada azul-clara, não verde-azulada
        // escura: a banda antiga (r < 90) só pegava uma dezena de pixels e
        // variava com a fase das ondas, então o teste falhava quando a cena
        // ganhava mais nós/frames. Conta pixels azuis (b dominante) na
        // metade de baixo do viewport, onde está a água.
        size_t visiblePreviewPixels = 0;
        for (int y = viewportTexture->GetHeight() / 2; y < viewportTexture->GetHeight(); ++y) {
            for (int x = 0; x < viewportTexture->GetWidth(); ++x) {
                const Sharp::Renderer::Color32 pixel = viewportTexture->GetPixel(x, y);
                if (pixel.b > pixel.r + 20 && pixel.g > pixel.r && pixel.b > 120) {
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
