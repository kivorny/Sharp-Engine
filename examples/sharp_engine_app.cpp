#include "Engine/2D/Engine2D.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include "Interface/Splash/SplashView.hpp"
#include "Interface/Main/MainView.hpp"
#include "Interface/Editor/EditorView.hpp"
#include <iostream>
#include <memory>
#include <string>

using namespace Sharp;

enum class AppState {
    Splash,
    MainHub,
    Editor
};

int main(int argc, char** argv) {
    std::cout << "Starting Sharp Engine Interactive Application..." << std::endl;

    bool forceHeadless = false;
    bool startFullscreen = false;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--headless" || arg == "-h") {
            forceHeadless = true;
        } else if (arg == "--fullscreen" || arg == "-f") {
            startFullscreen = true;
        }
    }

    const int32_t screenWidth = 1024;
    const int32_t screenHeight = 720;

    Renderer::WindowConfig winConfig;
    winConfig.title = "Sharp Engine";
    winConfig.width = screenWidth;
    winConfig.height = screenHeight;
    winConfig.fullscreen = startFullscreen;
    winConfig.headless = forceHeadless;

    auto window = Renderer::Window2D::Create(winConfig);
    if (!window || !window->IsOpen()) {
        std::cerr << "Window creation in native mode failed or display unavailable, falling back to headless..." << std::endl;
        winConfig.headless = true;
        window = Renderer::Window2D::Create(winConfig);
    }

    if (!window || !window->IsOpen()) {
        std::cerr << "Failed to initialize Window2D." << std::endl;
        return 1;
    }

    Time2D::SetTargetFPS(60);

    auto framebuffer = std::make_shared<Renderer::Framebuffer>(
        screenWidth, screenHeight, Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f)
    );

    // Initialize ImGui Software Renderer
    Interface::ImGuiSoftwareRenderer::Init(screenWidth, screenHeight);

    // Initialize Views
    Interface::SplashView splashView;
    splashView.Initialize("Logo/logo.png");

    Interface::MainView mainView;
    mainView.Initialize("Saves/projects.cfg");

    Interface::EditorView editorView;

    AppState currentState = AppState::Splash;
    std::cout << "Sharp Engine Application initialized. Starting at Splash Screen." << std::endl;

    if (window->IsHeadless()) {
        std::cout << "Running in headless mode." << std::endl;
    }

    bool running = true;
    int32_t frameCount = 0;
    const int32_t maxHeadlessFrames = 120; // 120 frames across splash and hub transition

    while (running && window->IsOpen()) {
        Time2D::Update();
        float dt = Time2D::GetDeltaTime();
        if (dt <= 0.0f || dt > 0.1f) {
            dt = 1.0f / 60.0f;
        }

        Input::Input::NewFrame();
        if (!window->PollEvents()) {
            break;
        }

        // Toggle Fullscreen on F11 key
        if (Input::Input::IsKeyPressed(Input::KeyCode::F11)) {
            window->SetFullscreen(!window->IsFullscreen());
        }

        // Close on Escape when no modal is open in MainView
        if (Input::Input::IsKeyDown(Input::KeyCode::Escape)) {
            if (currentState == AppState::Splash ||
                (currentState == AppState::MainHub &&
                 !mainView.IsCreateModalOpen() && !mainView.IsImportModalOpen() && !mainView.IsDeleteModalOpen())) {
                running = false;
                break;
            }
        }

        // ImGui frame update
        Interface::ImGuiSoftwareRenderer::NewFrame(dt, window->GetWidth(), window->GetHeight());

        // State Machine Transition
        if (currentState == AppState::Splash) {
            splashView.UpdateAndRender(dt);
            if (splashView.IsFinished()) {
                currentState = AppState::MainHub;
                mainView.ResetIntroAnimation();
                std::cout << "Splash screen finished. Transitioned to Main Project Hub." << std::endl;
            }
        } else if (currentState == AppState::MainHub) {
            if (mainView.HasProjectToOpen()) {
                std::string projPath = mainView.GetProjectToOpenPath();
                mainView.ClearProjectToOpen();
                if (editorView.OpenProject(projPath)) {
                    currentState = AppState::Editor;
                    std::cout << "Transitioned from Main Hub to Editor for: " << projPath << std::endl;
                }
            } else {
                mainView.UpdateAndRender(dt);
            }
        } else if (currentState == AppState::Editor) {
            editorView.UpdateAndRender(dt);
            if (editorView.ShouldReturnToHub()) {
                editorView.ClearReturnToHub();
                currentState = AppState::MainHub;
                mainView.Initialize("Saves/projects.cfg");
                mainView.SkipIntroAnimation();
                std::cout << "Transitioned from Editor back to Main Project Hub." << std::endl;
            }
        }

        ImGui::Render();

        // Clear Framebuffer and draw ImGui DrawData
        // Theme background (#0d1117)
        framebuffer->Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
        Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), *framebuffer);

        // Present to Window
        window->Present(*framebuffer);

        frameCount++;
        if (window->IsHeadless() && frameCount >= maxHeadlessFrames) {
            std::cout << "Headless execution completed " << frameCount << " frames successfully across transitions." << std::endl;
            break;
        }
    }

    Interface::ImGuiSoftwareRenderer::Shutdown();
    window->Close();
    std::cout << "Sharp Engine Application closed gracefully." << std::endl;
    return 0;
}
