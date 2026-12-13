#include "Functions/Editor/EditorFunctions.hpp"
#include "Functions/Export/CppProjectExporter.hpp"
#include "Functions/Editor/Tools/2D/Scene2D.hpp"
#include "Functions/Editor/Tools/3D/SceneTools.hpp"
#include "Functions/Main/MainFunctions.hpp"
#include "Engine/Platform/AndroidAssetManager.hpp"
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cmath>
#include <initializer_list>
#include <sstream>
#include <algorithm>

#if defined(SHARP_TEST_FULL_EDITOR)
#include "Interface/Editor/EditorView.hpp"
#include "Interface/Editor/TransformGizmo.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include "Engine/2D/Input/Input.hpp"
#include "Engine/3D/Camera/Camera3D.hpp"
#endif

namespace fs = std::filesystem;
using namespace Sharp;

// Stub fallback for standalone single-command compilation if AndroidAssetManager is not linked
namespace Sharp::Platform {
#if !defined(__ANDROID__)
__attribute__((weak)) bool AndroidAssetManager::ReadAsset(const std::string&, std::vector<uint8_t>&) {
    return false;
}
#endif
}

void CleanTestDir(const std::string& path) {
    std::error_code ec;
    if (fs::exists(path, ec)) {
        fs::remove_all(path, ec);
    }
}

void TestEditorProjectLoadingAndAssets() {
    std::cout << "[Test] Editor Project Loading & Asset Subfolder Navigation..." << std::endl;

    const std::string testDir = "tests/temp_editor_project";
    CleanTestDir(testDir);

    std::string err;
    bool ok = Functions::MainFunctions::CreateNewProject("EditorGame", testDir, &err);
    assert(ok);

    fs::path projPath = fs::path(testDir) / "EditorGame";
    assert(fs::exists(projPath / "Assets" / "3D"));
    assert(fs::exists(projPath / "Assets" / "Images"));
    assert(fs::exists(projPath / "Assets" / "Videos"));
    assert(fs::exists(projPath / "Assets" / "Audio"));
    assert(fs::exists(projPath / "Assets" / "Fonts"));

    // Create sample dummy asset files
    {
        std::ofstream(projPath / "Assets" / "3D" / "hero_model.obj") << "v 0 0 0\n";
        std::ofstream(projPath / "Assets" / "Images" / "texture.png") << "png";
        std::ofstream(projPath / "Assets" / "Audio" / "theme.ogg") << "ogg";
        std::ofstream(projPath / "Assets" / "Fonts" / "roboto.ttf") << "ttf";
        std::ofstream(projPath / "Assets" / "Videos" / "intro.mp4") << "mp4";
    }

    Functions::EditorFunctions editor;
    assert(!editor.IsProjectLoaded());

    // Load Project
    assert(editor.LoadProject(projPath.string()));
    assert(editor.IsProjectLoaded());
    assert(editor.GetCurrentProject().name == "EditorGame");
    assert(editor.GetProjectPath() == fs::absolute(projPath).lexically_normal().string() ||
           editor.GetProjectPath() == projPath.string());

    // Check Asset listing across subfolders
    auto files3D = editor.GetAssetFiles("Assets/3D");
    assert(files3D.size() == 1);
    assert(files3D[0] == "hero_model.obj");

    auto filesImages = editor.GetAssetFiles("Assets/Images");
    assert(filesImages.size() == 1);
    assert(filesImages[0] == "texture.png");

    auto filesAudio = editor.GetAssetFiles("Assets/Audio");
    assert(filesAudio.size() == 1);
    assert(filesAudio[0] == "theme.ogg");

    auto filesFonts = editor.GetAssetFiles("Assets/Fonts");
    assert(filesFonts.size() == 1);
    assert(filesFonts[0] == "roboto.ttf");

    auto filesVideos = editor.GetAssetFiles("Assets/Videos");
    assert(filesVideos.size() == 1);
    assert(filesVideos[0] == "intro.mp4");

    // Check GetDirectoryEntries for folder and file Hub navigation
    auto rootEntries = editor.GetDirectoryEntries("");
    assert(!rootEntries.empty());
    bool foundAssets = false;
    for (const auto& item : rootEntries) {
        if (item.name == "Assets" && item.isDirectory) {
            foundAssets = true;
        }
    }
    assert(foundAssets);

    auto assetEntries = editor.GetDirectoryEntries("Assets");
    assert(!assetEntries.empty());
    bool found3D = false;
    for (const auto& item : assetEntries) {
        if (item.name == "3D" && item.isDirectory) {
            found3D = true;
        }
    }
    assert(found3D);

    auto entries3D = editor.GetDirectoryEntries("Assets/3D");
    assert(entries3D.size() == 1);
    assert(entries3D[0].name == "hero_model.obj");
    assert(!entries3D[0].isDirectory);

    // Close Project
    editor.CloseProject();
    assert(!editor.IsProjectLoaded());
    assert(editor.GetProjectPath().empty());

    CleanTestDir(testDir);
    std::cout << "  ✓ Editor Project Loading & Asset Navigation passed!" << std::endl;
}

void TestEditorSceneHierarchyAndNodes() {
    std::cout << "[Test] Editor Scene Hierarchy (Add, Select, Rename, Duplicate, Remove Nodes)..." << std::endl;

    Functions::EditorFunctions editor;
    auto root = editor.GetRootNode();
    assert(root != nullptr);
    assert(root->name == "SceneRoot");

    // Default scene starts with Sprite2D and MeshInstance3D
    assert(root->children.size() == 2);
    auto selNode = editor.GetSelectedNode();
    assert(selNode != nullptr);

    auto defaultScene3D = Functions::EditorTools::FindCena3DNode(root);
    auto defaultSky = Functions::EditorTools::FindSky3DNode(root);
    assert(defaultScene3D != nullptr);
    assert(defaultSky != nullptr);
    assert(defaultSky->children.size() == 1);
    assert(defaultSky->children[0]->type == Functions::EditorTools::kSun3DType);
    assert(std::abs(defaultSky->children[0]->color[0] - 1.0f) < 0.001f);
    assert(std::abs(defaultSky->children[0]->color[1] - 0.91f) < 0.001f);
    assert(std::abs(defaultSky->children[0]->color[2] - 0.74f) < 0.001f);
    const auto defaultSkySettings = Functions::EditorTools::DefaultSkySettings();
    assert(!defaultSkySettings.enableClouds);
    assert(!defaultSkySettings.enableCirrus);
    assert(std::abs(defaultSkySettings.groundColor.r - 0.36f) < 0.001f);
    assert(std::abs(defaultSkySettings.groundColor.g - 0.43f) < 0.001f);
    assert(std::abs(defaultSkySettings.groundColor.b - 0.52f) < 0.001f);
    assert(std::abs(defaultSkySettings.groundColor.a - 0.55f) < 0.001f);
    const Renderer::Color belowHorizon = Renderer::SampleSky(
        Math::Vector3(0.0f, -1.0f, 0.0f), defaultSkySettings);
    assert(std::abs(belowHorizon.r - defaultSkySettings.horizonColor.r * 0.70f) < 0.01f);
    const auto nodes2D = Functions::EditorTools::GetEditorNodeTemplates2D();
    const auto nodes3D = Functions::EditorTools::GetEditorNodeTemplates3D();
    assert(nodes2D.size() >= 8);
    assert(nodes3D.size() >= 5);
    assert(std::none_of(nodes3D.begin(), nodes3D.end(), [](const auto& node) {
        return std::string(node.type) == "Clouds3D";
    }));
    assert(std::any_of(nodes3D.begin(), nodes3D.end(), [](const auto& node) {
        return std::string(node.type) == Functions::EditorTools::kWater3DType;
    }));
    assert(std::any_of(nodes3D.begin(), nodes3D.end(), [](const auto& node) {
        return std::string(node.type) == Functions::EditorTools::kCloudVolume3DType;
    }));
    uint32_t nextNodeId = 100;
    auto factorySprite = Functions::EditorTools::CreateEditorNode2D(nextNodeId, "Sprite", "Sprite2D");
    assert(factorySprite && factorySprite->type == "Sprite2D");
    auto factoryLight = Functions::EditorTools::CreateEditorNode3D(nextNodeId, "Luz", "Light3D");
    assert(factoryLight && factoryLight->type == "Light3D");
    auto factoryWater = Functions::EditorTools::CreateEditorNode3D(
        nextNodeId, "", Functions::EditorTools::kWater3DType);
    assert(factoryWater && factoryWater->name == Functions::EditorTools::kWater3DName);
    assert(factoryWater->waterWaveHeight > 0.0f);
    assert(factoryWater->waterWaveSpeed > 0.0f);
    assert(factoryWater->waterSpecularIntensity > 1.0f);

    const std::string cloudTestDir = "tests/temp_cloud_volume_persist";
    CleanTestDir(cloudTestDir);
    std::string cloudProjectError;
    assert(Functions::MainFunctions::CreateNewProject(
        "CloudVolumeGame", cloudTestDir, &cloudProjectError));

    Functions::EditorFunctions cloudEditor;
    const fs::path cloudProjectPath = fs::path(cloudTestDir) / "CloudVolumeGame";
    assert(cloudEditor.LoadProject(cloudProjectPath.string()));
    cloudEditor.CreateNewScene3D("CloudVolume.shcn");
    auto cloudSky = cloudEditor.GetSky3DNode();
    assert(cloudSky != nullptr);
    auto cloudVolume = cloudEditor.AddNode(
        cloudSky, "Nuvens", Functions::EditorTools::kCloudVolume3DType);
    assert(cloudVolume != nullptr);
    assert(cloudVolume->hasSkySettings);
    assert(cloudVolume->skyEnableClouds);
    assert(!Functions::EditorTools::CanAddEditorNode3D(
        cloudSky, Functions::EditorTools::kCloudVolume3DType));
    assert(cloudEditor.AddNode(
        cloudSky, "Nuvens duplicadas",
        Functions::EditorTools::kCloudVolume3DType) == nullptr);
    assert(cloudEditor.AddNode(
        cloudEditor.GetRootNode(), "Nuvens fora do céu",
        Functions::EditorTools::kCloudVolume3DType) == nullptr);
    cloudVolume->skyCloudCoverage = 0.73f;
    cloudVolume->skyCloudScale = 0.0012f;
    const auto volumeSettings = cloudEditor.GetSky3DSettings();
    assert(volumeSettings.enableClouds);
    assert(std::abs(volumeSettings.cloudCoverage - 0.73f) < 0.001f);
    assert(std::abs(volumeSettings.cloudScale - 0.0012f) < 0.00001f);
    cloudEditor.StageCurrentScene();
    cloudEditor.CreateNewScene2D("OtherScene.shcn");
    assert(cloudEditor.LoadScene("Scenes/CloudVolume.shcn"));
    const auto loadedCloud = Functions::EditorTools::FindNodeByType(
        cloudEditor.GetSky3DNode(), Functions::EditorTools::kCloudVolume3DType);
    assert(loadedCloud != nullptr);
    assert(loadedCloud->hasSkySettings);
    assert(loadedCloud->skyEnableClouds);
    assert(std::abs(loadedCloud->skyCloudCoverage - 0.73f) < 0.001f);
    assert(std::abs(loadedCloud->skyCloudScale - 0.0012f) < 0.00001f);
    cloudEditor.CloseProject();
    CleanTestDir(cloudTestDir);

    assert(editor.AddNode(root, "SkyInválido", Functions::EditorTools::kSky3DType) == nullptr);
    assert(editor.AddNode(defaultScene3D, "SolInválido", Functions::EditorTools::kSun3DType) == nullptr);

    auto mixedScene3D = editor.AddNode(root, "Cena 2.5D", Functions::EditorTools::kCena3DType);
    assert(mixedScene3D != nullptr);
    assert(mixedScene3D->parent.lock() == root);
    assert(mixedScene3D->children.size() == 1);
    auto mixedSky = mixedScene3D->children.front();
    assert(editor.AddNode(mixedSky, "Clouds3D", "Clouds3D") == nullptr);
    // Add UI and 2D/3D nodes
    auto control = editor.AddNode(root, "HUD", "Control");
    assert(control != nullptr);
    assert(control->type == "Control");

    auto btn = editor.AddNode(control, "StartButton", "Button");
    assert(btn != nullptr);
    assert(btn->type == "Button");

    // Transforms and properties modification
    btn->position[0] = 100.0f;
    btn->position[1] = 50.0f;
    btn->position[2] = 0.0f;
    btn->rotation[2] = 45.0f;
    btn->scale[0] = 2.0f;
    btn->scale[1] = 2.0f;
    btn->scriptPath = "Scripts/StartButton.sharp";
    btn->hasCollision = true;
    btn->isRigidBody = true;
    btn->bodyType = Functions::PhysicsBodyType::Dynamic;
    btn->mass = 2.5f;
    btn->friction = 0.4f;
    btn->bounce = 0.8f;
    btn->collisionShape = 0; // Box
    btn->color[0] = 0.2f;
    btn->color[1] = 0.8f;
    btn->color[2] = 0.4f;
    btn->color[3] = 1.0f;

    assert(btn->position[0] == 100.0f);
    assert(btn->scriptPath == "Scripts/StartButton.sharp");
    assert(btn->hasCollision);
    assert(btn->isRigidBody);
    assert(btn->bodyType == Functions::PhysicsBodyType::Dynamic);
    assert(btn->mass == 2.5f);

    // Rename node test
    assert(editor.RenameNode(btn->id, "PlayButton"));
    assert(btn->name == "PlayButton");

    // Duplicate node test
    auto duplicatedBtn = editor.DuplicateNode(btn->id);
    assert(duplicatedBtn != nullptr);
    assert(duplicatedBtn->name == "PlayButton_Copia");
    assert(duplicatedBtn->type == "Button");
    assert(duplicatedBtn->hasCollision == true);
    assert(duplicatedBtn->isRigidBody == true);
    assert(duplicatedBtn->mass == 2.5f);

    // Add a Node3D under Root
    auto node3d = editor.AddNode(root, "EnemyMesh", "MeshInstance3D");
    assert(node3d != nullptr);
    assert(node3d->name == "EnemyMesh");
    assert(node3d->type == "MeshInstance3D");
    assert(editor.GetSelectedNodeId() == node3d->id);

    // Add a Child to EnemyMesh
    assert(editor.AddNode(node3d, "EnemyLight", "Light3D") == nullptr);
    auto childLight = editor.AddNode(node3d, "EnemyNode", "Node3D");
    assert(childLight != nullptr);
    assert(node3d->children.size() == 1);
    assert(childLight->parent.lock() == node3d);

    // Node selection
    editor.SelectNode(root->id);
    assert(editor.GetSelectedNodeId() == root->id);

    editor.SelectNode(childLight->id);
    assert(editor.GetSelectedNodeId() == childLight->id);

    // Remove child node
    uint32_t lightId = childLight->id;
    bool removed = editor.RemoveNode(lightId);
    assert(removed);
    assert(node3d->children.empty());

    // Root node cannot be removed
    assert(!editor.RemoveNode(root->id));

    auto deleteBranch = editor.AddNode(root, "DeleteBranch", "Node2D");
    auto deletedChild = editor.AddNode(deleteBranch, "DeletedChild", "Node2D");
    editor.SelectNode(deletedChild->id);
    assert(editor.RemoveNode(deleteBranch->id));
    assert(!root->FindById(deleteBranch->id));
    assert(editor.GetSelectedNode() == root);

    auto oldSceneRoot = editor.GetRootNode();
    auto branch = editor.AddNode(oldSceneRoot, "Branch", "Node2D");
    auto branchChild = editor.AddNode(branch, "BranchChild", "Node2D");
    auto branchGrandchild = editor.AddNode(branchChild, "BranchGrandchild", "Node2D");
    const uint32_t oldBranchId = branch->id;
    const uint32_t oldChildId = branchChild->id;
    const uint32_t oldGrandchildId = branchGrandchild->id;
    editor.SelectNode(branchGrandchild->id);

    auto cutBranch = editor.CutNode(branch->id);
    assert(cutBranch == branch);
    assert(!oldSceneRoot->FindById(oldBranchId));
    assert(editor.GetSelectedNode() == oldSceneRoot);

    editor.CreateNewScene2D("OutraCena.shcn");
    auto newSceneRoot = editor.GetRootNode();
    auto destination = editor.AddNode(newSceneRoot, "Destination", "Node2D");
    auto pastedBranch = editor.PasteNode(destination, cutBranch);
    assert(pastedBranch == branch);
    assert(pastedBranch->parent.lock() == destination);
    assert(pastedBranch->children.front()->children.front() == branchGrandchild);
    assert(pastedBranch->id != oldBranchId);
    assert(pastedBranch->children.front()->id != oldChildId);
    assert(pastedBranch->children.front()->children.front()->id != oldGrandchildId);

    std::cout << "  ✓ Editor Scene Hierarchy tests passed!" << std::endl;
}

