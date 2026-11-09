#include "Functions/Main/MainFunctions.hpp"
#include "Interface/Main/MainView.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include "Engine/2D/Engine2D.hpp"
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

void TestProjectNameValidation() {
    std::cout << "[Test] Project Name Validation..." << std::endl;

    std::string err;
    // Valid names
    assert(Functions::MainFunctions::ValidateProjectName("MyGame", &err));
    assert(Functions::MainFunctions::ValidateProjectName("Game_2D", &err));
    assert(Functions::MainFunctions::ValidateProjectName("Zone-Hero", &err));
    assert(Functions::MainFunctions::ValidateProjectName("Projeto 2026", &err));

    // Invalid names: empty or spaces
    assert(!Functions::MainFunctions::ValidateProjectName("", &err));
    assert(!err.empty());

    assert(!Functions::MainFunctions::ValidateProjectName("   ", &err));
    assert(!err.empty());

    // Invalid filesystem characters
    assert(!Functions::MainFunctions::ValidateProjectName("Game/Bad", &err));
    assert(!Functions::MainFunctions::ValidateProjectName("Game\\Bad", &err));
    assert(!Functions::MainFunctions::ValidateProjectName("Game:Bad", &err));
    assert(!Functions::MainFunctions::ValidateProjectName("Game*Bad", &err));
    assert(!Functions::MainFunctions::ValidateProjectName("Game?Bad", &err));
    assert(!Functions::MainFunctions::ValidateProjectName("Game\"Bad", &err));
    assert(!Functions::MainFunctions::ValidateProjectName("Game<Bad", &err));
    assert(!Functions::MainFunctions::ValidateProjectName("Game>Bad", &err));
    assert(!Functions::MainFunctions::ValidateProjectName("Game|Bad", &err));

    // Dot or double dot
    assert(!Functions::MainFunctions::ValidateProjectName(".", &err));
    assert(!Functions::MainFunctions::ValidateProjectName("..", &err));

    std::cout << "  ✓ Project Name Validation tests passed!" << std::endl;
}

void TestDefaultProjectsDirectoryAndCreation() {
    std::cout << "[Test] Default Projects Directory & Custom Folder Creation..." << std::endl;

    std::string defaultDir = Functions::MainFunctions::GetDefaultProjectsDirectory();
    assert(!defaultDir.empty());
    assert(defaultDir.find("Documents/Sharp Projects") != std::string::npos ||
           defaultDir.find("Documents") != std::string::npos);

    // Test creating project in default documents directory
    const std::string testDir = "tests/temp_documents/Sharp Projects";
    CleanTestDir("tests/temp_documents");
    std::string err;

    bool ok = Functions::MainFunctions::CreateNewProject("SharpRPG", testDir, "2D", &err);
    assert(ok);
    fs::path expected = fs::path(testDir) / "SharpRPG";
    assert(fs::exists(expected));
    assert(fs::exists(expected / "project.sharp"));
    assert(fs::exists(expected / "Assets"));
    assert(fs::exists(expected / "Scenes"));
    assert(fs::exists(expected / "Scripts"));

    CleanTestDir("tests/temp_documents");
    std::cout << "  ✓ Default Projects Directory tests passed!" << std::endl;
}

