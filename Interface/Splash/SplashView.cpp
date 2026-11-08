#include "Interface/Splash/SplashView.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include <iostream>

namespace Sharp::Interface {

SplashView::SplashView() = default;

SplashView::~SplashView() {
    if (m_LogoTextureID != 0) {
        ImGuiSoftwareRenderer::UnregisterTexture(m_LogoTextureID);
        m_LogoTextureID = 0;
    }
}

bool SplashView::Initialize(const std::string& logoPath) {
    m_LogoTexture = Renderer::Texture2D::LoadFromFile(logoPath);
    if (!m_LogoTexture || !m_LogoTexture->IsValid()) {
        std::cerr << "[SplashView] Warning: Could not load logo from " << logoPath << std::endl;
        return false;
    }

    m_LogoTextureID = ImGuiSoftwareRenderer::RegisterTexture(m_LogoTexture);
    m_Functions.Reset();
    return true;
}

void SplashView::UpdateAndRender(float deltaTime) {
    m_Functions.Update(deltaTime);

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);

    // Clean dark engine theme background (#0d1117 / #161b22)
    // 0x0d = 13, 0x11 = 17, 0x17 = 23 -> (13/255, 17/255, 23/255)
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.051f, 0.067f, 0.090f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

    ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoDecoration |
                                   ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoResize |
                                   ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::Begin("##SharpSplashView", nullptr, windowFlags);

    float alpha = m_Functions.GetAlpha();
    float scale = m_Functions.GetScale();

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImVec2 screenCenter(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);

    // Compute scaled dimensions of logo centered on screen
    float logoW = m_BaseLogoSize * scale;
    float logoH = m_BaseLogoSize * scale;
    ImVec2 pMin(screenCenter.x - logoW * 0.5f, screenCenter.y - logoH * 0.5f - 20.0f);
    ImVec2 pMax(screenCenter.x + logoW * 0.5f, screenCenter.y + logoH * 0.5f - 20.0f);

    ImU32 tintCol = IM_COL32(255, 255, 255, static_cast<int>(alpha * 255.0f));

    if (m_LogoTextureID != 0) {
        // Draw centered scaled logo quad with alpha modulation
        drawList->AddImage(m_LogoTextureID, pMin, pMax, ImVec2(0, 0), ImVec2(1, 1), tintCol);
    }

    // Engine Title text below logo
    std::string titleText = "SHARP ENGINE";
    ImVec2 textSize = ImGui::CalcTextSize(titleText.c_str());
    ImVec2 textPos(screenCenter.x - textSize.x * 0.5f, pMax.y + 24.0f);

    ImU32 textCol = IM_COL32(220, 230, 245, static_cast<int>(alpha * 255.0f));
    drawList->AddText(textPos, textCol, titleText.c_str());

    std::string subText = "Precision. Speed. Simplicity.";
    ImVec2 subSize = ImGui::CalcTextSize(subText.c_str());
    ImVec2 subPos(screenCenter.x - subSize.x * 0.5f, textPos.y + textSize.y + 6.0f);
    ImU32 subCol = IM_COL32(120, 140, 165, static_cast<int>(alpha * 220.0f));
    drawList->AddText(subPos, subCol, subText.c_str());

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

} // namespace Sharp::Interface