void TestSunControlsAndTransformGizmoMath() {
    std::cout << "[Test] Sun controls (elevation/azimuth/color/shadow) and gizmo math..." << std::endl;

    // Elevação/azimute <-> direção do sol: ida e volta.
    const float sunCases[][2] = {{51.0f, 40.0f}, {10.0f, 0.0f}, {85.0f, 270.0f}, {30.0f, 359.0f}, {2.0f, 180.0f}};
    for (const auto& c : sunCases) {
        const auto dir = Functions::EditorTools::SunDirectionFromElevationAzimuth(c[0], c[1]);
        assert(std::abs(dir.Length() - 1.0f) < 0.001f);
        float elev = 0.0f, azim = 0.0f;
        Functions::EditorTools::ElevationAzimuthFromDirection(dir, elev, azim);
        assert(std::abs(elev - c[0]) < 0.01f);
        float azimDiff = std::abs(azim - c[1]);
        if (azimDiff > 180.0f) azimDiff = 360.0f - azimDiff;
        assert(azimDiff < 0.01f);
    }
    // Direção padrão do céu: elevação ~51°, azimute ~40°.
    {
        float elev = 0.0f, azim = 0.0f;
        Functions::EditorTools::ElevationAzimuthFromDirection(
            Math::Vector3(0.42f, 0.66f, 0.36f), elev, azim);
        assert(elev > 45.0f && elev < 55.0f);
        assert(azim > 35.0f && azim < 45.0f);
    }

    // Cor do sol e força da sombra: nó <-> settings, ida e volta.
    const auto defaults = Functions::EditorTools::DefaultSkySettings();
    assert(std::abs(defaults.sunColor.r - 1.0f) < 0.001f);
    assert(std::abs(defaults.sunColor.g - 1.0f) < 0.001f);
    assert(std::abs(defaults.sunColor.b - 1.0f) < 0.001f);
    assert(std::abs(defaults.shadowStrength - 1.0f) < 0.001f);
    Functions::SceneNode skyNode(1, "sky3D", Functions::EditorTools::kSky3DType);
    auto custom = defaults;
    custom.sunColor = Renderer::Color(0.5f, 0.6f, 0.7f, 1.0f);
    custom.shadowStrength = 1.7f;
    custom.sunIntensity = 7.5f;
    Functions::EditorTools::ApplySkySettingsToNode(skyNode, custom);
    assert(std::abs(skyNode.skySunColor[0] - 0.5f) < 0.001f);
    assert(std::abs(skyNode.skySunColor[1] - 0.6f) < 0.001f);
    assert(std::abs(skyNode.skySunColor[2] - 0.7f) < 0.001f);
    assert(std::abs(skyNode.skyShadowStrength - 1.7f) < 0.001f);
    const auto back = Functions::EditorTools::SkySettingsFromNode(skyNode);
    assert(std::abs(back.sunColor.r - 0.5f) < 0.001f);
    assert(std::abs(back.sunColor.g - 0.6f) < 0.001f);
    assert(std::abs(back.sunColor.b - 0.7f) < 0.001f);
    assert(std::abs(back.shadowStrength - 1.7f) < 0.001f);
    assert(std::abs(back.sunIntensity - 7.5f) < 0.001f);
    // A cor do sol muda o céu de verdade (amostra na direção do sol).
    const auto lit = Renderer::SampleSky(Math::Vector3(0.42f, 0.66f, 0.36f), back);
    const auto unlit = Renderer::SampleSky(Math::Vector3(0.42f, 0.66f, 0.36f), defaults);
    assert(std::abs(lit.r - unlit.r) > 0.001f || std::abs(lit.g - unlit.g) > 0.001f ||
           std::abs(lit.b - unlit.b) > 0.001f);

    // Gizmo: projeção mundo -> tela, distância a segmento e Euler.
    {
        Camera3D camera;
        camera.position = Math::Vector3(0.0f, 2.4f, 7.0f);
        camera.target = Math::Vector3(0.0f, 2.0f, 0.0f);
        camera.up = Math::Vector3(0.0f, 1.0f, 0.0f);
        camera.aspectRatio = 960.0f / 540.0f;
        camera.fov = 1.04719755f;
        camera.nearPlane = 0.1f;
        camera.farPlane = 1500.0f;
        const auto vp = camera.GetViewProjectionMatrix();
        const auto center = Sharp::Interface::ProjectWorldToViewport(
            Math::Vector3(0.0f, 0.0f, 0.0f), vp, 960.0f, 540.0f);
        assert(!center.behind);
        assert(center.x > 400.0f && center.x < 560.0f);
        assert(center.y > 340.0f && center.y < 470.0f);
        const auto behind = Sharp::Interface::ProjectWorldToViewport(
            Math::Vector3(0.0f, 2.4f, 20.0f), vp, 960.0f, 540.0f);
        assert(behind.behind);
        assert(std::abs(Sharp::Interface::DistancePointToSegment(5.0f, 3.0f, 0.0f, 0.0f, 10.0f, 0.0f) - 3.0f) < 0.001f);
        assert(std::abs(Sharp::Interface::DistancePointToSegment(0.0f, 0.0f, 0.0f, 0.0f, 10.0f, 0.0f)) < 0.001f);
        assert(std::abs(Sharp::Interface::DistancePointToSegment(15.0f, 0.0f, 0.0f, 0.0f, 10.0f, 0.0f) - 5.0f) < 0.001f);
        const float eulerCases[][3] = {{0.0f, 0.0f, 0.0f}, {30.0f, 45.0f, 60.0f}, {-20.0f, 120.0f, 10.0f}, {80.0f, -30.0f, -45.0f}, {10.0f, 10.0f, 10.0f}};
        for (const auto& e : eulerCases) {
            const auto q = Math::Quaternion::FromEuler(
                e[0] * 0.01745329252f, e[1] * 0.01745329252f, e[2] * 0.01745329252f);
            const auto backEuler = Sharp::Interface::EulerDegreesFromQuaternion(q);
            assert(std::abs(backEuler.x - e[0]) < 0.05f);
            assert(std::abs(backEuler.y - e[1]) < 0.05f);
            assert(std::abs(backEuler.z - e[2]) < 0.05f);
        }
    }
    std::cout << "  ✓ Sun controls and gizmo math passed!" << std::endl;
}

void TestSunNodeSyncWithSky() {
    std::cout << "[Test] Sun node <-> sky sync (gizmo/fields agree with elevation/azimuth)..." << std::endl;

    // Rotação do node <-> direção: ida e volta.
    const float cases[][2] = {{51.0f, 40.0f}, {10.0f, 0.0f}, {85.0f, 270.0f}, {30.0f, 359.0f}, {2.0f, 180.0f}};
    for (const auto& c : cases) {
        const auto dir = Functions::EditorTools::SunDirectionFromElevationAzimuth(c[0], c[1]);
        const auto rot = Functions::EditorTools::SunNodeRotationFromDirection(dir);
        float rotDeg[3] = {rot.x, rot.y, rot.z};
        const auto back = Functions::EditorTools::SunDirectionFromNodeRotation(rotDeg);
        assert(std::abs(back.Length() - 1.0f) < 0.001f);
        assert(std::abs(back.x - dir.x) < 0.001f);
        assert(std::abs(back.y - dir.y) < 0.001f);
        assert(std::abs(back.z - dir.z) < 0.001f);
    }

    Functions::SceneNode sky(1, "sky3D", Functions::EditorTools::kSky3DType);
    Functions::EditorTools::ApplySkySettingsToNode(sky, Functions::EditorTools::DefaultSkySettings());
    Functions::SceneNode sun(2, "sun3D", Functions::EditorTools::kSun3DType);

    // Céu -> node: posição na esfera de 10 m, rotação de frente para a cena.
    Functions::EditorTools::ApplySkyToSunNode(sun, sky);
    const Math::Vector3 sunDir(sky.skySunDirection[0], sky.skySunDirection[1], sky.skySunDirection[2]);
    const Math::Vector3 sunPos(sun.position[0], sun.position[1], sun.position[2]);
    assert(std::abs(sunPos.Length() - 10.0f) < 0.001f);
    assert(std::abs(sunPos.Normalized().x - sunDir.Normalized().x) < 0.001f);
    assert(std::abs(sunPos.Normalized().y - sunDir.Normalized().y) < 0.001f);
    assert(std::abs(sunPos.Normalized().z - sunDir.Normalized().z) < 0.001f);
    assert(std::abs(sun.scale[0] - 1.0f) < 0.001f); // disco padrão = 0.045
    const auto backDir = Functions::EditorTools::SunDirectionFromNodeRotation(sun.rotation);
    assert(std::abs(backDir.Normalized().x - sunDir.Normalized().x) < 0.001f);
    assert(std::abs(backDir.Normalized().y - sunDir.Normalized().y) < 0.001f);
    assert(std::abs(backDir.Normalized().z - sunDir.Normalized().z) < 0.001f);

    // Node -> céu: mover o node para cima muda a direção para o zênite.
    sun.position[0] = 0.0f; sun.position[1] = 10.0f; sun.position[2] = 0.0f;
    Functions::EditorTools::ApplySunNodePositionToSky(sun, sky);
    assert(std::abs(sky.skySunDirection[0]) < 0.001f);
    assert(std::abs(sky.skySunDirection[1] - 1.0f) < 0.001f);
    assert(std::abs(sky.skySunDirection[2]) < 0.001f);
    // Posição degenerada (no céu, direção indefinida): não muda nada.
    sun.position[0] = 0.0f; sun.position[1] = 0.0f; sun.position[2] = 0.0f;
    Functions::EditorTools::ApplySunNodePositionToSky(sun, sky);
    assert(std::abs(sky.skySunDirection[1] - 1.0f) < 0.001f);

    // Node -> céu: girar o node aponta o sol para outro lugar.
    const auto targetDir = Functions::EditorTools::SunDirectionFromElevationAzimuth(30.0f, 120.0f);
    const auto targetRot = Functions::EditorTools::SunNodeRotationFromDirection(targetDir);
    sun.rotation[0] = targetRot.x; sun.rotation[1] = targetRot.y; sun.rotation[2] = targetRot.z;
    Functions::EditorTools::ApplySunNodeRotationToSky(sun, sky);
    assert(std::abs(sky.skySunDirection[0] - targetDir.x) < 0.001f);
    assert(std::abs(sky.skySunDirection[1] - targetDir.y) < 0.001f);
    assert(std::abs(sky.skySunDirection[2] - targetDir.z) < 0.001f);

    // Node -> céu: escala vira o tamanho do disco (2x = 0.09).
    sun.scale[0] = 2.0f;
    Functions::EditorTools::ApplySunNodeScaleToSky(sun, sky);
    assert(std::abs(sky.skySunDiscSize - 0.09f) < 0.001f);

    // Convergência: depois de ApplySkyToSunNode, posição, rotação e
    // escala descrevem o mesmo céu — sem briga.
    Functions::EditorTools::ApplySkyToSunNode(sun, sky);
    const Math::Vector3 pos2(sun.position[0], sun.position[1], sun.position[2]);
    assert(std::abs(pos2.Length() - 10.0f) < 0.001f);
    assert(std::abs(sun.scale[0] - 2.0f) < 0.001f);
    const auto dir2 = Functions::EditorTools::SunDirectionFromNodeRotation(sun.rotation);
    assert(std::abs(dir2.Normalized().x - targetDir.x) < 0.001f);
    assert(std::abs(dir2.Normalized().y - targetDir.y) < 0.001f);
    assert(std::abs(dir2.Normalized().z - targetDir.z) < 0.001f);

    std::cout << "  ✓ Sun node <-> sky sync passed!" << std::endl;
}

void TestWaterEffectiveSize() {
    std::cout << "[Test] Water effective size (width/length x node scale)..." << std::endl;

    float w = 0.0f, l = 0.0f;
    Functions::EditorTools::WaterEffectiveSize(20.0f, 20.0f, 1.0f, 1.0f, w, l);
    assert(std::abs(w - 20.0f) < 0.001f && std::abs(l - 20.0f) < 0.001f);
    Functions::EditorTools::WaterEffectiveSize(20.0f, 20.0f, 2.0f, 0.5f, w, l);
    assert(std::abs(w - 40.0f) < 0.001f && std::abs(l - 10.0f) < 0.001f);
    Functions::EditorTools::WaterEffectiveSize(20.0f, 30.0f, 3.0f, 0.25f, w, l);
    assert(std::abs(w - 60.0f) < 0.001f && std::abs(l - 7.5f) < 0.001f);
    // Escala zero ou negativa não some com a água: trava no mínimo.
    Functions::EditorTools::WaterEffectiveSize(20.0f, 30.0f, 0.0f, -1.0f, w, l);
    assert(std::abs(w - 0.2f) < 0.001f && std::abs(l - 0.3f) < 0.001f);

    std::cout << "  ✓ Water effective size passed!" << std::endl;
}