void TestProjectCreation2DAnd3D() {
    std::cout << "[Test] Project Creation 2D & 3D (Folders & Metadata)..." << std::endl;

    const std::string testDir = "tests/temp_projects";
    CleanTestDir(testDir);
    const std::string savePath = "tests/temp_saves/projects.cfg";
    CleanTestDir("tests/temp_saves");

    std::string err;

    // 1. Create Unified 2D+3D Project (Default like Godot)
    bool okUni = Functions::MainFunctions::CreateNewProject("TestGameUniversal", testDir, "2D + 3D", &err);
    assert(okUni);
    assert(err.empty());

    fs::path pUni = fs::path(testDir) / "TestGameUniversal";
    assert(fs::exists(pUni));
    assert(fs::is_directory(pUni));
    assert(fs::is_directory(pUni / "Assets"));
    assert(fs::is_directory(pUni / "Scenes"));
    assert(fs::is_directory(pUni / "Scripts"));
    assert(fs::exists(pUni / "project.sharp"));

    std::ifstream fileUni(pUni / "project.sharp");
    assert(fileUni.is_open());
    Functions::ProjectInfo infoUni = Functions::ProjectInfo::Deserialize(fileUni);
    fileUni.close();
    assert(infoUni.name == "TestGameUniversal");
    assert(infoUni.templateType == "2D + 3D");
    assert(infoUni.supports2D);
    assert(infoUni.supports3D);
    assert(infoUni.engineVersion == "0.1.0-alpha");
    assert(infoUni.lastModified > 0);

    // 2. Create 2D Focus Project (Both 2D and 3D supported)
    bool ok2D = Functions::MainFunctions::CreateNewProject("TestGame2D", testDir, "2D", &err);
    assert(ok2D);
    assert(err.empty());

    fs::path p2D = fs::path(testDir) / "TestGame2D";
    assert(fs::exists(p2D));
    assert(fs::is_directory(p2D));
    assert(fs::is_directory(p2D / "Assets"));
    assert(fs::is_directory(p2D / "Scenes"));
    assert(fs::is_directory(p2D / "Scripts"));
    assert(fs::exists(p2D / "project.sharp"));

    // Verify metadata inside project.sharp
    std::ifstream file2D(p2D / "project.sharp");
    assert(file2D.is_open());
    Functions::ProjectInfo info2D = Functions::ProjectInfo::Deserialize(file2D);
    file2D.close();
    assert(info2D.name == "TestGame2D");
    assert(info2D.templateType == "2D");
    assert(info2D.supports2D);
    assert(info2D.supports3D);
    assert(info2D.engineVersion == "0.1.0-alpha");
    assert(info2D.lastModified > 0);

    // 3. Create 3D Focus Project
    bool ok3D = Functions::MainFunctions::CreateNewProject("TestGame3D", testDir, "3D", &err);
    assert(ok3D);

    fs::path p3D = fs::path(testDir) / "TestGame3D";
    assert(fs::exists(p3D));
    assert(fs::is_directory(p3D));
    assert(fs::is_directory(p3D / "Assets"));
    assert(fs::is_directory(p3D / "Scenes"));
    assert(fs::is_directory(p3D / "Scripts"));
    assert(fs::exists(p3D / "project.sharp"));

    std::ifstream file3D(p3D / "project.sharp");
    assert(file3D.is_open());
    Functions::ProjectInfo info3D = Functions::ProjectInfo::Deserialize(file3D);
    file3D.close();
    assert(info3D.name == "TestGame3D");
    assert(info3D.templateType == "3D");
    assert(info3D.supports2D);
    assert(info3D.supports3D);

    // Invalid template rejection
    bool okBad = Functions::MainFunctions::CreateNewProject("BadTemplateProj", testDir, "VR", &err);
    assert(!okBad);
    assert(!err.empty());

    CleanTestDir(testDir);
    CleanTestDir("tests/temp_saves");
    std::cout << "  ✓ Project Creation tests passed!" << std::endl;
}

void TestProjectDirectoryAutoScan() {
    std::cout << "[Test] Project Directory Auto-Scanning (Sharp Projects folder)..." << std::endl;

    const std::string testDir = "tests/temp_auto_scan";
    const std::string savePath = "tests/temp_saves/auto_scan_projects.cfg";
    CleanTestDir(testDir);
    CleanTestDir("tests/temp_saves");
    fs::create_directories(testDir);

    // Place 2 external folders inside the projects directory
    fs::create_directories(fs::path(testDir) / "GameFromExplorer1" / "Assets");
    fs::create_directories(fs::path(testDir) / "GameFromExplorer2");

    std::vector<Functions::ProjectInfo> projects;
    size_t scanned = Functions::MainFunctions::ScanProjectsDirectory(projects, testDir, savePath);
    assert(scanned == 2);
    assert(projects.size() == 2);
    assert(fs::exists(fs::path(testDir) / "GameFromExplorer1" / "project.sharp"));
    assert(fs::exists(fs::path(testDir) / "GameFromExplorer2" / "project.sharp"));

    // Scanning again should discover 0 new projects, but maintain the existing ones
    size_t rescanned = Functions::MainFunctions::ScanProjectsDirectory(projects, testDir, savePath);
    assert(rescanned == 0);
    assert(projects.size() == 2);

    CleanTestDir(testDir);
    CleanTestDir("tests/temp_saves");
    std::cout << "  ✓ Project Directory Auto-Scanning tests passed!" << std::endl;
}

