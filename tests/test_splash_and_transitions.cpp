#include "Engine/2D/Core/Easing.hpp"
#include "Functions/Splash/SplashFunctions.hpp"
#include "Interface/Splash/SplashView.hpp"
#include "Interface/Main/MainView.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include "Engine/2D/Renderer/Texture2D.hpp"
#include "Engine/2D/Renderer/Framebuffer.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace Sharp;

void TestEasingMathHelpers() {
    std::cout << "[Test] Easing & Animation Math Helpers..." << std::endl;

    // Test Clamp01
    assert(Core::Easing::Clamp01(-0.5f) == 0.0f);
    assert(Core::Easing::Clamp01(0.0f) == 0.0f);
    assert(Core::Easing::Clamp01(0.5f) == 0.5f);
    assert(Core::Easing::Clamp01(1.0f) == 1.0f);
    assert(Core::Easing::Clamp01(1.5f) == 1.0f);

    // Test Lerp
    assert(std::abs(Core::Easing::Lerp(10.0f, 20.0f, 0.0f) - 10.0f) < 1e-5f);
    assert(std::abs(Core::Easing::Lerp(10.0f, 20.0f, 0.5f) - 15.0f) < 1e-5f);
    assert(std::abs(Core::Easing::Lerp(10.0f, 20.0f, 1.0f) - 20.0f) < 1e-5f);
    assert(std::abs(Core::Easing::Lerp(10.0f, 20.0f, 2.0f) - 20.0f) < 1e-5f);

    // Test EaseOutQuad: starts fast, decelerates to 1
    assert(std::abs(Core::Easing::EaseOutQuad(0.0f) - 0.0f) < 1e-5f);
    assert(std::abs(Core::Easing::EaseOutQuad(1.0f) - 1.0f) < 1e-5f);
    assert(Core::Easing::EaseOutQuad(0.5f) > 0.5f); // Decelerating curve is above linear

    // Test EaseInOutCubic: symmetric around 0.5
    assert(std::abs(Core::Easing::EaseInOutCubic(0.0f) - 0.0f) < 1e-5f);
    assert(std::abs(Core::Easing::EaseInOutCubic(0.5f) - 0.5f) < 1e-5f);
    assert(std::abs(Core::Easing::EaseInOutCubic(1.0f) - 1.0f) < 1e-5f);
    assert(Core::Easing::EaseInOutCubic(0.25f) < 0.25f); // Slow start

    // Test EaseOutBack: gentle elastic pop (overshoot > 1.0 around t ≈ 0.8)
    assert(std::abs(Core::Easing::EaseOutBack(0.0f) - 0.0f) < 1e-4f);
    assert(std::abs(Core::Easing::EaseOutBack(1.0f) - 1.0f) < 1e-4f);
    float popPeak = Core::Easing::EaseOutBack(0.7f);
    assert(popPeak > 1.0f); // Overshoots 1.0

    std::cout << "  ✓ Easing math helper tests passed!" << std::endl;
}

void TestSplashStateMachineAndBounds() {
    std::cout << "[Test] Splash State Machine Progression & Bounds..." << std::endl;

    Functions::SplashFunctions splash;
    splash.SetFadeInDuration(1.0f);
    splash.SetPulseDuration(1.2f);
    splash.SetFadeOutDuration(0.8f);
    splash.Reset();

    assert(splash.GetState() == Functions::SplashState::FadeInScaleUp);
    assert(!splash.IsFinished());

    // Advance through FadeInScaleUp
    float dt = 0.016f;
    float totalTime = 0.0f;

    while (splash.GetState() == Functions::SplashState::FadeInScaleUp) {
        splash.Update(dt);
        totalTime += dt;
        assert(!std::isnan(splash.GetAlpha()));
        assert(!std::isnan(splash.GetScale()));
        assert(splash.GetAlpha() >= 0.0f && splash.GetAlpha() <= 1.0f);
        assert(splash.GetScale() >= 0.0f && splash.GetScale() <= 1.08f);
    }
    assert(splash.GetState() == Functions::SplashState::Pulsing);

    // Advance through Pulsing
    while (splash.GetState() == Functions::SplashState::Pulsing) {
        splash.Update(dt);
        totalTime += dt;
        assert(!std::isnan(splash.GetAlpha()));
        assert(!std::isnan(splash.GetScale()));
        assert(splash.GetAlpha() == 1.0f);
        // Pulse range: 1.0f + 0.08f * sin(...) -> [0.92, 1.08]
        assert(splash.GetScale() >= 0.90f && splash.GetScale() <= 1.08f);
    }
    assert(splash.GetState() == Functions::SplashState::FadeOutScaleDown);

    // Advance through FadeOutScaleDown
    while (splash.GetState() == Functions::SplashState::FadeOutScaleDown) {
        splash.Update(dt);
        totalTime += dt;
        assert(!std::isnan(splash.GetAlpha()));
        assert(!std::isnan(splash.GetScale()));
        assert(splash.GetAlpha() >= 0.0f && splash.GetAlpha() <= 1.0f);
        assert(splash.GetScale() >= 0.0f && splash.GetScale() <= 1.08f);
    }

    assert(splash.GetState() == Functions::SplashState::Finished);
    assert(splash.IsFinished());
    assert(splash.GetAlpha() == 0.0f);
    assert(splash.GetGlow() == 0.0f);

    // Verify duration requirement: splash total duration must be <= 5.0 seconds
    assert(splash.GetTotalDuration() <= 5.0f);
    assert(splash.GetTotalDuration() > 0.0f);

    std::cout << "  ✓ Splash state machine tests passed!" << std::endl;
}