void TestLight3DSaveLoad() {
    std::cout << "[Test] Light3D save/load (.shcn LIGHT record)..." << std::endl;

    const std::string testDir = "tests/temp_light3d_persist";
    CleanTestDir(testDir);

    std::string err;
    assert(Functions::MainFunctions::CreateNewProject("LightGame", testDir, &err));
    fs::path projPath = fs::path(testDir) / "LightGame";

    Functions::EditorFunctions editor;
    assert(editor.LoadProject(projPath.string()));
    editor.CreateNewScene3D("Cena3D.shcn");
    auto cena = editor.GetRootNode();
    assert(cena && cena->type == Functions::EditorTools::kCena3DType);

    auto light = editor.AddNode(cena, "Poste", "Light3D");
    assert(light != nullptr);
    light->lightType = 1;
    light->lightIntensity = 3.5f;
    light->lightColor[0] = 1.0f; light->lightColor[1] = 0.5f; light->lightColor[2] = 0.25f;
    light->lightRange = 12.0f;
    light->lightConeAngle = 30.0f;
    light->position[0] = 2.0f; light->position[1] = 3.0f; light->position[2] = -1.0f;
    auto pointLight = editor.AddNode(cena, "Lâmpada", "Light3D");
    assert(pointLight != nullptr);
    pointLight->lightType = 0;
    pointLight->lightIntensity = 1.5f;

    // Duplicar copia os campos da luz.
    auto copy = editor.DuplicateNode(light->id);
    assert(copy != nullptr);
    assert(copy->lightType == 1);
    assert(std::abs(copy->lightIntensity - 3.5f) < 0.001f);
    assert(std::abs(copy->lightRange - 12.0f) < 0.001f);
    assert(std::abs(copy->lightConeAngle - 30.0f) < 0.001f);
    assert(std::abs(copy->lightColor[1] - 0.5f) < 0.001f);

    // Salvar a cena e carregar de novo: tudo volta.
    assert(editor.SaveCurrentScene());
    const fs::path sceneFile = projPath / "Scenes" / "Cena3D.shcn";
    assert(fs::exists(sceneFile));
    {
        std::ifstream in(sceneFile);
        const std::string serialized((std::istreambuf_iterator<char>(in)),
                                     std::istreambuf_iterator<char>());
        assert(serialized.find("LIGHT") != std::string::npos);
    }
    Functions::EditorFunctions reloaded;
    assert(reloaded.LoadProject(projPath.string()));
    assert(reloaded.LoadScene("Scenes/Cena3D.shcn"));
    auto reloadedRoot = reloaded.GetRootNode();
    assert(reloadedRoot != nullptr);
    auto reloadedLight = Functions::EditorTools::FindNodeByType(reloadedRoot, "Light3D");
    assert(reloadedLight != nullptr);
    assert(reloadedLight->name == "Poste");
    assert(reloadedLight->lightType == 1);
    assert(std::abs(reloadedLight->lightIntensity - 3.5f) < 0.001f);
    assert(std::abs(reloadedLight->lightColor[0] - 1.0f) < 0.001f);
    assert(std::abs(reloadedLight->lightColor[1] - 0.5f) < 0.001f);
    assert(std::abs(reloadedLight->lightColor[2] - 0.25f) < 0.001f);
    assert(std::abs(reloadedLight->lightRange - 12.0f) < 0.001f);
    assert(std::abs(reloadedLight->lightConeAngle - 30.0f) < 0.001f);
    assert(std::abs(reloadedLight->position[0] - 2.0f) < 0.001f);
    assert(std::abs(reloadedLight->position[1] - 3.0f) < 0.001f);

    // Cena antiga sem LIGHT: carrega com os padrões (spot, 2, 8 m, 45°).
    const std::string legacy =
        "# SHARP SCENE FILE\n"
        "NODE 1 0 Cena3D Cena 3D\n"
        "TRANSFORM 0 0 0 0 0 0 1 1 1\n"
        "PROPERTIES 1 0 0 1 1 1 1\n"
        "PHYSICS 1 1 0.5 0 0\n"
        "VISUAL - -\n"
        "SCRIPT -\n"
        "NODE 2 1 Light3D LampadaAntiga\n"
        "TRANSFORM 0 1.5 0 0 0 0 1 1 1\n"
        "PROPERTIES 1 0 0 1 1 1 1\n"
        "PHYSICS 1 1 0.5 0 0\n"
        "VISUAL - -\n"
        "SCRIPT -\n";
    {
        std::ofstream out(projPath / "Scenes" / "Legado.shcn", std::ios::trunc);
        out << legacy;
    }
    Functions::EditorFunctions legacyEditor;
    assert(legacyEditor.LoadProject(projPath.string()));
    assert(legacyEditor.LoadScene("Scenes/Legado.shcn"));
    auto legacyLight = Functions::EditorTools::FindNodeByType(
        legacyEditor.GetRootNode(), "Light3D");
    assert(legacyLight != nullptr);
    assert(legacyLight->lightType == 1);
    assert(std::abs(legacyLight->lightIntensity - 2.0f) < 0.001f);
    assert(std::abs(legacyLight->lightRange - 8.0f) < 0.001f);
    assert(std::abs(legacyLight->lightConeAngle - 45.0f) < 0.001f);

    std::cout << "  ✓ Light3D save/load passed!" << std::endl;
}

void TestTransformGizmoDragMath() {
    std::cout << "[Test] Transform gizmo drag math (ray/plane, not screen projection)..." << std::endl;
    using namespace Sharp::Interface;
    // Câmera padrão do editor: pos (0, 2.4, 7), olhando para a origem.
    Camera3D camera;
    camera.position = Math::Vector3(0.0f, 2.4f, 7.0f);
    camera.target = Math::Vector3(0.0f, 2.4f - 0.159f, 7.0f - 0.987f);
    camera.up = Math::Vector3(0.0f, 1.0f, 0.0f);
    camera.aspectRatio = 1280.0f / 800.0f;
    camera.fov = 1.04719755f;
    camera.nearPlane = 0.1f;
    camera.farPlane = 1500.0f;
    const auto vp = camera.GetViewProjectionMatrix();
    const Math::Vector3 center(0.0f, 0.0f, 0.0f);
    const float distance = (center - camera.position).Length();
    const float gizmoLength = std::clamp(distance * 0.28f, 0.4f, 4.0f);
    const float worldPerPixel = (2.0f * distance * std::tan(camera.fov * 0.5f)) / 800.0f;
    const auto centerScreen = ProjectWorldToViewport(center, vp, 1280.0f, 800.0f);
    assert(!centerScreen.behind);

    // Raio do ponteiro: passa pelo ponto projetado e sai da câmera.
    for (const auto& p : {Math::Vector3(0.0f, 0.0f, 0.0f), Math::Vector3(1.0f, 2.0f, -3.0f),
                          Math::Vector3(-2.0f, 0.5f, 1.0f)}) {
        const auto sp = ProjectWorldToViewport(p, vp, 1280.0f, 800.0f);
        assert(!sp.behind);
        const auto ray = RayFromViewportPoint(sp.x, sp.y, vp, 1280.0f, 800.0f);
        const float along = Math::Vector3::Dot(p - ray.origin, ray.direction);
        assert(along > 0.0f);
        const auto closest = ray.origin + ray.direction * along;
        assert((closest - p).Length() < 0.01f);
        assert((ray.origin - camera.position).Length() < 0.2f);
    }
    // Raio x plano: acerta, é paralelo (não acerta) e plano atrás (não acerta).
    {
        const GizmoRay ray{Math::Vector3(0.0f, 0.0f, 5.0f), Math::Vector3(0.0f, 0.0f, -1.0f)};
        float t = 0.0f;
        assert(IntersectRayPlane(ray, Math::Vector3(0.0f, 0.0f, 0.0f), Math::Vector3(0.0f, 0.0f, 1.0f), t));
        assert(std::abs(t - 5.0f) < 0.001f);
        assert(!IntersectRayPlane(ray, Math::Vector3(0.0f, 0.0f, 0.0f), Math::Vector3(1.0f, 0.0f, 0.0f), t));
        assert(!IntersectRayPlane(ray, Math::Vector3(0.0f, 0.0f, 9.0f), Math::Vector3(0.0f, 0.0f, 1.0f), t));
    }
    // Plano de arraste: contém o eixo, é de frente para a câmera e
    // degenera quando o eixo aponta para a câmera.
    {
        const Math::Vector3 view(0.0f, -0.159f, -0.987f);
        Math::Vector3 normal;
        assert(DragPlaneNormal(Math::Vector3(1.0f, 0.0f, 0.0f), view, normal));
        assert(std::abs(normal.Length() - 1.0f) < 0.001f);
        assert(std::abs(Math::Vector3::Dot(normal, Math::Vector3(1.0f, 0.0f, 0.0f))) < 0.001f);
        assert(!DragPlaneNormal(view, view, normal));
        assert(!DragPlaneNormal(Math::Vector3(0.0f, 0.159f, 0.987f), view, normal));
    }
    // Ângulo no anel: pontos conhecidos do anel Z.
    {
        const Math::Vector3 zAxis(0.0f, 0.0f, 1.0f);
        const float r = gizmoLength;
        assert(std::abs(RingAngle(Math::Vector3(r, 0.0f, 0.0f), center, zAxis) - 3.14159265f) < 0.01f);
        assert(std::abs(RingAngle(Math::Vector3(0.0f, r, 0.0f), center, zAxis) + 1.57079633f) < 0.01f);
        assert(std::abs(RingAngle(Math::Vector3(-r, 0.0f, 0.0f), center, zAxis)) < 0.01f);
        assert(std::abs(RingAngle(Math::Vector3(0.0f, -r, 0.0f), center, zAxis) - 1.57079633f) < 0.01f);
    }

    // REGRESSÃO 1 — mover no eixo Z (encurtado na tela): a alça tem
    // que acompanhar o dedo. Arrastar a ponta do eixo Z 60 px ao longo
    // da direção dele na tela tem que andar o cubo ~0.84 m (o valor
    // medido no plano); a projeção antiga andava só 0.64 m e a ponta
    // ficava ~13 px atrás do dedo — e perto do centro o erro chegava
    // a 3x (a ponta andava 1/3 do dedo).
    {
        const Math::Vector3 zAxis(0.0f, 0.0f, 1.0f);
        const auto tip = ProjectWorldToViewport(center + zAxis * gizmoLength, vp, 1280.0f, 800.0f);
        assert(!tip.behind);
        const float dx = tip.x - centerScreen.x, dy = tip.y - centerScreen.y;
        const float len = std::sqrt(dx * dx + dy * dy);
        assert(len > 20.0f); // a ponta aparece na tela
        const float ux = dx / len, uy = dy / len;
        Math::Vector3 normal;
        const Math::Vector3 view = (camera.target - camera.position).Normalized();
        assert(DragPlaneNormal(zAxis, view, normal));
        const auto ray0 = RayFromViewportPoint(tip.x, tip.y, vp, 1280.0f, 800.0f);
        const auto ray1 = RayFromViewportPoint(tip.x + ux * 60.0f, tip.y + uy * 60.0f, vp, 1280.0f, 800.0f);
        float t0 = 0.0f, t1 = 0.0f;
        assert(IntersectRayPlane(ray0, center, normal, t0));
        assert(IntersectRayPlane(ray1, center, normal, t1));
        const auto h0 = ray0.origin + ray0.direction * t0;
        const auto h1 = ray1.origin + ray1.direction * t1;
        const float axisDelta = AxisParameter(h1, center, zAxis) - AxisParameter(h0, center, zAxis);
        // O método antigo (60 px * metros-por-pixel) dava 0.64 m.
        assert(axisDelta > 0.75f && axisDelta < 0.95f);
        assert(axisDelta > 60.0f * worldPerPixel * 1.2f);
        // E a ponta termina embaixo do dedo: projetar o ponto final
        // tem que dar o pixel do mouse.
        const auto endScreen = ProjectWorldToViewport(center + zAxis * (gizmoLength + axisDelta), vp, 1280.0f, 800.0f);
        assert(std::abs(endScreen.x - (tip.x + ux * 60.0f)) < 2.0f);
        assert(std::abs(endScreen.y - (tip.y + uy * 60.0f)) < 2.0f);
    }

    // REGRESSÃO 2 — agarrar o anel: no topo do círculo visível (anel
    // Z), o anel X (de lado) e o Y não podem ganhar. Antes, a
    // distância era medida na tela e os três anéis passavam pelo
    // ponto — o empate era ganho pelo eixo X e o cubo girava no eixo
    // errado.
    {
        const auto xTip = ProjectWorldToViewport(center + Math::Vector3(1.0f, 0.0f, 0.0f) * gizmoLength,
                                                 vp, 1280.0f, 800.0f);
        const float ringR = std::abs(xTip.x - centerScreen.x);
        const auto ray = RayFromViewportPoint(centerScreen.x, centerScreen.y - ringR, vp, 1280.0f, 800.0f);
        float bestDist = 1e9f;
        int bestAxis = -1;
        for (int axis = 0; axis < 3; ++axis) {
            const Math::Vector3 a = axis == 0 ? Math::Vector3(1.0f, 0.0f, 0.0f)
                                  : axis == 1 ? Math::Vector3(0.0f, 1.0f, 0.0f)
                                              : Math::Vector3(0.0f, 0.0f, 1.0f);
            float t = 0.0f;
            if (!IntersectRayPlane(ray, center, a, t)) continue; // anel de lado: não pega
            const auto hit = ray.origin + ray.direction * t;
            const float d = std::abs((hit - center).Length() - gizmoLength);
            if (d < bestDist) { bestDist = d; bestAxis = axis; }
        }
        assert(bestAxis == 2); // o anel Z, o círculo que se vê na tela
        assert(bestDist < 0.05f);
    }

    // REGRESSÃO 3 — girar o anel: arrastar o topo do anel Z para a
    // direita (sentido horário na tela) tem que girar o cubo no
    // sentido horário, ou seja, rotação Z NEGATIVA. O método antigo
    // (ângulo do mouse ao redor do centro, com Y da tela para baixo)
    // dava +17° — o cubo girava ao contrário do dedo.
    {
        const Math::Vector3 zAxis(0.0f, 0.0f, 1.0f);
        const auto xTip = ProjectWorldToViewport(center + Math::Vector3(1.0f, 0.0f, 0.0f) * gizmoLength,
                                                 vp, 1280.0f, 800.0f);
        const float ringR = std::abs(xTip.x - centerScreen.x);
        const auto ray0 = RayFromViewportPoint(centerScreen.x, centerScreen.y - ringR, vp, 1280.0f, 800.0f);
        const auto ray1 = RayFromViewportPoint(centerScreen.x + 60.0f, centerScreen.y - ringR, vp, 1280.0f, 800.0f);
        float t0 = 0.0f, t1 = 0.0f;
        assert(IntersectRayPlane(ray0, center, zAxis, t0));
        assert(IntersectRayPlane(ray1, center, zAxis, t1));
        const auto h0 = ray0.origin + ray0.direction * t0;
        const auto h1 = ray1.origin + ray1.direction * t1;
        const float delta = RingAngle(h1, center, zAxis) - RingAngle(h0, center, zAxis);
        assert(delta < -0.15f && delta > -0.45f); // ~-16°: horário, no eixo certo
        // O método antigo dava +17° (sinal trocado) para o mesmo arraste.
        const float oldStart = std::atan2(-ringR, 0.0f);
        const float oldEnd = std::atan2(-ringR, 60.0f);
        assert(oldEnd - oldStart > 0.25f);
    }

    std::cout << "  ✓ Transform gizmo drag math passed!" << std::endl;
}

