#include "Engine/2D/Engine2D.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include "Interface/Main/MainView.hpp"
#include <iostream>
#include <memory>

using namespace Sharp;

int main(int argc, char** argv) {
    std::cout << "Starting Sharp Engine Project Hub..." << std::endl;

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
    winConfig.title = "Sharp Engine - Project Hub";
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

    auto framebuffer = std::make_shared<Renderer::Framebuffer>(screenWidth, screenHeight, Renderer::Color(0.12f, 0.14f, 0.18f, 1.0f));

    // Initialize ImGui Software Renderer & MainView
    Interface::ImGuiSoftwareRenderer::Init(screenWidth, screenHeight);

    Interface::MainView mainView;
    mainView.Initialize("Saves/projects.cfg");

    std::cout << "Sharp Engine Project Hub ready." << std::endl;
    if (window->IsHeadless()) {
        std::cout << "Running in headless mode." << std::endl;
    }

    bool running = true;
    int32_t frameCount = 0;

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

        if (Input::Input::IsKeyDown(Input::KeyCode::Escape) && !mainView.IsCreateModalOpen() && !mainView.IsImportModalOpen() && !mainView.IsDeleteModalOpen()) {
            running = false;
            break;
        }

        // ImGui frame update
        Interface::ImGuiSoftwareRenderer::NewFrame(dt, window->GetWidth(), window->GetHeight());

        // Update and render Project Hub UI
        mainView.UpdateAndRender();

        ImGui::Render();

        // Clear Framebuffer and draw ImGui DrawData
        framebuffer->Clear(Renderer::Color(0.11f, 0.11f, 0.14f, 1.0f));
        Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), *framebuffer);

        // Present to Window
        window->Present(*framebuffer);

        frameCount++;
        if (window->IsHeadless() && frameCount >= 30) {
            std::cout << "Headless execution completed " << frameCount << " frames successfully." << std::endl;
            break;
        }
    }

    Interface::ImGuiSoftwareRenderer::Shutdown();
    window->Close();
    std::cout << "Sharp Engine Project Hub closed gracefully." << std::endl;
    return 0;
}