void TestProjectPersistence() {
    std::cout << "[Test] Project List Loading and Saving (projects.cfg)..." << std::endl;

    const std::string savePath = "tests/temp_saves/test_projects.cfg";
    CleanTestDir("tests/temp_saves");

    std::vector<Functions::ProjectInfo> list;
    Functions::ProjectInfo p1;
    p1.name = "GameA";
    p1.path = "/path/to/gameA";
    p1.templateType = "2D";
    p1.engineVersion = "0.1.0-alpha";
    p1.lastModified = 1700000000;
    p1.description = "2D Arcade Game";
    list.push_back(p1);

    Functions::ProjectInfo p2;
    p2.name = "GameB";
    p2.path = "/path/to/gameB";
    p2.templateType = "3D";
    p2.engineVersion = "0.1.0-alpha";
    p2.lastModified = 1700005000;
    p2.description = "3D Action RPG";
    list.push_back(p2);

    bool saved = Functions::MainFunctions::SaveProjectList(list, savePath);
    assert(saved);
    assert(fs::exists(savePath));

    auto loaded = Functions::MainFunctions::LoadProjectList(savePath);
    assert(loaded.size() == 2);
    assert(loaded[0].name == "GameA");
    assert(loaded[0].path == "/path/to/gameA");
    assert(loaded[0].templateType == "2D");
    assert(loaded[0].engineVersion == "0.1.0-alpha");
    assert(loaded[0].lastModified == 1700000000);
    assert(loaded[0].description == "2D Arcade Game");

    assert(loaded[1].name == "GameB");
    assert(loaded[1].templateType == "3D");

    CleanTestDir("tests/temp_saves");
    std::cout << "  ✓ Project Persistence tests passed!" << std::endl;
}

void TestProjectImport() {
    std::cout << "[Test] Project Import Functionality..." << std::endl;

    const std::string testDir = "tests/temp_import_project";
    CleanTestDir(testDir);
    fs::create_directories(testDir);

    // Create a manual project.sharp
    Functions::ProjectInfo original;
    original.name = "ImportedProject";
    original.path = testDir;
    original.templateType = "3D";
    original.engineVersion = "0.1.0-alpha";
    original.description = "An imported sharp project";

    std::ofstream pf(fs::path(testDir) / "project.sharp");
    pf << original.Serialize();
    pf.close();

    std::vector<Functions::ProjectInfo> projectList;
    std::string err;

    // Test import via directory
    bool imported = Functions::MainFunctions::ImportProject(testDir, projectList, &err);
    assert(imported);
    assert(err.empty());
    assert(projectList.size() == 1);
    assert(projectList[0].name == "ImportedProject");
    assert(projectList[0].templateType == "3D");

    // Test import via direct project.sharp file path
    std::string sharpFilePath = (fs::path(testDir) / "project.sharp").string();
    imported = Functions::MainFunctions::ImportProject(sharpFilePath, projectList, &err);
    assert(imported);
    // Should update existing entry, not duplicate
    assert(projectList.size() == 1);

    // Test import invalid path
    bool badImport = Functions::MainFunctions::ImportProject("non/existent/path", projectList, &err);
    assert(!badImport);
    assert(!err.empty());

    CleanTestDir(testDir);
    std::cout << "  ✓ Project Import tests passed!" << std::endl;
}