void TestAddModelToScene() {
    std::cout << "[Test] Add model to selected scene (Objeto 3D + parts)..." << std::endl;

    // 1. Com cena 3D aberta: o modelo entra nela, como "Objeto 3D",
    // com um filho por parte do arquivo.
    {
        Functions::EditorFunctions editor;
        editor.CreateNewScene3D("Cena3D.shcn");
        auto cena = editor.GetRootNode();
        assert(cena && cena->type == Functions::EditorTools::kCena3DType);

        auto root = editor.AddModelToScene(
            "Assets/3D/sasuke.obj", {"Corpo", "Cabeca", "Armature"}, "sasuke");
        assert(root);
        assert(root->type == "MeshInstance3D");
        assert(root->name == "sasuke");
        assert(root->meshPath == "Assets/3D/sasuke.obj");
        assert(root->meshPartIndex == Functions::kMeshPartGroupOnly);
        assert(root->parent.lock() == cena);
        assert(root->children.size() == 3);
        assert(root->children[0]->name == "Corpo");
        assert(root->children[0]->type == "MeshInstance3D");
        assert(root->children[0]->meshPath == "Assets/3D/sasuke.obj");
        assert(root->children[0]->meshPartIndex == 0);
        assert(root->children[1]->name == "Cabeca");
        assert(root->children[1]->meshPartIndex == 1);
        // Grupo "Armature" vira filho "Esqueleto" (.obj não tem ossos).
        assert(root->children[2]->name == "Esqueleto");
        assert(root->children[2]->meshPartIndex == 2);
        // O raiz fica selecionado e entra na escala original, na origem.
        assert(editor.GetSelectedNode() == root);
        assert(root->position[0] == 0.0f && root->position[1] == 0.0f);
        assert(root->scale[0] == 1.0f && root->scale[1] == 1.0f);
        assert(root->rotation[1] == 0.0f);

    }

    // 1b. Salvar e recarregar preserva a hierarquia e o MESHPART.
    {
        const std::string testDir = "tests/temp_add_model_project";
        CleanTestDir(testDir);
        std::string err;
        assert(Functions::MainFunctions::CreateNewProject("AddModelGame", testDir, &err));
        const fs::path projPath = fs::path(testDir) / "AddModelGame";

        Functions::EditorFunctions saved;
        assert(saved.LoadProject(projPath.string()));
        saved.CreateNewScene3D("Cena3D.shcn");
        auto savedRoot = saved.AddModelToScene(
            "Assets/3D/sasuke.obj", {"Corpo", "Cabeca", "Armature"}, "sasuke");
        assert(savedRoot);
        assert(saved.SaveCurrentScene());

        std::ifstream savedFile(projPath / "Scenes" / "Cena3D.shcn");
        const std::string serialized((std::istreambuf_iterator<char>(savedFile)),
                                     std::istreambuf_iterator<char>());
        assert(serialized.find("MESHPART -2") != std::string::npos);
        assert(serialized.find("MESHPART 0") != std::string::npos);
        assert(serialized.find("MESHPART 2") != std::string::npos);

        Functions::EditorFunctions reloaded;
        assert(reloaded.LoadProject(projPath.string()));
        assert(reloaded.LoadScene("Scenes/Cena3D.shcn"));
        auto reloadedRoot = reloaded.GetRootNode()->FindById(savedRoot->id);
        assert(reloadedRoot);
        assert(reloadedRoot->children.size() == 3);
        assert(reloadedRoot->children[2]->name == "Esqueleto");
        assert(reloadedRoot->children[2]->meshPartIndex == 2);
        assert(reloadedRoot->meshPartIndex == Functions::kMeshPartGroupOnly);
        CleanTestDir(testDir);
    }

    // 2. Com uma única parte: sem filhos, o raiz desenha o mesh inteiro.
    {
        Functions::EditorFunctions editor;
        editor.CreateNewScene3D("Cena3D.shcn");
        auto root = editor.AddModelToScene("Assets/3D/caixa.obj", {"Modelo"}, "caixa");
        assert(root && root->children.empty());
        assert(root->meshPartIndex == Functions::kMeshPartWhole);
        assert(root->meshPath == "Assets/3D/caixa.obj");
    }

    // 3. Sem nenhuma Cena3D (só cena 2D): cria uma cena 3D nova.
    {
        Functions::EditorFunctions editor;
        editor.CreateNewScene2D("Cena2D.shcn");
        assert(!editor.HasCena3D());
        auto root = editor.AddModelToScene(
            "Assets/3D/sasuke.obj", {"Corpo", "Cabeca"}, "sasuke");
        assert(root);
        assert(editor.HasCena3D());
        assert(editor.GetRootNode()->type == Functions::EditorTools::kCena3DType);
        assert(!editor.GetCurrentScenePath().empty());
        assert(root->parent.lock() == editor.GetRootNode());
    }

    // 4. Argumentos inválidos não alteram nada na cena.
    {
        Functions::EditorFunctions editor;
        editor.CreateNewScene3D("Cena3D.shcn");
        const size_t before = editor.GetRootNode()->children.size();
        assert(editor.AddModelToScene("", {"A"}, "x") == nullptr);
        assert(editor.AddModelToScene("Assets/3D/x.obj", {"A"}, "") == nullptr);
        assert(editor.GetRootNode()->children.size() == before);
    }

    std::cout << "  ✓ Add model to scene tests passed!" << std::endl;
}

void TestEditorScenePersistence() {
    std::cout << "[Test] Editor Scene Persistence (Save/Load scene.sharp)..." << std::endl;

    const std::string testDir = "tests/temp_scene_persist";
    CleanTestDir(testDir);

    std::string err;
    bool ok = Functions::MainFunctions::CreateNewProject("PersistGame", testDir, &err);
    assert(ok);

    fs::path projPath = fs::path(testDir) / "PersistGame";

    {
        Functions::EditorFunctions editor;
        assert(editor.LoadProject(projPath.string()));

        // Check default scene.sharp created
        assert(fs::exists(projPath / "scene.sharp"));

        // Add custom nodes and alter properties
        auto root = editor.GetRootNode();
        assert(editor.AddNode(root, "InvalidWater", Functions::EditorTools::kWater3DType) == nullptr);
        auto customLight = editor.AddNode(root, "SunLight", "Light3D");
        customLight->position[0] = 10.0f;
        customLight->position[1] = 25.0f;
        customLight->position[2] = -5.0f;
        customLight->rotation[0] = 15.0f;
        customLight->scale[0] = 1.5f;
        customLight->scriptPath = "Scripts/LightController.sharp";
        customLight->hasCollision = false;
        customLight->isRigidBody = false;

        auto playerRigid = editor.AddNode(root, "PlayerBody", "RigidBody2D");
        playerRigid->hasCollision = true;
        playerRigid->isRigidBody = true;
        playerRigid->bodyType = Functions::PhysicsBodyType::Dynamic;
        playerRigid->mass = 4.2f;
        playerRigid->friction = 0.6f;
        playerRigid->bounce = 0.2f;
        playerRigid->color[0] = 0.9f;
        playerRigid->color[1] = 0.1f;
        playerRigid->color[2] = 0.2f;

        auto scene3D = editor.AddNode(root, "Cena3D", Functions::EditorTools::kCena3DType);
        const auto compatibleSceneNodes = Functions::EditorTools::GetCompatibleEditorNodeTemplates3D(
            scene3D);
        assert(compatibleSceneNodes.size() == 5);
        assert(std::none_of(compatibleSceneNodes.begin(), compatibleSceneNodes.end(), [](const auto& node) {
            return std::string(node.type) == Functions::EditorTools::kSky3DType ||
                   std::string(node.type) == Functions::EditorTools::kSun3DType;
        }));
        assert(editor.AddNode(scene3D, "Outro céu", Functions::EditorTools::kSky3DType) == nullptr);
        auto water = editor.AddNode(scene3D, Functions::EditorTools::kWater3DName,
                                    Functions::EditorTools::kWater3DType);
        assert(water != nullptr);
        const auto compatibleWaterNodes = Functions::EditorTools::GetCompatibleEditorNodeTemplates3D(
            water);
        assert(compatibleWaterNodes.size() == 2);
        assert(std::all_of(compatibleWaterNodes.begin(), compatibleWaterNodes.end(), [](const auto& node) {
            return std::string(node.type) == "Node3D" || std::string(node.type) == "MeshInstance3D";
        }));
        assert(editor.AddNode(water, "Sol inválido", Functions::EditorTools::kSun3DType) == nullptr);
        assert(editor.AddNode(water, "Câmera inválida", "Camera3D") == nullptr);
        assert(editor.AddNode(water, "Nó espacial", "Node3D") != nullptr);
        const auto sky = scene3D->children.front();
        assert(sky->type == Functions::EditorTools::kSky3DType);
        const auto compatibleSkyNodes = Functions::EditorTools::GetCompatibleEditorNodeTemplates3D(
            sky);
        assert(compatibleSkyNodes.size() == 2);
        assert(std::any_of(compatibleSkyNodes.begin(), compatibleSkyNodes.end(), [](const auto& node) {
            return std::string(node.type) == Functions::EditorTools::kSun3DType;
        }));
        assert(std::any_of(compatibleSkyNodes.begin(), compatibleSkyNodes.end(), [](const auto& node) {
            return std::string(node.type) == Functions::EditorTools::kCloudVolume3DType;
        }));
        assert(editor.AddNode(sky->children.front(), "Filho inválido", "Node2D") == nullptr);
        auto waterNodeParent = editor.AddNode(scene3D, "WaterNode", "Node3D");
        auto childWater = editor.AddNode(waterNodeParent, Functions::EditorTools::kWater3DName,
                                         Functions::EditorTools::kWater3DType);
        assert(childWater != nullptr);
        water->waterColor[0] = 0.12f;
        water->waterColor[1] = 0.48f;
        water->waterColor[2] = 0.72f;
        water->waterColor[3] = 0.65f;
        water->waterWaveSpeed = 1.7f;
        water->waterWaveHeight = 0.23f;
        water->waterShallowColor[0] = 0.31f;
        water->waterShallowColor[3] = 0.58f;
        water->waterDeepColor[2] = 0.41f;
        water->waterWaveScale = 1.8f;
        water->waterChoppiness = 0.62f;
        water->waterSpecularIntensity = 2.4f;
        water->waterFlow[0] = 1.25f;
        water->waterFlow[2] = -0.75f;
        water->waterFoamIntensity = 1.35f;
        water->waterDensity = 1.1f;
        water->waterWidth = 45.0f;
        water->waterLength = 62.0f;

        assert(editor.SaveProject());
        editor.CloseProject();
    }

    // Reload project in a new EditorFunctions instance
    {
        Functions::EditorFunctions editor;
        assert(editor.LoadProject(projPath.string()));
        auto root = editor.GetRootNode();
        assert(root != nullptr);

        bool foundLight = false;
        bool foundPlayer = false;

        for (const auto& child : root->children) {
            if (child->name == "SunLight") {
                foundLight = true;
                assert(child->type == "Light3D");
                assert(child->position[0] == 10.0f);
                assert(child->position[1] == 25.0f);
                assert(child->position[2] == -5.0f);
                assert(child->rotation[0] == 15.0f);
                assert(child->scale[0] == 1.5f);
                assert(child->scriptPath == "Scripts/LightController.sharp");
            } else if (child->name == "PlayerBody") {
                foundPlayer = true;
                assert(child->type == "RigidBody2D");
                assert(child->hasCollision == true);
                assert(child->isRigidBody == true);
                assert(child->bodyType == Functions::PhysicsBodyType::Dynamic);
                assert(std::abs(child->mass - 4.2f) < 0.01f);
                assert(std::abs(child->color[0] - 0.9f) < 0.01f);
            }
        }
        assert(foundLight);
        assert(foundPlayer);
        auto water = Functions::EditorTools::FindNodeByType(
            root, Functions::EditorTools::kWater3DType);
        assert(water != nullptr);
        assert(water->name == Functions::EditorTools::kWater3DName);
        assert(std::abs(water->waterColor[0] - 0.12f) < 0.001f);
        assert(std::abs(water->waterColor[3] - 0.65f) < 0.001f);
        assert(std::abs(water->waterWaveSpeed - 1.7f) < 0.001f);
        assert(std::abs(water->waterWaveHeight - 0.23f) < 0.001f);
        assert(std::abs(water->waterShallowColor[0] - 0.31f) < 0.001f);
        assert(std::abs(water->waterShallowColor[3] - 0.58f) < 0.001f);
        assert(std::abs(water->waterDeepColor[2] - 0.41f) < 0.001f);
        assert(std::abs(water->waterWaveScale - 1.8f) < 0.001f);
        assert(std::abs(water->waterChoppiness - 0.62f) < 0.001f);
        assert(std::abs(water->waterSpecularIntensity - 2.4f) < 0.001f);
        assert(std::abs(water->waterFlow[0] - 1.25f) < 0.001f);
        assert(std::abs(water->waterFlow[2] - (-0.75f)) < 0.001f);
        assert(std::abs(water->waterFoamIntensity - 1.35f) < 0.001f);
        assert(std::abs(water->waterDensity - 1.1f) < 0.001f);
        assert(std::abs(water->waterWidth - 45.0f) < 0.001f);
        assert(std::abs(water->waterLength - 62.0f) < 0.001f);
    }

    CleanTestDir(testDir);
    std::cout << "  ✓ Editor Scene Persistence tests passed!" << std::endl;
}

void TestEditorScriptManagement() {
    std::cout << "[Test] Editor Script Loading, Saving, and Creation on Disk..." << std::endl;

    const std::string testDir = "tests/temp_script_mgmt";
    CleanTestDir(testDir);

    std::string err;
    assert(Functions::MainFunctions::CreateNewProject("ScriptGame", testDir, &err));
    fs::path projPath = fs::path(testDir) / "ScriptGame";

    Functions::EditorFunctions editor;
    assert(editor.LoadProject(projPath.string()));

    // Create a new script
    const std::string scriptRel = "Scripts/Hero.sharp";
    assert(editor.CreateScriptFile(scriptRel));
    assert(fs::exists(projPath / scriptRel));

    // Load content
    std::string content;
    assert(editor.LoadScriptFile(scriptRel, content));
    assert(content.find("fun OnReady()") != std::string::npos);
    assert(content.find("print(\"Script inicializado!\")") != std::string::npos);

    // Modify and save script
    std::string newCode = "// Custom Hero Implementation\nclass Hero {\n    int health = 100;\n}\n";
    assert(editor.SaveScriptFile(scriptRel, newCode));

    // Reload and verify
    std::string reloaded;
    assert(editor.LoadScriptFile(scriptRel, reloaded));
    assert(reloaded == newCode);

    // Project scripts listing
    auto scripts = editor.GetProjectScripts();
    assert(scripts.size() >= 1);
    bool foundHero = false;
    for (const auto& s : scripts) {
        if (s.find("Hero.sharp") != std::string::npos) {
            foundHero = true;
            break;
        }
    }
    assert(foundHero);

    const std::string shScriptsRel = "Scripts/Gameplay.shscripts";
    assert(editor.CreateScriptFile(shScriptsRel));
    std::string shScriptsContent;
    assert(editor.LoadScriptFile(shScriptsRel, shScriptsContent));
    assert(shScriptsContent.find("fun OnReady()") != std::string::npos);
    scripts = editor.GetProjectScripts();
    assert(std::find(scripts.begin(), scripts.end(), shScriptsRel) != scripts.end());

    editor.CloseProject();
    CleanTestDir(testDir);
    std::cout << "  ✓ Editor Script Management tests passed!" << std::endl;
}

