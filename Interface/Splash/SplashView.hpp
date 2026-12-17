#pragma once

#include "Functions/Splash/SplashFunctions.hpp"
#include "Engine/2D/Renderer/Texture2D.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include <memory>
#include <string>

namespace Sharp::Interface {

class SplashView {
public:
    SplashView();
    ~SplashView();

    // Loads the transparent logo (just the S with the panther inside, no image
    // background) and registers it with ImGuiSoftwareRenderer. Falls back to
    // logoPath when the transparent asset is unavailable.
    bool Initialize(const std::string& logoPath = "Logo/logo-transparent.png");

    // Updates logic and renders the splash view into ImGui
    void UpdateAndRender(float deltaTime);

    // Access to underlying splash logic
    [[nodiscard]] Functions::SplashFunctions& GetFunctions() noexcept { return m_Functions; }
    [[nodiscard]] const Functions::SplashFunctions& GetFunctions() const noexcept { return m_Functions; }

    [[nodiscard]] bool IsFinished() const noexcept { return m_Functions.IsFinished(); }

    void SetBaseLogoSize(float size) noexcept { m_BaseLogoSize = size; }
    [[nodiscard]] float GetBaseLogoSize() const noexcept { return m_BaseLogoSize; }

private:
    Functions::SplashFunctions m_Functions;
    std::shared_ptr<Renderer::Texture2D> m_LogoTexture;
    ImTextureID m_LogoTextureID = 0;
    float m_BaseLogoSize = 460.0f; // Logo grande e limpa, pensada para mobile
};

} // namespace Sharp::Interface