void TestProjectRemoval() {
    std::cout << "[Test] Project Removal from List and Disk..." << std::endl;

    const std::string testDir = "tests/temp_remove_test";
    CleanTestDir(testDir);

    std::string err;
    Functions::MainFunctions::CreateNewProject("Proj1", testDir, "2D", &err);
    Functions::MainFunctions::CreateNewProject("Proj2", testDir, "3D", &err);

    fs::path p1 = fs::path(testDir) / "Proj1";
    fs::path p2 = fs::path(testDir) / "Proj2";

    std::vector<Functions::ProjectInfo> list;
    Functions::MainFunctions::ImportProject(p1.string(), list);
    Functions::MainFunctions::ImportProject(p2.string(), list);
    assert(list.size() == 2);

    // 1. Remove Proj1 from list only (keep on disk)
    bool removedList = Functions::MainFunctions::RemoveProjectFromList(p1.string(), list, false);
    assert(removedList);
    assert(list.size() == 1);
    assert(list[0].name == "Proj2"); // Proj1 was removed, Proj2 remains
    assert(fs::exists(p1)); // Still on disk

    // 2. Remove remaining from list and delete from disk
    std::string p2Path = list[0].path;
    bool removedDisk = Functions::MainFunctions::RemoveProjectFromList(p2Path, list, true);
    assert(removedDisk);
    assert(list.empty());
    assert(!fs::exists(p2Path)); // Removed from disk

    CleanTestDir(testDir);
    std::cout << "  ✓ Project Removal tests passed!" << std::endl;
}