void TestCppProjectExport() {
    std::cout << "[Test] C++ project export..." << std::endl;
    const std::string testDir = "tests/temp_cpp_export";
    CleanTestDir(testDir);
    std::string error;
    assert(Functions::MainFunctions::CreateNewProject("CppExportGame", testDir, &error));
    const fs::path projectPath = fs::path(testDir) / "CppExportGame";

    Functions::EditorFunctions editor;
    assert(editor.LoadProject(projectPath.string()));
    editor.CreateNewScene2D("Cena Principal.shcn");
    auto root = editor.GetRootNode();
    assert(root);
    auto sprite = editor.AddNode(root, "Hero \"One\"", "Sprite2D");
    assert(sprite);
    sprite->position[0] = 4.25f;
    sprite->scriptPath = "Scripts/Main.sharp";
    assert(editor.SaveScriptFile(
        "Scripts/Main.sharp",
        "var message = \"hello\\nworld\"; print(message);"
    ));
    assert(editor.SaveProject());
    editor.CreateNewScene3D("Cena 3D.shcn");
    editor.SetMainScene("Scenes/Cena Principal.shcn");
    assert(editor.SaveProject());

    const fs::path exportPath = fs::path(testDir) / "BuildArtifacts" / "CppExportGame-Linux";
    assert(!Functions::CppProjectExporter::ExportProject(
        projectPath.string(), (projectPath / "Export").string(), &error));
    assert(error.find("fora da pasta do projeto") != std::string::npos);
    assert(!fs::exists(projectPath / "Export"));
    assert(Functions::CppProjectExporter::ExportProject(
        projectPath.string(), exportPath.string(), &error));
    const fs::path generatedPath = exportPath / "GeneratedProject.cpp";
    assert(!fs::exists(projectPath / "Export"));
    std::ifstream generatedFile(generatedPath, std::ios::binary);
    assert(generatedFile.is_open());
    const std::string generated((std::istreambuf_iterator<char>(generatedFile)),
                                std::istreambuf_iterator<char>());
    assert(generated.find("Cena_Principal") != std::string::npos);
    assert(generated.find("Hero \\\"One\\\"") != std::string::npos);
    assert(generated.find("position[0] = 4.25f") != std::string::npos);
    assert(generated.find("skyCloudQuality") != std::string::npos);
    assert(generated.find("RunScript_0_Main") != std::string::npos);
    assert(generated.find("runtime.Run(source, \"Scripts/Main.sharp\")") != std::string::npos);
    std::ifstream generatedHeader(exportPath / "GeneratedProject.hpp");
    const std::string declarations((std::istreambuf_iterator<char>(generatedHeader)),
                                   std::istreambuf_iterator<char>());
    assert(declarations.find("CreateScene_") != std::string::npos);
    assert(declarations.find("RunScript_") != std::string::npos);
    std::ifstream generatedMain(exportPath / "main.cpp", std::ios::binary);
    const std::string appSource((std::istreambuf_iterator<char>(generatedMain)),
                                std::istreambuf_iterator<char>());
    assert(appSource.find("Sharp::Renderer::Window2D::Create") != std::string::npos);
    assert(appSource.find("Sharp::Scripting::Generated::RunScript_") != std::string::npos);
    assert(appSource.find("scenes.push_back(Sharp::GeneratedProject::CreateScene_0_Cena_Principal())") !=
           std::string::npos);
    std::ifstream generatedCMake(exportPath / "CMakeLists.txt", std::ios::binary);
    const std::string cmakeConfiguration(
        (std::istreambuf_iterator<char>(generatedCMake)),
        std::istreambuf_iterator<char>());
    assert(cmakeConfiguration.find("set(CMAKE_CXX_STANDARD 20)") != std::string::npos);

    std::string applicationPath;
    const fs::path fakePlayers = fs::path(testDir) / "players";
    fs::create_directories(fakePlayers);
    {
        std::ofstream fakePlayer(fakePlayers / "SharpPlayer-linux-x86_64", std::ios::binary);
        fakePlayer << "#!/bin/sh\nexit 0\n";
        assert(fakePlayer.good());
    }
    fs::permissions(fakePlayers / "SharpPlayer-linux-x86_64",
                    fs::perms::owner_read | fs::perms::owner_write | fs::perms::owner_exec,
                    fs::perm_options::replace);
    setenv("SHARP_PLAYER_ASSET_DIR", fakePlayers.c_str(), 1);
    assert(Functions::CppProjectExporter::BuildProject(
        projectPath.string(), Functions::ExportPlatform::Linux, exportPath.string(),
        &applicationPath, &error));
    assert(fs::is_regular_file(applicationPath));
    assert(fs::is_regular_file(exportPath.parent_path() / "CppExportGame-Linux.zip"));
    assert(fs::is_regular_file(exportPath / "game" / "Scenes" / "Cena Principal.shcn"));
    const std::string runCommand = "\"" + (exportPath / "run.sh").string() + "\" --headless";
    assert(std::system(runCommand.c_str()) == 0);
    unsetenv("SHARP_PLAYER_ASSET_DIR");
    const fs::path androidExportPath = fs::path(testDir) / "BuildArtifacts" / "AndroidExport";
    assert(!Functions::CppProjectExporter::BuildProject(
        projectPath.string(), Functions::ExportPlatform::Android,
        androidExportPath.string(), nullptr, &error));
    assert(error.find("assinatura") != std::string::npos);
    assert(fs::is_regular_file(androidExportPath / "export.log"));
    const fs::path windowsExportPath = fs::path(testDir) / "BuildArtifacts" / "WindowsExport";
    assert(!Functions::CppProjectExporter::BuildProject(
        projectPath.string(), Functions::ExportPlatform::Windows,
        windowsExportPath.string(), nullptr, &error));
    assert(error.find("SharpPlayer-windows-x64.exe") != std::string::npos);
    assert(fs::is_regular_file(windowsExportPath / "export.log"));

    assert(editor.SaveScriptFile("Scripts/Broken.sharp", "var invalid = ;"));
    assert(!Functions::CppProjectExporter::ExportProject(
        projectPath.string(), exportPath.string(), &error));
    assert(error.find("Scripts/Broken.sharp") != std::string::npos);
    std::ifstream preservedFile(generatedPath, std::ios::binary);
    const std::string preserved((std::istreambuf_iterator<char>(preservedFile)),
                                std::istreambuf_iterator<char>());
    assert(preserved == generated);

    CleanTestDir(testDir);
    std::cout << "  ✓ C++ project export passed!" << std::endl;
}

void TestEditorNewScenesInMemory() {
    std::cout << "[Test] Editor New Scenes in Memory (.shcn, Scenes/)..." << std::endl;

    const std::string testDir = "tests/temp_new_scenes";
    CleanTestDir(testDir);

    std::string err;
    assert(Functions::MainFunctions::CreateNewProject("NewScenesGame", testDir, &err));
    fs::path projPath = fs::path(testDir) / "NewScenesGame";

    Functions::EditorFunctions editor;
    assert(editor.LoadProject(projPath.string()));
    assert(editor.IsProjectLoaded());

    // --- Cena 2D criada apenas na memória ---
    editor.CreateNewScene2D("Cena2D.shcn");
    assert(editor.GetRootNode()->name == "Cena 2D");
    assert(editor.IsCurrentSceneUnsaved());
    assert(editor.GetCurrentScenePath() == "Scenes/Cena2D.shcn");
    // Nenhum arquivo físico gravado no disco antes do salvamento
    assert(!fs::exists(projPath / "Scenes/Cena2D.shcn"));

    // Arquivo listado como não salvo (novo)
    auto newFiles = editor.GetNewUnsavedFiles();
    bool foundCena2D = false;
    for (const auto& f : newFiles) {
        if (f == "Scenes/Cena2D.shcn") {
            foundCena2D = true;
            break;
        }
    }
    assert(foundCena2D);

    // Salvando a cena cria a pasta Scenes/, grava o .shcn e limpa o estado
    assert(editor.SaveCurrentScene());
    assert(fs::exists(projPath / "Scenes"));
    assert(fs::exists(projPath / "Scenes/Cena2D.shcn"));
    assert(!editor.IsCurrentSceneUnsaved());

    newFiles = editor.GetNewUnsavedFiles();
    for (const auto& f : newFiles) {
        assert(f != "Scenes/Cena2D.shcn");
    }

    // Conteúdo serializado: raiz Node2D com filho Sprite2D
    {
        std::ifstream sceneFile(projPath / "Scenes/Cena2D.shcn");
        assert(sceneFile.is_open());
        std::stringstream ss;
        ss << sceneFile.rdbuf();
        std::string sceneContent = ss.str();
        assert(sceneContent.find("# SHARP SCENE FILE") != std::string::npos);
        assert(sceneContent.find("Node2D") != std::string::npos);
        assert(sceneContent.find("Sprite2D") != std::string::npos);
    }

    // --- Cena 3D criada apenas na memória ---
    assert(editor.RenameNode(2, "SpriteEditado"));
    editor.CreateNewScene3D("Cena3D.shcn");
    assert(editor.IsCurrentSceneUnsaved());
    assert(editor.GetCurrentScenePath() == "Scenes/Cena3D.shcn");
    assert(!fs::exists(projPath / "Scenes/Cena3D.shcn"));

    newFiles = editor.GetNewUnsavedFiles();
    bool foundCena3D = false;
    for (const auto& f : newFiles) {
        if (f == "Scenes/Cena3D.shcn") {
            foundCena3D = true;
            break;
        }
    }
    assert(foundCena3D);

    // Scene tabs can switch between pending and saved scenes without losing
    // the in-memory contents of the scene being left.
    assert(editor.LoadScene("Scenes/Cena2D.shcn"));
    assert(editor.GetRootNode()->type == "Node2D");
    assert(editor.GetRootNode()->children.front()->name == "SpriteEditado");
    assert(editor.LoadScene("Scenes/../Scenes/Cena2D.shcn") == false);
    assert(editor.LoadScene("Scenes/Cena3D.shcn"));
    assert(editor.GetRootNode()->type == "Cena3D");

    // SaveProject grava o .shcn, cria a pasta Scenes/ e limpa o estado de não salvo
    assert(editor.SaveProject());
    assert(fs::exists(projPath / "Scenes/Cena3D.shcn"));
    assert(!editor.IsCurrentSceneUnsaved());

    // Conteúdo serializado: raiz Cena3D com filho Sky3D
    {
        std::ifstream sceneFile(projPath / "Scenes/Cena3D.shcn");
        assert(sceneFile.is_open());
        std::stringstream ss;
        ss << sceneFile.rdbuf();
        std::string sceneContent = ss.str();
        assert(sceneContent.find("Cena3D") != std::string::npos);
        assert(sceneContent.find("Sky3D") != std::string::npos);
    }

    auto model = editor.AddNode(editor.GetRootNode(), "Modelo.obj", "MeshInstance3D");
    assert(model);
    model->meshPath = "Assets/Modelo.obj";
    editor.StageCurrentScene();
    assert(editor.HasUnsavedChanges());
    const auto modifiedFiles = editor.GetModifiedUnsavedFiles();
    assert(std::find(modifiedFiles.begin(), modifiedFiles.end(), "Scenes/Cena3D.shcn") != modifiedFiles.end());
    assert(editor.SaveProject());
    {
        std::ifstream sceneFile(projPath / "Scenes/Cena3D.shcn");
        assert(sceneFile.is_open());
        std::stringstream ss;
        ss << sceneFile.rdbuf();
        assert(ss.str().find("Assets/Modelo.obj") != std::string::npos);
    }

    std::string sceneError;
    editor.SetMainScene("Scenes/Cena3D.shcn");
    assert(editor.RenameScene("Scenes/Cena3D.shcn", "Cena3DRenomeada", &sceneError));
    assert(editor.GetCurrentScenePath() == "Scenes/Cena3DRenomeada.shcn");
    assert(editor.GetRootNode()->name == "Cena3DRenomeada");
    assert(!fs::exists(projPath / "Scenes/Cena3D.shcn"));
    assert(fs::exists(projPath / "Scenes/Cena3DRenomeada.shcn"));
    assert(editor.GetMainScene() == "Scenes/Cena3DRenomeada.shcn");
    auto renamedScenes = editor.GetAvailableScenes();
    assert(std::find(renamedScenes.begin(), renamedScenes.end(),
                     "Scenes/Cena3DRenomeada.shcn") != renamedScenes.end());
    assert(std::find(renamedScenes.begin(), renamedScenes.end(),
                     "Scenes/Cena3D.shcn") == renamedScenes.end());

    assert(editor.RenameScene("Scenes/Cena2D.shcn", "Cena2DRenomeada", &sceneError));
    assert(editor.GetCurrentScenePath() == "Scenes/Cena3DRenomeada.shcn");
    {
        Functions::EditorFunctions sceneVerifier;
        assert(sceneVerifier.LoadProject(projPath.string()));
        assert(sceneVerifier.GetMainScene() == "Scenes/Cena3DRenomeada.shcn");
        assert(sceneVerifier.LoadScene("Scenes/Cena2DRenomeada.shcn"));
        assert(sceneVerifier.GetRootNode()->name == "Cena2DRenomeada");
        sceneVerifier.CloseProject();
    }

    assert(editor.DeleteScene("Scenes/Cena2DRenomeada.shcn", &sceneError));
    assert(!fs::exists(projPath / "Scenes/Cena2DRenomeada.shcn"));
    renamedScenes = editor.GetAvailableScenes();
    assert(std::find(renamedScenes.begin(), renamedScenes.end(),
                     "Scenes/Cena2DRenomeada.shcn") == renamedScenes.end());
    assert(editor.DeleteScene("Scenes/Cena3DRenomeada.shcn", &sceneError));
    assert(editor.GetCurrentScenePath().empty());
    assert(editor.GetMainScene().empty());

    editor.CloseProject();
    CleanTestDir(testDir);
    std::cout << "  ✓ Editor New Scenes in Memory tests passed!" << std::endl;
}

void TestEditorModesAndPlayState() {
    std::cout << "[Test] Editor View Modes (2D / 3D) & Play State..." << std::endl;

    Functions::EditorFunctions editor;
    assert(editor.GetViewMode() == Functions::EditorViewMode::Mode2D);

    // Toggle 3D
    editor.SetViewMode(Functions::EditorViewMode::Mode3D);
    assert(editor.GetViewMode() == Functions::EditorViewMode::Mode3D);

    // Toggle 2D
    editor.SetViewMode(Functions::EditorViewMode::Mode2D);
    assert(editor.GetViewMode() == Functions::EditorViewMode::Mode2D);

    // Play states
    assert(editor.GetPlayState() == Functions::EditorPlayState::Stopped);
    editor.SetPlayState(Functions::EditorPlayState::Playing);
    assert(editor.GetPlayState() == Functions::EditorPlayState::Playing);

    editor.SetPlayState(Functions::EditorPlayState::Paused);
    assert(editor.GetPlayState() == Functions::EditorPlayState::Paused);

    editor.SetPlayState(Functions::EditorPlayState::Stopped);
    assert(editor.GetPlayState() == Functions::EditorPlayState::Stopped);

    // Logs verify state changes recorded
    const auto& logs = editor.GetLogs();
    assert(!logs.empty());

    std::cout << "  ✓ Editor View Modes & Play State tests passed!" << std::endl;
}

