#include "Functions/Editor/EditorFunctions.hpp"
#include "Interface/Editor/EditorView.hpp"
#include "Functions/Main/MainFunctions.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include <cassert>
#include <iostream>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using namespace Sharp;

void CleanTestDir(const std::string& path) {
    std::error_code ec;
    if (fs::exists(path, ec)) {
        fs::remove_all(path, ec);
    }
}

void TestEditorProjectLoadingAndAssets() {
    std::cout << "[Test] Editor Project Loading & Asset Subfolder Navigation..." << std::endl;

    const std::string testProjDir = "tests/temp_editor_project";
    CleanTestDir(testProjDir);

    std::string err;
    bool created = Functions::MainFunctions::CreateNewProject("EditorGame", testProjDir, &err);
    assert(created);

    std::string projectPath = (fs::path(testProjDir) / "EditorGame").string();

    // Create sample files in asset subfolders
    fs::path assetsDir = fs::path(projectPath) / "Assets";
    {
        std::ofstream(assetsDir / "3D" / "character.gltf") << "gltf-data";
        std::ofstream(assetsDir / "Images" / "player.png") << "png-data";
        std::ofstream(assetsDir / "Images" / "tileset.png") << "png-data";
        std::ofstream(assetsDir / "Videos" / "intro.mp4") << "mp4-data";
        std::ofstream(assetsDir / "Audio" / "jump.wav") << "wav-data";
        std::ofstream(assetsDir / "Fonts" / "game_font.ttf") << "ttf-data";
        std::ofstream(fs::path(projectPath) / "Scenes" / "Level1.scene") << "scene-data";
        std::ofstream(fs::path(projectPath) / "Scripts" / "PlayerController.cpp") << "code";
    }

    Editor::EditorFunctions editor;
    assert(!editor.IsProjectLoaded());

    bool loaded = editor.LoadProject(projectPath);
    assert(loaded);
    assert(editor.IsProjectLoaded());
    assert(editor.GetCurrentProject().name == "EditorGame");

    // Test asset file listing in subfolders
    auto meshes = editor.GetAssetFiles("3D");
    assert(meshes.size() == 1);
    assert(meshes[0] == "character.gltf");

    auto images = editor.GetAssetFiles("Images");
    assert(images.size() == 2);
    assert(images[0] == "player.png");
    assert(images[1] == "tileset.png");

    auto videos = editor.GetAssetFiles("Videos");
    assert(videos.size() == 1);
    assert(videos[0] == "intro.mp4");

    auto audio = editor.GetAssetFiles("Audio");
    assert(audio.size() == 1);
    assert(audio[0] == "jump.wav");

    auto fonts = editor.GetAssetFiles("Fonts");
    assert(fonts.size() == 1);
    assert(fonts[0] == "game_font.ttf");

    auto scenes = editor.GetScenes();
    assert(scenes.size() == 1);
    assert(scenes[0] == "Level1.scene");

    auto scripts = editor.GetScripts();
    assert(scripts.size() == 1);
    assert(scripts[0] == "PlayerController.cpp");

    editor.CloseProject();
    assert(!editor.IsProjectLoaded());
    assert(editor.GetRootNode() == nullptr);

    CleanTestDir(testProjDir);
    std::cout << "  ✓ Editor project loading & asset navigation tests passed!" << std::endl;
}

void TestSceneNodeHierarchyAndSelection() {
    std::cout << "[Test] Scene Node Hierarchy (Add, Select, Remove)..." << std::endl;

    Editor::EditorFunctions editor;
    const std::string dummyPath = "tests/temp_dummy_node_proj";
    CleanTestDir(dummyPath);
    fs::create_directories(dummyPath);

    assert(editor.LoadProject(dummyPath));
    auto root = editor.GetRootNode();
    assert(root != nullptr);
    assert(root->name == "Root");

    // Default node should include MainCamera child
    assert(!root->children.empty());
    assert(root->children[0]->name == "MainCamera");

    // Add 2D nodes
    auto sprite = editor.AddNode(root, "PlayerSprite", "Sprite2D");
    assert(sprite != nullptr);
    assert(sprite->name == "PlayerSprite");
    assert(sprite->type == "Sprite2D");
    assert(sprite->Is2D());
    assert(editor.GetSelectedNodeId() == sprite->id);
    assert(editor.GetSelectedNode() == sprite);

    // Add 3D nodes
    auto mesh = editor.AddNode(root, "EnemyMesh", "MeshInstance3D");
    assert(mesh != nullptr);
    assert(mesh->name == "EnemyMesh");
    assert(mesh->type == "MeshInstance3D");
    assert(mesh->Is3D());
    assert(editor.GetSelectedNode() == mesh);

    // Add child to sprite
    auto weapon = editor.AddNode(sprite, "Sword", "Sprite2D");
    assert(weapon != nullptr);
    assert(sprite->children.size() == 1);
    assert(sprite->children[0] == weapon);

    // Selection
    editor.SelectNode(sprite->id);
    assert(editor.GetSelectedNode() == sprite);

    // Remove child
    uint32_t weaponId = weapon->id;
    assert(editor.RemoveNode(weaponId));
    assert(sprite->children.empty());
    assert(editor.FindNodeById(weaponId) == nullptr);

    // Remove root should fail
    assert(!editor.RemoveNode(root->id));

    CleanTestDir(dummyPath);
    std::cout << "  ✓ Scene node hierarchy tests passed!" << std::endl;
}