void TestMainViewUIAndFiltering() {
    std::cout << "[Test] MainView State, Filtering, and Modals..." << std::endl;

    const std::string savePath = "tests/temp_saves/mainview_projects.cfg";
    CleanTestDir("tests/temp_saves");

    // Seed dummy projects
    std::vector<Functions::ProjectInfo> seed;
    Functions::ProjectInfo p1;
    p1.name = "Zone Hero";
    p1.path = "/games/zone_hero";
    p1.templateType = "3D";
    p1.engineVersion = "0.1.0-alpha";
    p1.lastModified = 1000;
    seed.push_back(p1);

    Functions::ProjectInfo p2;
    p2.name = "Pixel Knight";
    p2.path = "/games/pixel_knight";
    p2.templateType = "2D";
    p2.engineVersion = "0.1.0-alpha";
    p2.lastModified = 2000;
    seed.push_back(p2);

    Functions::ProjectInfo p3;
    p3.name = "Space Invaders";
    p3.path = "/games/space_invaders";
    p3.templateType = "2D";
    p3.engineVersion = "0.1.0-alpha";
    p3.lastModified = 3000;
    seed.push_back(p3);

    Functions::MainFunctions::SaveProjectList(seed, savePath);

    Interface::MainView view;
    view.Initialize(savePath);

    assert(view.GetProjects().size() == 3);
    assert(view.GetSelectedIndex() == 0);

    // Test Hub Tabs
    assert(view.GetActiveTab() == Interface::HubTab::Projects);
    view.SetActiveTab(Interface::HubTab::Templates);
    assert(view.GetActiveTab() == Interface::HubTab::Templates);
    view.SetActiveTab(Interface::HubTab::Documentation);
    assert(view.GetActiveTab() == Interface::HubTab::Documentation);
    view.SetActiveTab(Interface::HubTab::Settings);
    assert(view.GetActiveTab() == Interface::HubTab::Settings);
    view.SetActiveTab(Interface::HubTab::Projects);

    // Test Search Filtering
    view.SetSearchFilter("");
    auto all = view.GetFilteredProjectIndices();
    assert(all.size() == 3);

    view.SetSearchFilter("zone");
    auto filtered = view.GetFilteredProjectIndices();
    assert(filtered.size() == 1);
    assert(view.GetProjects()[filtered[0]].name == "Zone Hero");

    view.SetSearchFilter("knight");
    filtered = view.GetFilteredProjectIndices();
    assert(filtered.size() == 1);
    assert(view.GetProjects()[filtered[0]].name == "Pixel Knight");

    view.SetSearchFilter("NON_EXISTENT");
    filtered = view.GetFilteredProjectIndices();
    assert(filtered.empty());

    // Test Category Filtering (0=All, 1=2D, 2=3D, 3=Favorites)
    view.SetSearchFilter("");
    view.SetCategoryFilter(1); // 2D only
    auto cat2D = view.GetFilteredProjectIndices();
    assert(cat2D.size() == 2);

    view.SetCategoryFilter(2); // 3D only
    auto cat3D = view.GetFilteredProjectIndices();
    assert(cat3D.size() == 1);
    assert(view.GetProjects()[cat3D[0]].name == "Zone Hero");

    // Test Favorites
    assert(!view.IsFavorite("/games/zone_hero"));
    view.ToggleFavorite("/games/zone_hero");
    assert(view.IsFavorite("/games/zone_hero"));
    view.SetCategoryFilter(3); // Favorites
    auto catFav = view.GetFilteredProjectIndices();
    assert(catFav.size() == 1);
    assert(view.GetProjects()[catFav[0]].name == "Zone Hero");
    view.SetCategoryFilter(0); // Reset

    // Test Sorting
    view.SetSortMode(Interface::ProjectSortMode::Name);
    auto sortedByName = view.GetFilteredProjectIndices();
    assert(view.GetProjects()[sortedByName[0]].name == "Zone Hero"); // Zone Hero is favorite, stays on top

    view.ToggleFavorite("/games/zone_hero"); // Unfavorite
    sortedByName = view.GetFilteredProjectIndices();
    assert(view.GetProjects()[sortedByName[0]].name == "Pixel Knight");
    assert(view.GetProjects()[sortedByName[1]].name == "Space Invaders");
    assert(view.GetProjects()[sortedByName[2]].name == "Zone Hero");

    // Test Modal Flag toggles
    assert(!view.IsCreateModalOpen());
    view.OpenCreateModal(true);
    assert(view.IsCreateModalOpen());
    view.OpenCreateModal(false);
    assert(!view.IsCreateModalOpen());

    assert(!view.IsImportModalOpen());
    view.OpenImportModal(true);
    assert(view.IsImportModalOpen());
    view.OpenImportModal(false);

    assert(!view.IsDeleteModalOpen());
    view.OpenDeleteModal(true);
    assert(view.IsDeleteModalOpen());
    view.OpenDeleteModal(false);

    CleanTestDir("tests/temp_saves");
    std::cout << "  ✓ MainView state & filtering tests passed!" << std::endl;
}

void TestImGuiSoftwareRendererHeadless() {
    std::cout << "[Test] ImGuiSoftwareRenderer Headless UI Rasterization..." << std::endl;

    const int w = 400;
    const int h = 300;
    Interface::ImGuiSoftwareRenderer::Init(w, h);

    Renderer::Framebuffer fb(w, h, Renderer::Color::Black);

    Interface::MainView view;
    view.Initialize("tests/temp_saves/renderer_projects.cfg");

    // Simulate 3 frames of UI rendering
    for (int frame = 0; frame < 3; ++frame) {
        Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
        view.UpdateAndRender();
        ImGui::Render();

        fb.Clear(Renderer::Color::Black);
        Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);
    }

    // Check that something was rendered (non-black pixels in framebuffer)
    bool hasRenderedPixels = false;
    for (size_t i = 0; i < fb.GetPixelCount(); ++i) {
        if (fb.GetPixels32()[i] != Renderer::Color::Black.ToRGBA8()) {
            hasRenderedPixels = true;
            break;
        }
    }
    assert(hasRenderedPixels);

    Interface::ImGuiSoftwareRenderer::Shutdown();
    CleanTestDir("tests/temp_saves");
    std::cout << "  ✓ ImGuiSoftwareRenderer headless rendering passed!" << std::endl;
}