void TestProjectMainSceneSerialization() {
    std::cout << "[Test] ProjectInfo mainScene serialization..." << std::endl;

    Functions::ProjectInfo info;
    info.name = "MainSceneProject";
    info.path = "/tmp/MainSceneProject";
    info.mainScene = "Scenes/Cena2D.shcn";

    const std::string serialized = info.Serialize();
    assert(serialized.find("mainScene=Scenes/Cena2D.shcn") != std::string::npos);

    std::istringstream stream(serialized);
    Functions::ProjectInfo parsed = Functions::ProjectInfo::Deserialize(stream);
    assert(parsed.mainScene == "Scenes/Cena2D.shcn");

    // Legacy project.sharp without mainScene deserializes to an empty value.
    Functions::ProjectInfo legacy;
    legacy.name = "Legacy";
    std::istringstream legacyStream(legacy.Serialize());
    Functions::ProjectInfo legacyParsed = Functions::ProjectInfo::Deserialize(legacyStream);
    assert(legacyParsed.mainScene.empty());

    // A project with a mainScene on disk is detected by the editor helpers.
    const std::string testDir = "tests/temp_editor_mainscene_serialization";
    CleanTestDir(testDir);
    std::string err;
    assert(Functions::MainFunctions::CreateNewProject("SerializationProject", testDir, &err));
    fs::path projPath = fs::path(testDir) / "SerializationProject";

    Functions::EditorFunctions editor;
    assert(editor.LoadProject(projPath.string()));
    assert(!editor.HasMainScene());
    assert(editor.GetMainScene().empty());

    editor.SetMainScene("Scenes/Cena2D.shcn");
    assert(editor.HasMainScene());
    assert(editor.GetMainScene() == "Scenes/Cena2D.shcn");

    Functions::EditorFunctions reloaded;
    assert(reloaded.LoadProject(projPath.string()));
    assert(reloaded.HasMainScene());
    assert(reloaded.GetMainScene() == "Scenes/Cena2D.shcn");

    editor.CloseProject();
    reloaded.CloseProject();
    CleanTestDir(testDir);
    std::cout << "  ✓ ProjectInfo mainScene serialization tests passed!" << std::endl;
}

#if defined(SHARP_TEST_FULL_EDITOR)

void TestEditorViewUIAndHubFlow() {
    std::cout << "[Test] EditorView UI (Top Bar, Modes, Modals, Play/Restart, Hub Flow)..." << std::endl;

    const std::string testDir = "tests/temp_editor_render";
    CleanTestDir(testDir);
    std::string err;
    assert(Functions::MainFunctions::CreateNewProject("RenderProject", testDir, &err));
    fs::path projPath = fs::path(testDir) / "RenderProject";

    const int w = 1024;
    const int h = 720;
    Interface::ImGuiSoftwareRenderer::Init(w, h);

    Interface::EditorView editorView;
    assert(editorView.OpenProject(projPath.string()));
    assert(!editorView.ShouldReturnToHub());
    assert(editorView.GetCurrentProjectPath() == projPath.string());

    Renderer::Framebuffer fb(w, h, Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));

    // Render initial frames
    for (int i = 0; i < 3; ++i) {
        Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
        editorView.UpdateAndRender();
        ImGui::Render();

        fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
        Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);
    }

    // 1. Test UI Layout geometry: Left Hub, Right Hub, Central Viewport, Bottom Bar
    ImVec2 leftPos = editorView.GetLeftHubPos();
    ImVec2 leftSize = editorView.GetLeftHubSize();
    ImVec2 rightPos = editorView.GetRightHubPos();
    ImVec2 rightSize = editorView.GetRightHubSize();
    ImVec2 centerPos = editorView.GetCentralViewportPos();
    ImVec2 centerSize = editorView.GetCentralViewportSize();
    ImVec2 bottomPos = editorView.GetBottomBarPos();
    ImVec2 bottomSize = editorView.GetBottomBarSize();

    // Verify sizes are positive
    assert(leftSize.x > 0.0f && leftSize.y > 0.0f);
    assert(rightSize.x > 0.0f && rightSize.y > 0.0f);
    assert(centerSize.x > 0.0f && centerSize.y > 0.0f);
    assert(bottomSize.x > 0.0f && bottomSize.y > 0.0f);

    // Left and Right Hubs do not touch top bar or screen bottom
    assert(leftPos.y > 52.0f); // Top margin below top bar
    assert(leftPos.y + leftSize.y < static_cast<float>(h)); // Margin above screen bottom
    assert(rightPos.y > 52.0f);
    assert(rightPos.y + rightSize.y < static_cast<float>(h));

    // Central Viewport is positioned between Left and Right Hubs without touching them
    assert(centerPos.x > leftPos.x + leftSize.x);
    assert(centerPos.x + centerSize.x < rightPos.x);

    // Central Viewport does not touch top bar or bottom bar
    assert(centerPos.y > 52.0f);
    assert(bottomPos.y > centerPos.y + centerSize.y);
    assert(bottomPos.y + bottomSize.y <= static_cast<float>(h));

    // Bottom Bar is smaller in height than the top bar
    assert(bottomSize.y < 52.0f);

    // 1b. Test Hub Resizing in place (fixed anchor positions)
    float origLeftW = leftSize.x;
    float origLeftH = leftSize.y;
    float origLeftPosX = leftPos.x;
    float origLeftPosY = leftPos.y;

    float origRightW = rightSize.x;
    float origRightH = rightSize.y;
    float origRightPosY = rightPos.y;
    float origRightEdge = rightPos.x + rightSize.x;

    // Resize left hub (larger width and smaller height)
    editorView.SetLeftHubSize(origLeftW + 50.0f, origLeftH - 40.0f);
    // Resize right hub (larger width and smaller height)
    editorView.SetRightHubSize(origRightW + 60.0f, origRightH - 50.0f);

    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    ImVec2 newLeftPos = editorView.GetLeftHubPos();
    ImVec2 newLeftSize = editorView.GetLeftHubSize();
    ImVec2 newRightPos = editorView.GetRightHubPos();
    ImVec2 newRightSize = editorView.GetRightHubSize();

    // Verify left hub position remains cravada (anchored top-left)
    assert(newLeftPos.x == origLeftPosX);
    assert(newLeftPos.y == origLeftPosY);
    assert(newLeftSize.x > origLeftW);
    assert(newLeftSize.y < origLeftH);

    // Verify right hub right edge remains cravada (anchored to right edge)
    assert(std::abs((newRightPos.x + newRightSize.x) - origRightEdge) < 1.0f);
    assert(newRightPos.y == origRightPosY);
    assert(newRightSize.x > origRightW);
    assert(newRightSize.y < origRightH);

    // Reset hub sizes to default
    editorView.SetLeftHubSize(0.0f, 0.0f);
    editorView.SetRightHubSize(0.0f, 0.0f);

    // 1c. Test Bottom Bar: "Gerenciar Arquivos" and Glued Bottom Hub
    assert(!editorView.IsBottomHubOpen());
    assert(editorView.GetActiveBottomBarTab() == Interface::BottomBarTab::None);

    // Open File Management tab
    editorView.SetActiveBottomBarTab(Interface::BottomBarTab::FileManagement);
    assert(editorView.IsBottomHubOpen());
    assert(editorView.GetActiveBottomBarTab() == Interface::BottomBarTab::FileManagement);

    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    // Verify File Browser Icons are loaded and registered
    assert(editorView.GetFolderIconID() != 0);
    assert(editorView.GetFileIconID() != 0);

    // Verify File Browser path navigation
    assert(editorView.GetCurrentFileBrowserPath().empty());
    editorView.SetCurrentFileBrowserPath("Assets");
    assert(editorView.GetCurrentFileBrowserPath() == "Assets");

    // Render frame inside subfolder "Assets" (displays "Voltar" Hub card)
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    // Reset path back to root
    editorView.SetCurrentFileBrowserPath("");
    assert(editorView.GetCurrentFileBrowserPath().empty());

    ImVec2 bottomHubPos = editorView.GetBottomHubPos();
    ImVec2 bottomHubSize = editorView.GetBottomHubSize();
    assert(bottomHubSize.y > 0.0f);
    // Glued directly above bottom bar
    assert(std::abs((bottomHubPos.y + bottomHubSize.y) - editorView.GetBottomBarPos().y) < 1.0f);

    // Resize height of glued bottom hub
    float origHubH = bottomHubSize.y;
    editorView.SetBottomHubHeight(origHubH + 40.0f);
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);
    assert(editorView.GetBottomHubSize().y > origHubH);

    // Switch between tabs using the same glued hub
    editorView.SetActiveBottomBarTab(Interface::BottomBarTab::Console);
    assert(editorView.GetActiveBottomBarTab() == Interface::BottomBarTab::Console);
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();

    editorView.SetActiveBottomBarTab(Interface::BottomBarTab::Options);
    assert(editorView.GetActiveBottomBarTab() == Interface::BottomBarTab::Options);
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();

    editorView.SetActiveBottomBarTab(Interface::BottomBarTab::Animation);
    assert(editorView.GetActiveBottomBarTab() == Interface::BottomBarTab::Animation);
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();

    // Toggle tab off
    editorView.ToggleBottomBarTab(Interface::BottomBarTab::Animation);
    assert(!editorView.IsBottomHubOpen());
    assert(editorView.GetActiveBottomBarTab() == Interface::BottomBarTab::None);

    // 2. Test the 5 top buttons / workspace modes (and rendering in 2D, 3D, Scripts, Plugins, AIAssistant)
    editorView.SetWorkspaceMode(Interface::WorkspaceMode::Mode2D);
    assert(editorView.GetWorkspaceMode() == Interface::WorkspaceMode::Mode2D);
    assert(editorView.GetFunctions().GetViewMode() == Functions::EditorViewMode::Mode2D);

    // Render frame in 2D mode
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    // Verify 2D central viewport rendering (not pure white)
    int vpCenterX = static_cast<int>(centerPos.x + centerSize.x * 0.5f);
    int vpCenterY = static_cast<int>(centerPos.y + centerSize.y * 0.5f);
    uint32_t pixel2D = fb.GetPixel(vpCenterX, vpCenterY);
    // Ensure pixel is NOT solid white (0xFFFFFFFF)
    assert(pixel2D != 0xFFFFFFFF);

    editorView.SetWorkspaceMode(Interface::WorkspaceMode::Mode3D);
    assert(editorView.GetWorkspaceMode() == Interface::WorkspaceMode::Mode3D);
    assert(editorView.GetFunctions().GetViewMode() == Functions::EditorViewMode::Mode3D);

    // Render frame in 3D mode
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    // Verify 3D central viewport rendering (not pure white)
    uint32_t pixel3D = fb.GetPixel(vpCenterX, vpCenterY);
    assert(pixel3D != 0xFFFFFFFF);

    // Render frame in 3D mode
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    editorView.SetWorkspaceMode(Interface::WorkspaceMode::Scripts);
    assert(editorView.GetWorkspaceMode() == Interface::WorkspaceMode::Scripts);

    // Render frame in Scripts mode
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    editorView.SetWorkspaceMode(Interface::WorkspaceMode::Plugins);
    assert(editorView.GetWorkspaceMode() == Interface::WorkspaceMode::Plugins);

    // Render frame in Plugins mode
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    editorView.SetWorkspaceMode(Interface::WorkspaceMode::AIAssistant);
    assert(editorView.GetWorkspaceMode() == Interface::WorkspaceMode::AIAssistant);

    // Render frame in AIAssistant mode
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    // 2. Test Play / Restart Buttons
    // With a main scene defined, Play starts immediately (no modal).
    editorView.GetFunctions().SetMainScene("Scenes/Cena2D.shcn");
    assert(editorView.GetFunctions().HasMainScene());
    assert(!editorView.IsPlaying());
    editorView.TriggerPlayToggle();
    assert(editorView.IsPlaying());
    assert(editorView.GetFunctions().GetPlayState() == Functions::EditorPlayState::Playing);

    editorView.TriggerRestartPlay();
    assert(editorView.IsPlaying());

    editorView.TriggerPlayToggle();
    assert(!editorView.IsPlaying());
    assert(editorView.GetFunctions().GetPlayState() == Functions::EditorPlayState::Stopped);

    // 3. Test Hamburger Menu Native Popup & Button Interactions
    assert(!editorView.IsHamburgerMenuOpen());

    // 3a. Open hamburger menu via SetHamburgerMenuOpen(true)
    editorView.SetHamburgerMenuOpen(true);
    assert(editorView.IsHamburgerMenuOpen());

    // Render frame so the popup is submitted and visible
    Input::Input::NewFrame();
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);
    assert(editorView.IsHamburgerMenuOpen());

    // 3b. Test dismissing the popup by clicking outside
    Input::Input::SetMousePosition(Math::Vector2{700.0f, 500.0f});
    Input::Input::SetMouseButtonState(Input::MouseButton::Left, true);
    Input::Input::NewFrame();
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    Input::Input::SetMouseButtonState(Input::MouseButton::Left, false);
    Input::Input::NewFrame();
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);
    assert(!editorView.IsHamburgerMenuOpen());

    // 3c. Test programmatic dismissal (simulating Android Back button)
    editorView.SetHamburgerMenuOpen(true);
    Input::Input::NewFrame();
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);
    assert(editorView.IsHamburgerMenuOpen());

    editorView.SetHamburgerMenuOpen(false);
    Input::Input::NewFrame();
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);
    assert(!editorView.IsHamburgerMenuOpen());

    // 3d. Test clicking "Projeto" button inside hamburger popup with MouseDown -> MouseUp
    editorView.SetHamburgerMenuOpen(true);
    for (int frame = 0; frame < 2; ++frame) {
        Input::Input::NewFrame();
        Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
        editorView.UpdateAndRender();
        ImGui::Render();
        fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
        Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);
    }
    assert(editorView.IsHamburgerMenuOpen());

    // Option 1 "Projeto" button is located at (50, 80)
    Input::Input::SetMousePosition(Math::Vector2{50.0f, 80.0f});
    Input::Input::SetMouseButtonState(Input::MouseButton::Left, true);
    Input::Input::NewFrame();
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    Input::Input::SetMouseButtonState(Input::MouseButton::Left, false);
    Input::Input::NewFrame();
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    assert(!editorView.IsHamburgerMenuOpen());
    assert(editorView.IsProjectHubOpen());
    editorView.SetProjectHubOpen(false);
    assert(!editorView.IsProjectHubOpen());

    // 3e. Test clicking "Export" button inside hamburger popup
    editorView.SetHamburgerMenuOpen(true);
    for (int frame = 0; frame < 2; ++frame) {
        Input::Input::NewFrame();
        Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
        editorView.UpdateAndRender();
        ImGui::Render();
        fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
        Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);
    }
    assert(editorView.IsHamburgerMenuOpen());

    // Option 2 "Export" button is located at (50, 126)
    Input::Input::SetMousePosition(Math::Vector2{50.0f, 126.0f});
    Input::Input::SetMouseButtonState(Input::MouseButton::Left, true);
    Input::Input::NewFrame();
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    Input::Input::SetMouseButtonState(Input::MouseButton::Left, false);
    Input::Input::NewFrame();
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    assert(!editorView.IsHamburgerMenuOpen());
    assert(editorView.IsExportHubOpen());
    editorView.SetExportHubOpen(false);
    assert(!editorView.IsExportHubOpen());

    // Option: TriggerMenuOption direct test
    editorView.TriggerMenuOption("Projeto");
    assert(editorView.IsProjectHubOpen());
    editorView.SetProjectHubOpen(false);

    editorView.TriggerMenuOption("Export");
    assert(editorView.IsExportHubOpen());
    editorView.SetExportHubOpen(false);

    // 4. Test Reiniciar Editor without modifications
    editorView.SetModified(false);
    editorView.TriggerMenuOption("Reiniciar Editor");
    assert(!editorView.IsRestartConfirmModalOpen());
    assert(editorView.GetFunctions().IsProjectLoaded());

    // 5. Test Reiniciar Editor with modifications (shows confirm modal)
    editorView.SetModified(true);
    assert(editorView.IsModified());
    editorView.TriggerMenuOption("Reiniciar Editor");
    assert(editorView.IsRestartConfirmModalOpen());

    // Test restarting and saving modifications
    editorView.RestartEditor(true);
    assert(!editorView.IsModified());
    assert(!editorView.IsRestartConfirmModalOpen());
    assert(editorView.GetFunctions().IsProjectLoaded());
    assert(editorView.GetCurrentProjectPath() == projPath.string());
    assert(editorView.GetWorkspaceMode() == Interface::WorkspaceMode::Mode2D);
    assert(!editorView.ShouldReturnToHub());

    // Test restarting and discarding modifications
    editorView.SetModified(true);
    editorView.RestartEditor(false);
    assert(!editorView.IsModified());

    // 6. Test Option: Sair without modifications -> closes immediately to hub
    editorView.OpenProject(projPath.string());
    editorView.SetModified(false);
    assert(!editorView.IsExitConfirmModalOpen());
    editorView.TriggerMenuOption("Sair");
    assert(!editorView.IsExitConfirmModalOpen());
    assert(editorView.ShouldReturnToHub());
    assert(!editorView.GetFunctions().IsProjectLoaded());

    // 7. Test Option: Sair with modifications -> triggers Hub/Modal
    editorView.OpenProject(projPath.string());
    editorView.SetModified(true);
    editorView.TriggerMenuOption("Sair");
    assert(editorView.IsExitConfirmModalOpen());
    assert(!editorView.ShouldReturnToHub());

    // Render frame with Exit Confirm Modal open
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    // Cancel modal dismissal
    editorView.SetExitConfirmModalOpen(false);
    assert(!editorView.IsExitConfirmModalOpen());
    assert(!editorView.ShouldReturnToHub());

    // Exit and save modifications
    editorView.SetExitConfirmModalOpen(true);
    editorView.CloseProject(true);
    assert(!editorView.IsModified());
    assert(!editorView.IsExitConfirmModalOpen());
    assert(editorView.ShouldReturnToHub());
    assert(!editorView.GetFunctions().IsProjectLoaded());
    editorView.ClearReturnToHub();

    // Exit without saving modifications
    editorView.OpenProject(projPath.string());
    editorView.SetModified(true);
    editorView.CloseProject(false);
    assert(!editorView.IsModified());
    assert(editorView.ShouldReturnToHub());
    assert(!editorView.GetFunctions().IsProjectLoaded());
    editorView.ClearReturnToHub();

    // 8. Real unsaved-file detection: Reiniciar Editor -> Sim saves new/modified files
    {
        namespace fsx = std::filesystem;
        fsx::path projDir = fsx::path(editorView.OpenProject(projPath.string()) ? editorView.GetFunctions().GetProjectPath() : "");
        assert(!projDir.empty());
        editorView.SetModified(false);
        assert(!editorView.IsModified());

        editorView.GetFunctions().StageFile("Scripts/NovoScript.cs", "class NovoScript {}\n");
        assert(editorView.IsModified());
        assert(editorView.GetFunctions().GetNewUnsavedFiles().size() == 1);
        assert(!fsx::exists(projDir / "Scripts/NovoScript.cs"));

        editorView.TriggerMenuOption("Reiniciar Editor");
        assert(editorView.IsRestartConfirmModalOpen());
        editorView.RestartEditor(true);
        assert(fsx::exists(projDir / "Scripts/NovoScript.cs"));
        assert(!editorView.IsModified());
        assert(editorView.GetFunctions().IsProjectLoaded());

        // Modified file + "Não" -> restart without saving anything
        editorView.GetFunctions().StageFile("Scripts/NovoScript.cs", "class Alterado {}\n");
        assert(editorView.GetFunctions().GetModifiedUnsavedFiles().size() == 1);
        editorView.GetFunctions().AddNode(nullptr, "NovoNo", "Node2D");
        assert(editorView.IsModified());
        editorView.RestartEditor(false);
        assert(!editorView.IsModified());
        std::string content;
        assert(editorView.GetFunctions().LoadScriptFile("Scripts/NovoScript.cs", content));
        assert(content == "class NovoScript {}\n");
        assert(editorView.GetFunctions().GetRootNode()->children.size() == 2);

        // Sair with a modified scene shows the Hub; "Sim" saves to the project folder
        editorView.GetFunctions().AddNode(nullptr, "NoSalvo", "Node2D");
        editorView.TriggerMenuOption("Sair");
        assert(editorView.IsExitConfirmModalOpen());
        editorView.CloseProject(true);
        assert(editorView.ShouldReturnToHub());
        editorView.ClearReturnToHub();
        assert(editorView.OpenProject(projPath.string()));
        assert(editorView.GetFunctions().GetRootNode()->children.size() == 3);

        // Sair with "Não" discards
        editorView.GetFunctions().StageFile("Scripts/Descartado.cs", "x");
        editorView.TriggerMenuOption("Sair");
        assert(editorView.IsExitConfirmModalOpen());
        editorView.CloseProject(false);
        assert(editorView.ShouldReturnToHub());
        assert(!fsx::exists(projDir / "Scripts/Descartado.cs"));
        editorView.ClearReturnToHub();
    }

    // Saving errors must not close or restart the editor and lose pending files.
    {
        const fs::path projDir = fs::path(projPath);
        const fs::path blocker = projDir / "NotADirectory";
        const fs::path blockedFile = blocker / "novo.cs";
        {
            std::ofstream file(blocker);
            assert(file.is_open());
            file << "block";
        }

        assert(editorView.OpenProject(projPath.string()));
        editorView.GetFunctions().StageFile("NotADirectory/novo.cs", "class Novo {}\n");
        editorView.TriggerMenuOption("Reiniciar Editor");
        assert(editorView.IsRestartConfirmModalOpen());
        editorView.RestartEditor(true);
        assert(editorView.IsRestartConfirmModalOpen());
        assert(editorView.GetFunctions().IsProjectLoaded());
        assert(editorView.IsModified());
        assert(!editorView.ShouldReturnToHub());
        assert(!fs::exists(blockedFile));

        fs::remove(blocker);
        editorView.RestartEditor(false);
        assert(editorView.GetFunctions().IsProjectLoaded());
        assert(!editorView.IsModified());
        assert(!fs::exists(blockedFile));

        {
            std::ofstream file(blocker);
            assert(file.is_open());
            file << "block";
        }
        editorView.GetFunctions().StageFile("NotADirectory/novo.cs", "class Novo {}\n");
        editorView.TriggerMenuOption("Sair");
        assert(editorView.IsExitConfirmModalOpen());
        editorView.CloseProject(true);
        assert(editorView.IsExitConfirmModalOpen());
        assert(editorView.GetFunctions().IsProjectLoaded());
        assert(editorView.IsModified());
        assert(!editorView.ShouldReturnToHub());

        fs::remove(blocker);
        editorView.CloseProject(false);
        assert(editorView.ShouldReturnToHub());
        assert(!fs::exists(blockedFile));
        editorView.ClearReturnToHub();
    }

    Interface::ImGuiSoftwareRenderer::Shutdown();
    CleanTestDir(testDir);

    std::cout << "  ✓ EditorView UI & Hub Flow passed!" << std::endl;
}