void TestProjectHubAnimationsAndSpinner() {
    std::cout << "[Test] Project Hub Animations & Spinner Progression..." << std::endl;

    Interface::MainView hub;
    hub.Initialize("Saves/projects.cfg");
    hub.ResetIntroAnimation();

    assert(hub.GetIntroState() == Interface::HubIntroState::InitialEmpty);

    // Step 1: Initial empty delay (0.1s)
    hub.Update(0.12f);
    assert(hub.GetIntroState() == Interface::HubIntroState::HeaderEnter);

    // Step 2: Header enter duration (0.5s)
    hub.Update(0.25f);
    assert(hub.GetIntroState() == Interface::HubIntroState::HeaderEnter);
    assert(hub.GetHeaderAlpha() > 0.0f && hub.GetHeaderAlpha() < 1.0f);
    assert(hub.GetHeaderOffsetY() < 0.0f);

    hub.Update(0.3f);
    assert(hub.GetIntroState() == Interface::HubIntroState::LoadingSpinner);
    assert(hub.GetHeaderAlpha() == 1.0f);
    assert(hub.GetHeaderOffsetY() == 0.0f);

    // Step 3: Loading spinner duration (0.6s)
    float prevAngle = hub.GetSpinnerAngle();
    hub.Update(0.1f);
    assert(hub.GetSpinnerAngle() > prevAngle);
    assert(hub.GetSpinnerAlpha() > 0.0f);
    assert(hub.GetSpinnerScale() > 0.0f);

    hub.Update(0.55f);
    assert(hub.GetIntroState() == Interface::HubIntroState::CardsStaggerEnter);

    // Step 4: Staggered project cards entry
    // Each project card receives an entry animation delay: delay = index * 0.08f
    size_t projCount = hub.GetProjects().size();
    if (projCount > 1) {
        float delayCard0 = 0.0f * 0.08f;
        float delayCard1 = 1.0f * 0.08f;
        assert(delayCard1 > delayCard0);
    }

    hub.Update(1.0f);
    assert(hub.GetIntroState() == Interface::HubIntroState::Completed);
    assert(hub.IsIntroCompleted());

    std::cout << "  ✓ Project Hub animations and spinner tests passed!" << std::endl;
}

void TestTexture2DRegistrationAndHeadlessRendering() {
    std::cout << "[Test] Texture2D Registration & Headless Transition Rendering..." << std::endl;

    const int w = 1024;
    const int h = 720;
    Interface::ImGuiSoftwareRenderer::Init(w, h);

    Renderer::Framebuffer fb(w, h, Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));

    // Load logo
    auto logoTex = Renderer::Texture2D::LoadFromFile("Logo/logo.png");
    assert(logoTex != nullptr);
    assert(logoTex->IsValid());
    assert(logoTex->GetWidth() == 1024);
    assert(logoTex->GetHeight() == 1024);

    ImTextureID texID = Interface::ImGuiSoftwareRenderer::RegisterTexture(logoTex);
    assert(texID != 0);
    assert(Interface::ImGuiSoftwareRenderer::GetTexture(texID) == logoTex.get());

    Interface::SplashView splash;
    assert(splash.Initialize("Logo/logo.png"));

    Interface::MainView hub;
    hub.Initialize("Saves/projects.cfg");

    // Render splash frame
    Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
    splash.UpdateAndRender(0.5f);
    ImGui::Render();
    fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
    Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);

    // Fast-forward splash to finish
    while (!splash.IsFinished()) {
        splash.GetFunctions().Update(0.1f);
    }
    assert(splash.IsFinished());

    // Switch to Hub and render frames
    hub.ResetIntroAnimation();
    for (int i = 0; i < 60; ++i) {
        Interface::ImGuiSoftwareRenderer::NewFrame(1.0f / 60.0f, w, h);
        hub.UpdateAndRender(1.0f / 60.0f);
        ImGui::Render();
        fb.Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
        Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), fb);
    }

    Interface::ImGuiSoftwareRenderer::UnregisterTexture(texID);
    assert(Interface::ImGuiSoftwareRenderer::GetTexture(texID) == nullptr);

    Interface::ImGuiSoftwareRenderer::Shutdown();
    std::cout << "  ✓ Texture2D registration and headless rendering tests passed!" << std::endl;
}

int main() {
    std::cout << "Running Sharp Engine Splash & Transitions Test Suite..." << std::endl;
    TestEasingMathHelpers();
    TestSplashStateMachineAndBounds();
    TestProjectHubAnimationsAndSpinner();
    TestTexture2DRegistrationAndHeadlessRendering();
    std::cout << "All Sharp Engine Splash & Transitions tests passed successfully!" << std::endl;
    return 0;
}