void TestWindow2DFullscreenConfiguration() {
    std::cout << "[Test] Window2D Fullscreen Configuration & Toggling..." << std::endl;

    // Headless Window with fullscreen config
    Renderer::WindowConfig config;
    config.title = "FullscreenTest";
    config.width = 1280;
    config.height = 720;
    config.fullscreen = true;
    config.headless = true;

    auto win = Renderer::Window2D::Create(config);
    assert(win != nullptr);
    assert(win->IsOpen());
    assert(win->IsFullscreen());
    assert(win->IsHeadless());

    // Toggle fullscreen off
    win->SetFullscreen(false);
    assert(!win->IsFullscreen());

    // Toggle fullscreen on
    win->SetFullscreen(true);
    assert(win->IsFullscreen());

    win->Close();
    std::cout << "  ✓ Window2D Fullscreen tests passed!" << std::endl;
}

void TestMainViewQuickActionsAndMultiBreakpoints() {
    std::cout << "[Test] MainView Multi-Breakpoint Adaptability and Quick Actions..." << std::endl;

    const std::string savePath = "tests/temp_saves/adaptive_projects.cfg";
    CleanTestDir("tests/temp_saves");

    // Populate seed project
    std::vector<Functions::ProjectInfo> seed;
    Functions::ProjectInfo p1;
    p1.name = "Zone Hero Mobile";
    p1.path = "/projects/zone_hero_mobile";
    p1.templateType = "3D";
    p1.engineVersion = "0.1.0-alpha";
    p1.lastModified = 1700000000;
    seed.push_back(p1);

    Functions::ProjectInfo p2;
    p2.name = "Retro Platformer";
    p2.path = "/projects/retro_platformer";
    p2.templateType = "2D";
    p2.engineVersion = "0.1.0-alpha";
    p2.lastModified = 1700005000;
    seed.push_back(p2);

    Functions::MainFunctions::SaveProjectList(seed, savePath);

    Interface::MainView view;
    view.Initialize(savePath);
    view.SkipIntroAnimation();

    // Verify Quick Actions TriggerOpenProject and TriggerRunProject
    assert(view.TriggerOpenProject(0));
    assert(view.GetSelectedIndex() == 0);
    assert(view.GetStatusMessage().find("Zone Hero Mobile") != std::string::npos);

    assert(view.TriggerRunProject(1));
    assert(view.GetSelectedIndex() == 1);
    assert(view.GetStatusMessage().find("Retro Platformer") != std::string::npos);

    // Negative index bounds checking
    assert(!view.TriggerOpenProject(99));
    assert(!view.GetErrorMessage().empty());

    // Test multiple display resolutions:
    // 1. Ultra-compact mobile portrait (360x780)
    // 2. Compact mobile landscape (800x480)
    // 3. Modern Android flagship (1080x2400)
    // 4. Tablet (768x1024)
    // 5. Desktop Full HD (1920x1080)
    struct Resolution {
        int w;
        int h;
        float fontScale;
        const char* name;
    };

    Resolution resolutions[] = {
        {360, 780, 1.0f, "Mobile Portrait (Ultra-Compact 360x780)"},
        {412, 915, 1.1f, "Modern Android Portrait (412x915)"},
        {800, 480, 1.0f, "Mobile Landscape (Compact 800x480)"},
        {1080, 2400, 2.5f, "Flagship Mobile Portrait (1080x2400)"},
        {768, 1024, 1.2f, "Tablet Portrait (768x1024)"},
        {1920, 1080, 1.0f, "Desktop Full HD (1920x1080)"}
    };

    for (const auto& res : resolutions) {
        Interface::ImGuiSoftwareRenderer::Init(res.w, res.h);
        if (res.fontScale > 1.0f) {
            Interface::ImGuiSoftwareRenderer::SetScaleFactor(res.fontScale);
        }
        Renderer::Framebuffer fb(res.w, res.h, Renderer::Color(0.043f, 0.059f, 0.098f, 1.0f));

        Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, res.w, res.h);
        view.UpdateAndRender();
        ImGui::Render();

        fb.Clear(Renderer::Color(0.043f, 0.059f, 0.098f, 1.0f));
        Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

        // Verify non-empty rendering across all resolutions
        bool hasPixels = false;
        for (size_t i = 0; i < fb.GetPixelCount(); ++i) {
            if (fb.GetPixels32()[i] != Renderer::Color(0.043f, 0.059f, 0.098f, 1.0f).ToRGBA8()) {
                hasPixels = true;
                break;
            }
        }
        assert(hasPixels);

        // Test modals rendering in this resolution
        view.OpenCreateModal(true);
        Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, res.w, res.h);
        view.UpdateAndRender();
        ImGui::Render();
        view.OpenCreateModal(false);

        view.OpenImportModal(true);
        Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, res.w, res.h);
        view.UpdateAndRender();
        ImGui::Render();
        view.OpenImportModal(false);

        view.OpenDeleteModal(true);
        Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, res.w, res.h);
        view.UpdateAndRender();
        ImGui::Render();
        view.OpenDeleteModal(false);

        Interface::ImGuiSoftwareRenderer::Shutdown();
    }

    CleanTestDir("tests/temp_saves");
    std::cout << "  ✓ MainView multi-breakpoint adaptability and quick actions tests passed!" << std::endl;
}