void TestMeshPreviewModalButtons() {
    std::cout << "[Test] Mesh preview modal buttons (Cancelar / Adicionar a Cena)..." << std::endl;

    const std::string testDir = "tests/temp_editor_preview";
    CleanTestDir(testDir);
    std::string err;
    assert(Functions::MainFunctions::CreateNewProject("PreviewProject", testDir, &err));
    fs::path projPath = fs::path(testDir) / "PreviewProject";

    // Modelo .obj mínimo com 2 grupos (viram 2 partes / filhos).
    fs::create_directories(projPath / "Assets");
    {
        std::ofstream obj(projPath / "Assets" / "cubo.obj");
        obj << "o Corpo\n"
               "v 0 0 0\nv 1 0 0\nv 0 1 0\n"
               "f 1 2 3\n"
               "g Cabeca\n"
               "v 0 0 1\nv 1 0 1\nv 0 1 1\n"
               "f 4 5 6\n";
    }

    const int w = 1024;
    const int h = 720;
    Interface::ImGuiSoftwareRenderer::Init(w, h);

    Interface::EditorView editorView;
    assert(editorView.OpenProject(projPath.string()));
    editorView.GetFunctions().CreateNewScene3D("Cena3D.shcn");
    // O modal antigo era desenhado de dentro do hub inferior, então o
    // teste abre a aba de arquivos para ele renderizar também no
    // código antigo (no código novo o modal independe do hub).
    editorView.SetActiveBottomBarTab(Interface::BottomBarTab::FileManagement);

    Renderer::Framebuffer fb(w, h, Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    auto frame = [&]() {
        Input::Input::NewFrame();
        Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
        editorView.UpdateAndRender();
        ImGui::Render();
        fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
        Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);
    };

    // Posição dos botões: mesma geometria do modal (600 x ~691,
    // centralizado, botões de 48px no rodapé). Escala de fonte 1.0.
    const float modalW = std::min(600.0f, static_cast<float>(w) * 0.94f);
    const float modalH = std::min(700.0f, static_cast<float>(h) * 0.96f);
    const float modalX = (static_cast<float>(w) - modalW) * 0.5f;
    const float modalY = (static_cast<float>(h) - modalH) * 0.5f;
    const float pad = 16.0f;
    const float btnH = 48.0f;
    const float innerW = modalW - pad * 2.0f;
    const float btnW = (innerW - 12.0f) * 0.5f;
    const float btnY = modalY + modalH - pad - btnH + btnH * 0.5f;
    const ImVec2 cancelPos(modalX + pad + btnW * 0.5f, btnY);
    const ImVec2 addPos(modalX + pad + btnW + 12.0f + btnW * 0.5f, btnY);
    auto clickAt = [&](const ImVec2& pos) {
        // Toque/clique realista: pressiona num frame, solta no seguinte.
        // É exatamente essa sequência que o overlay antigo quebrava:
        // o foco do overlay limpava o clique antes de ele completar.
        Input::Input::SetMousePosition(Math::Vector2{pos.x, pos.y});
        Input::Input::SetMouseButtonState(Input::MouseButton::Left, true);
        frame();
        Input::Input::SetMouseButtonState(Input::MouseButton::Left, false);
        frame();
        frame();
    };

    // 1. Cancelar fecha o modal sem alterar a cena.
    for (int i = 0; i < 3; ++i) frame();
    editorView.OpenMeshPreviewForTest("Assets/cubo.obj");
    for (int i = 0; i < 3; ++i) frame();
    assert(editorView.IsMeshPreviewOpen());
    const size_t childrenBefore = editorView.GetFunctions().GetRootNode()->children.size();
    clickAt(cancelPos);
    assert(!editorView.IsMeshPreviewOpen());
    assert(editorView.GetFunctions().GetRootNode()->children.size() == childrenBefore);

    // 2. Adicionar entra na cena selecionada como Objeto 3D, com filhos.
    editorView.OpenMeshPreviewForTest("Assets/cubo.obj");
    for (int i = 0; i < 3; ++i) frame();
    assert(editorView.IsMeshPreviewOpen());
    clickAt(addPos);
    assert(!editorView.IsMeshPreviewOpen());
    auto root = editorView.GetFunctions().GetRootNode();
    assert(root && root->children.size() == childrenBefore + 1);
    auto added = root->children.back();
    assert(added->type == "MeshInstance3D");
    assert(added->name == "cubo");
    assert(added->children.size() == 2);
    assert(added->children[0]->name == "Corpo");
    assert(added->children[1]->name == "Cabeca");

    Interface::ImGuiSoftwareRenderer::Shutdown();
    CleanTestDir(testDir);
    std::cout << "  ✓ Mesh preview modal buttons passed!" << std::endl;
}