void TestEditorModesAndPlayState() {
    std::cout << "[Test] Editor View Modes & Play States..." << std::endl;

    Editor::EditorFunctions editor;

    // ViewMode 2D vs 3D
    assert(editor.GetViewMode() == Editor::EditorViewMode::Mode2D);
    editor.SetViewMode(Editor::EditorViewMode::Mode3D);
    assert(editor.GetViewMode() == Editor::EditorViewMode::Mode3D);
    editor.SetViewMode(Editor::EditorViewMode::Mode2D);
    assert(editor.GetViewMode() == Editor::EditorViewMode::Mode2D);

    // PlayState
    assert(editor.GetPlayState() == Editor::EditorPlayState::Stopped);
    editor.SetPlayState(Editor::EditorPlayState::Playing);
    assert(editor.GetPlayState() == Editor::EditorPlayState::Playing);
    editor.SetPlayState(Editor::EditorPlayState::Paused);
    assert(editor.GetPlayState() == Editor::EditorPlayState::Paused);
    editor.SetPlayState(Editor::EditorPlayState::Stopped);
    assert(editor.GetPlayState() == Editor::EditorPlayState::Stopped);

    std::cout << "  ✓ Editor view modes & play states tests passed!" << std::endl;
}

void TestEditorViewHeadlessRenderingAndTransitions() {
    std::cout << "[Test] EditorView Headless Rendering & Hub Transitions..." << std::endl;

    const std::string projDir = "tests/temp_editor_render_proj";
    CleanTestDir(projDir);
    Functions::MainFunctions::CreateNewProject("RenderGame", projDir);
    std::string projPath = (fs::path(projDir) / "RenderGame").string();

    const int w = 1024;
    const int h = 720;
    Interface::ImGuiSoftwareRenderer::Init(w, h);

    Renderer::Framebuffer fb(w, h, Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));

    Interface::EditorView editorView;
    assert(editorView.OpenProject(projPath));
    assert(!editorView.ShouldReturnToHub());

    // Render several frames of the editor
    for (int frame = 0; frame < 5; ++frame) {
        Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
        editorView.UpdateAndRender(1.0f / 60.0f);
        ImGui::Render();

        fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
        Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);
    }

    // Verify non-empty rendering (editor pixels drawn on top of clear color)
    bool hasPixels = false;
    for (size_t i = 0; i < fb.GetPixelCount(); ++i) {
        if (fb.GetPixels32()[i] != Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f).ToRGBA8()) {
            hasPixels = true;
            break;
        }
    }
    assert(hasPixels);

    // Test mobile landscape compact resolution
    const int mobileW = 800;
    const int mobileH = 480;
    Interface::ImGuiSoftwareRenderer::Init(mobileW, mobileH);
    Renderer::Framebuffer fbMobile(mobileW, mobileH, Renderer::Color::Black);

    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, mobileW, mobileH);
    editorView.UpdateAndRender(1.0f / 60.0f);
    ImGui::Render();
    fbMobile.Clear(Renderer::Color::Black);
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fbMobile);

    bool mobileHasPixels = false;
    for (size_t i = 0; i < fbMobile.GetPixelCount(); ++i) {
        if (fbMobile.GetPixels32()[i] != Renderer::Color::Black.ToRGBA8()) {
            mobileHasPixels = true;
            break;
        }
    }
    assert(mobileHasPixels);

    Interface::ImGuiSoftwareRenderer::Shutdown();
    CleanTestDir(projDir);
    std::cout << "  ✓ EditorView headless rendering and transitions tests passed!" << std::endl;
}

int main() {
    std::cout << "Running Sharp Engine Editor Test Suite..." << std::endl;
    TestEditorProjectLoadingAndAssets();
    TestSceneNodeHierarchyAndSelection();
    TestEditorModesAndPlayState();
    TestEditorViewHeadlessRenderingAndTransitions();
    std::cout << "All Sharp Engine Editor tests passed successfully!" << std::endl;
    return 0;
}