void TestMobileTouchScalingAndResponsiveLayout() {
    std::cout << "[Test] Mobile Touch Scaling and Responsive Layout..." << std::endl;

    // Test mobile portrait resolution (e.g. 720 x 1280)
    const int mobileW = 720;
    const int mobileH = 1280;

    Interface::ImGuiSoftwareRenderer::Init(mobileW, mobileH);
    Interface::ImGuiSoftwareRenderer::SetTouchMode(true);
    assert(Interface::ImGuiSoftwareRenderer::IsTouchMode());
    Interface::ImGuiSoftwareRenderer::SetScaleFactor(1.5f);
    assert(std::abs(Interface::ImGuiSoftwareRenderer::GetScaleFactor() - 1.5f) < 1e-4f);

    Renderer::Framebuffer fb(mobileW, mobileH, Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));

    Interface::MainView mobileView;
    mobileView.Initialize("tests/temp_saves/mobile_projects.cfg");
    mobileView.SkipIntroAnimation();

    // Render mobile portrait frames
    for (int frame = 0; frame < 5; ++frame) {
        Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, mobileW, mobileH);
        mobileView.UpdateAndRender();
        ImGui::Render();

        fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
        Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);
    }

    // Verify non-empty framebuffer rendered
    bool hasPixels = false;
    for (size_t i = 0; i < fb.GetPixelCount(); ++i) {
        if (fb.GetPixels32()[i] != Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f).ToRGBA8()) {
            hasPixels = true;
            break;
        }
    }
    assert(hasPixels);

    // Test modals in mobile view
    mobileView.OpenCreateModal(true);
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, mobileW, mobileH);
    mobileView.UpdateAndRender();
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);
    mobileView.OpenCreateModal(false);

    Interface::ImGuiSoftwareRenderer::Shutdown();
    assert(!Interface::ImGuiSoftwareRenderer::IsTouchMode());
    CleanTestDir("tests/temp_saves");
    std::cout << "  ✓ Mobile touch scaling and responsive layout tests passed!" << std::endl;
}

int main() {
    std::cout << "Running Sharp Engine Main (Project Hub) Test Suite..." << std::endl;
    TestProjectNameValidation();
    TestDefaultProjectsDirectoryAndCreation();
    TestProjectCreation2DAnd3D();
    TestProjectDirectoryAutoScan();
    TestProjectPersistence();
    TestProjectImport();
    TestProjectRemoval();
    TestMainViewUIAndFiltering();
    TestWindow2DFullscreenConfiguration();
    TestMainViewQuickActionsAndMultiBreakpoints();
    TestImGuiSoftwareRendererHeadless();
    TestMobileTouchScalingAndResponsiveLayout();
    std::cout << "All Sharp Engine Main tests completed successfully!" << std::endl;
    return 0;
}