void TestPlayWaterInteraction() {
    std::cout << "[Test] Play physics: cube falls into water (buoyancy + splash ripples)..." << std::endl;

    const std::string testDir = "tests/temp_editor_play_water";
    CleanTestDir(testDir);
    std::string err;
    assert(Functions::MainFunctions::CreateNewProject("PlayWaterProject", testDir, &err));
    fs::path projPath = fs::path(testDir) / "PlayWaterProject";

    const int w = 1024;
    const int h = 720;
    Interface::ImGuiSoftwareRenderer::Init(w, h);

    Interface::EditorView editorView;
    assert(editorView.OpenProject(projPath.string()));
    editorView.GetFunctions().CreateNewScene3D("Cena3D.shcn");
    auto cena = editorView.GetFunctions().GetRootNode();
    assert(cena && cena->type == Functions::EditorTools::kCena3DType);

    // Água na origem, densidade 1.0.
    auto water = editorView.GetFunctions().AddNode(
        cena, "Água", Functions::EditorTools::kWater3DType);
    assert(water);
    water->position[1] = 0.0f;
    water->waterDensity = 1.0f;
    water->waterWidth = 20.0f;
    water->waterLength = 20.0f;

    // Cubo dinâmico leve (massa 0.5) a 3 m acima da água + cubo sem corpo.
    auto cube = editorView.GetFunctions().AddNode(cena, "Cubo", "MeshInstance3D");
    assert(cube);
    cube->position[0] = 0.0f;
    cube->position[1] = 3.0f;
    cube->position[2] = 0.0f;
    cube->isRigidBody = true;
    cube->bodyType = Functions::PhysicsBodyType::Dynamic;
    cube->mass = 0.5f;
    auto staticCube = editorView.GetFunctions().AddNode(cena, "CuboParado", "MeshInstance3D");
    assert(staticCube);
    staticCube->position[0] = 0.0f;
    staticCube->position[1] = 3.0f;
    staticCube->position[2] = 2.0f;

    editorView.SetWorkspaceMode(Interface::WorkspaceMode::Mode3D);
    Renderer::Framebuffer fb(w, h, Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    auto frame = [&]() {
        Input::Input::NewFrame();
        Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
        editorView.UpdateAndRender();
        ImGui::Render();
        fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
        Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);
    };
    for (int i = 0; i < 3; ++i) frame();
    assert(!editorView.IsPlayPhysicsBuilt());

    editorView.GetFunctions().SetPlayState(Functions::EditorPlayState::Playing);
    assert(editorView.IsPlaying());
    for (int i = 0; i < 90; ++i) frame(); // 1.5 s: já caiu e entrou na água
    assert(editorView.IsPlayPhysicsBuilt());
    assert(editorView.GetPlayBodyCount() == 1u); // só o cubo dinâmico
    assert(cube->position[1] < 3.0f);            // caiu de verdade
    assert(editorView.GetPlayRippleCount() > 0); // splash registrado
    for (int i = 0; i < 150; ++i) frame(); // 4 s no total: flutuando
    assert(cube->position[1] < 1.0f && cube->position[1] > -0.6f);
    // O cubo sem corpo físico não se mexeu.
    assert(staticCube->position[1] == 3.0f);

    // Parar o Play restaura a posição original e limpa a física.
    editorView.GetFunctions().SetPlayState(Functions::EditorPlayState::Stopped);
    for (int i = 0; i < 3; ++i) frame();
    assert(!editorView.IsPlayPhysicsBuilt());
    assert(editorView.GetPlayBodyCount() == 0u);
    assert(cube->position[1] == 3.0f);
    assert(editorView.GetPlayRippleCount() == 0);

    Interface::ImGuiSoftwareRenderer::Shutdown();
    CleanTestDir(testDir);
    std::cout << "  ✓ Play water interaction passed!" << std::endl;
}

void TestEditorViewportTextureUpdates() {
    std::cout << "[Test] Editor Viewport Texture Updates (2D/3D frames reach the displayed texture)..." << std::endl;

    // UpdateTexture must be a safe no-op for invalid inputs
    Interface::ImGuiSoftwareRenderer::UpdateTexture(0, std::shared_ptr<Renderer::Texture2D>());
    Interface::ImGuiSoftwareRenderer::UpdateTexture(static_cast<ImTextureID>(12345), static_cast<const Renderer::Texture2D*>(nullptr));
    {
        auto tex = std::make_shared<Renderer::Texture2D>(4, 4, Renderer::Color32{10, 20, 30, 255});
        Interface::ImGuiSoftwareRenderer::UpdateTexture(0, tex); // id 0 -> ignored
    }

    const std::string testDir = "tests/temp_editor_viewport";
    CleanTestDir(testDir);
    std::string err;
    assert(Functions::MainFunctions::CreateNewProject("ViewportProject", testDir, &err));
    fs::path projPath = fs::path(testDir) / "ViewportProject";

    const int w = 1024;
    const int h = 720;
    Interface::ImGuiSoftwareRenderer::Init(w, h);

    Interface::EditorView editorView;
    assert(editorView.OpenProject(projPath.string()));

    auto renderFrame = [&]() {
        Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
        editorView.UpdateAndRender();
        ImGui::Render();
    };

    // Counts pixels that still hold the initial placeholder gray (R=18, G=23, B=31)
    auto countPlaceholderPixels = [](const Renderer::Texture2D& tex) {
        size_t count = 0;
        const uint8_t* px = tex.GetData();
        const size_t total = static_cast<size_t>(tex.GetWidth()) * static_cast<size_t>(tex.GetHeight());
        for (size_t i = 0; i < total; ++i) {
            if (px[i * 4 + 0] == 18 && px[i * 4 + 1] == 23 && px[i * 4 + 2] == 31) ++count;
        }
        return count;
    };

    // --- 2D viewport ---
    editorView.SetWorkspaceMode(Interface::WorkspaceMode::Mode2D);
    for (int i = 0; i < 3; ++i) renderFrame();

    assert(editorView.GetViewportTextureID() != 0);
    auto tex2D = editorView.GetViewportTexture();
    assert(tex2D && tex2D->IsValid());
    // The texture registered with ImGui is the same object the editor keeps writing into
    assert(Interface::ImGuiSoftwareRenderer::GetTexture(editorView.GetViewportTextureID()) == tex2D.get());

    const size_t total2D = static_cast<size_t>(tex2D->GetWidth()) * static_cast<size_t>(tex2D->GetHeight());
    // Not stuck on the static gray placeholder anymore
    assert(countPlaceholderPixels(*tex2D) < total2D / 2);

    // Untinted default nodes / the empty-scene demo node are drawn in cyan at the grid center
    {
        const Renderer::Color32 c = tex2D->GetPixel(tex2D->GetWidth() / 2 - 12, tex2D->GetHeight() / 2 - 12);
        assert(c.b > 150 && c.g > 120 && c.r < 80);
    }

    // Empty scene still shows the cyan demo node
    auto root = editorView.GetFunctions().GetRootNode();
    if (root) {
        auto savedChildren = root->children;
        root->children.clear();
        renderFrame();
        auto texEmpty = editorView.GetViewportTexture();
        const Renderer::Color32 c = texEmpty->GetPixel(texEmpty->GetWidth() / 2 - 40, texEmpty->GetHeight() / 2 - 40);
        assert(c.b > 150 && c.g > 120 && c.r < 80);
        root->children = savedChildren;
    }

    // --- 3D viewport renders the sky and updates its texture each frame ---
    editorView.SetWorkspaceMode(Interface::WorkspaceMode::Mode3D);
    renderFrame();
    auto tex3D = editorView.GetViewportTexture();
    assert(tex3D && tex3D->IsValid());

    for (int i = 0; i < 10; ++i) renderFrame();
    tex3D = editorView.GetViewportTexture();
    const std::vector<uint8_t> frameB = tex3D->GetPixelBuffer();

    assert(countPlaceholderPixels(*tex3D) < frameB.size() / 8);

    Interface::ImGuiSoftwareRenderer::Shutdown();
    CleanTestDir(testDir);

    std::cout << "  ✓ Editor Viewport Texture Updates passed!" << std::endl;
}

void TestEditorJoystickDirection() {
    std::cout << "[Test] Editor 3D joystick direction and deadzone..." << std::endl;

    const std::string testDir = "tests/temp_editor_joystick";
    CleanTestDir(testDir);
    std::string err;
    assert(Functions::MainFunctions::CreateNewProject("JoystickProject", testDir, &err));
    fs::path projPath = fs::path(testDir) / "JoystickProject";

    const int w = 320;
    const int h = 200;
    Interface::ImGuiSoftwareRenderer::Init(w, h);
    Interface::EditorView editorView;
    assert(editorView.OpenProject(projPath.string()));
    editorView.SetWorkspaceMode(Interface::WorkspaceMode::Mode3D);

    auto renderFrame = [&]() {
        Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
        editorView.UpdateAndRender();
        ImGui::Render();
    };

    renderFrame();
    const Math::Vector3 startPos = editorView.GetCameraPosition();
    const float startYaw = editorView.GetCameraYaw();

    // Right stick / left stick: pushing right must increase the camera's screen-right axis.
    editorView.SetJoystickInput(Math::Vector2(1.0f, 0.0f), Math::Vector2(0.0f, 0.0f));
    renderFrame();
    const Math::Vector3 rightPos = editorView.GetCameraPosition();
    assert(rightPos.x > startPos.x + 0.01f);
    assert(std::abs(rightPos.z - startPos.z) < 0.25f);

    editorView.SetJoystickInput(Math::Vector2(-1.0f, 0.0f), Math::Vector2(0.0f, 0.0f));
    renderFrame();
    const Math::Vector3 leftPos = editorView.GetCameraPosition();
    assert(leftPos.x < rightPos.x);

    // Pushing the look stick right must turn the view right (yaw decreases in this basis).
    editorView.SetJoystickInput(Math::Vector2(0.0f, 0.0f), Math::Vector2(1.0f, 0.0f));
    renderFrame();
    assert(editorView.GetCameraYaw() < startYaw);

    // Small deflections inside the deadzone must not move the camera.
    editorView.SetJoystickInput(Math::Vector2(0.1f, 0.0f), Math::Vector2(0.0f, 0.0f));
    const Math::Vector3 beforeDeadzone = editorView.GetCameraPosition();
    renderFrame();
    const Math::Vector3 afterDeadzone = editorView.GetCameraPosition();
    assert(std::abs(afterDeadzone.x - beforeDeadzone.x) < 1e-4f);
    assert(std::abs(afterDeadzone.z - beforeDeadzone.z) < 1e-4f);

    editorView.ClearJoystickOverride();
    Interface::ImGuiSoftwareRenderer::Shutdown();
    CleanTestDir(testDir);

    std::cout << "  ✓ Editor 3D joystick direction and deadzone passed!" << std::endl;
}

void TestEditorMainScenePlayFlow() {
    std::cout << "[Test] Play button main scene selection flow..." << std::endl;

    const std::string testDir = "tests/temp_editor_mainscene";
    CleanTestDir(testDir);
    std::string err;
    assert(Functions::MainFunctions::CreateNewProject("MainSceneProject", testDir, &err));
    fs::path projPath = fs::path(testDir) / "MainSceneProject";

    const int w = 1024;
    const int h = 720;
    Interface::ImGuiSoftwareRenderer::Init(w, h);

    Interface::EditorView editorView;
    assert(editorView.OpenProject(projPath.string()));

    // Fresh project has no main scene defined.
    assert(!editorView.GetFunctions().HasMainScene());
    assert(!editorView.IsPlaying());

    // First Play opens the selection modal and does NOT start the game.
    editorView.TriggerPlayToggle();
    assert(editorView.IsSelectMainSceneModalOpen());
    assert(!editorView.IsPlaying());
    assert(editorView.GetFunctions().GetPlayState() == Functions::EditorPlayState::Stopped);

    // Render a frame with the modal open (must not crash).
    Renderer::Framebuffer fb(w, h, Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    // Create an in-memory, unsaved scene so it appears in the picker.
    const std::string sceneRel = "Scenes/Cena2D.shcn";
    editorView.GetFunctions().CreateNewScene2D("Cena2D.shcn");
    assert(editorView.GetFunctions().IsCurrentSceneUnsaved());
    assert(!fs::exists(projPath / "Scenes" / "Cena2D.shcn"));

    const auto available = editorView.GetFunctions().GetAvailableScenes();
    assert(std::find(available.begin(), available.end(), sceneRel) != available.end());

    // Render the modal with the unsaved scene card visible.
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    // Select the scene: saves it, persists mainScene, closes modal and plays.
    editorView.SelectMainScene(sceneRel);
    assert(!editorView.IsSelectMainSceneModalOpen());
    assert(editorView.IsPlaying());
    assert(editorView.GetFunctions().GetPlayState() == Functions::EditorPlayState::Playing);
    assert(editorView.GetFunctions().GetMainScene() == sceneRel);
    assert(editorView.GetFunctions().HasMainScene());
    assert(fs::exists(projPath / "Scenes" / "Cena2D.shcn"));

    // mainScene is written to project.sharp on disk.
    {
        std::ifstream ps(projPath / "project.sharp");
        std::stringstream ss;
        ss << ps.rdbuf();
        assert(ss.str().find("mainScene=" + sceneRel) != std::string::npos);
    }

    // Stop, then play again: starts immediately without reopening the modal.
    editorView.TriggerPlayToggle();
    assert(!editorView.IsPlaying());
    editorView.TriggerPlayToggle();
    assert(editorView.IsPlaying());
    assert(!editorView.IsSelectMainSceneModalOpen());

    // Reloading the project keeps mainScene, so Play still runs directly.
    assert(editorView.OpenProject(projPath.string()));
    assert(editorView.GetFunctions().HasMainScene());
    assert(editorView.GetFunctions().GetMainScene() == sceneRel);
    assert(!editorView.IsSelectMainSceneModalOpen());

    Interface::ImGuiSoftwareRenderer::Shutdown();
    CleanTestDir(testDir);

    std::cout << "  ✓ Main scene selection & Play flow tests passed!" << std::endl;
}


void TestEditorEmptySceneAndHubNodeFlow() {
    std::cout << "[Test] Editor Empty Scene & Hub Node Flow (Godot-like root node, no initial cube)..." << std::endl;

    const std::string testDir = "SharpTestHubEmptyFlow";
    CleanTestDir(testDir);
    std::string err;
    assert(Functions::MainFunctions::CreateNewProject("EmptyFlowProj", testDir, &err));
    fs::path projPath = fs::path(testDir) / "EmptyFlowProj";

    const int w = 1280;
    const int h = 720;
    Interface::ImGuiSoftwareRenderer::Init(w, h);

    Interface::EditorView editorView;
    // Initial state: no active scene has been created yet
    assert(!editorView.HasActiveScene());

    // Render a frame with the 3 initial buttons: Cena 2D, Cena 3D, Assistente AI
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();

    // Trigger creating Cena 3D
    editorView.GetFunctions().CreateNewScene3D("Cena3D.shcn");
    editorView.SetWorkspaceMode(Interface::WorkspaceMode::Mode3D);
    assert(editorView.HasActiveScene());

    auto root = editorView.GetFunctions().GetRootNode();
    assert(root != nullptr);
    assert(root->name == "Cena 3D");
    assert(root->type == "Cena3D");

    // Must be empty of meshes (no cube!)
    for (const auto& child : root->children) {
        assert(child->type != "MeshInstance3D");
    }

    // Render a frame with active 3D scene (renders sky + grid without cube mesh)
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    editorView.UpdateAndRender();
    ImGui::Render();

    Interface::ImGuiSoftwareRenderer::Shutdown();
    CleanTestDir(testDir);

    std::cout << "  ✓ Editor Empty Scene & Hub Node Flow passed!" << std::endl;
}

#endif // SHARP_TEST_FULL_EDITOR

int main() {
    std::cout << "Running Sharp Engine Editor Test Suite..." << std::endl;
    TestEditorProjectLoadingAndAssets();
    TestEditorSceneHierarchyAndNodes();
    TestSunControlsAndTransformGizmoMath();
    TestSunNodeSyncWithSky();
    TestWaterEffectiveSize();
    TestLight3DSaveLoad();
    TestTransformGizmoDragMath();
    TestAddModelToScene();
    TestEditorScenePersistence();
    TestEditorScriptManagement();
    TestCppProjectExport();
    TestEditorNewScenesInMemory();
    TestEditorModesAndPlayState();
    TestProjectMainSceneSerialization();
#if defined(SHARP_TEST_FULL_EDITOR)
    TestEditorViewUIAndHubFlow();
    TestMeshPreviewModalButtons();
    TestPlayWaterInteraction();
    TestEditorMainScenePlayFlow();
    TestEditorViewportTextureUpdates();
    TestEditorJoystickDirection();
    TestEditorEmptySceneAndHubNodeFlow();
#endif
    std::cout << "All Sharp Engine Editor tests completed successfully!" << std::endl;
    return 0;
}
