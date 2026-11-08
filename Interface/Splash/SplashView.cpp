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
    float glow = m_Functions.GetGlow();

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImVec2 screenCenter(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);

    // Responsive scaling: adapt nicely to mobile portrait, landscape, and desktop
    float minDim = std::min(io.DisplaySize.x, io.DisplaySize.y);
    float dynamicBase = std::clamp(minDim * 0.42f, 180.0f, m_BaseLogoSize);
    float logoW = dynamicBase * scale;
    float logoH = dynamicBase * scale;
    ImVec2 logoCenter(screenCenter.x, screenCenter.y - (io.DisplaySize.y * 0.06f));

    // Modern backdrop glowing aura effect behind the logo
    if (glow > 0.01f) {
        float glowRadius = (logoW * 0.52f);
        // Concentric soft radial circles for luminous cyan-blue energy aura
        for (int ring = 3; ring >= 1; --ring) {
            float r = glowRadius * (1.0f + static_cast<float>(ring) * 0.18f);
            float ringAlpha = glow * (0.12f / static_cast<float>(ring));
            ImU32 auraCol = IM_COL32(56, 189, 248, static_cast<int>(ringAlpha * 255.0f));
            drawList->AddCircleFilled(logoCenter, r, auraCol, 24);
        }
    }

    ImVec2 pMin(logoCenter.x - logoW * 0.5f, logoCenter.y - logoH * 0.5f);
    ImVec2 pMax(logoCenter.x + logoW * 0.5f, logoCenter.y + logoH * 0.5f);

    ImU32 tintCol = IM_COL32(255, 255, 255, static_cast<int>(alpha * 255.0f));

    if (m_LogoTextureID != 0) {
        // Draw centered scaled logo quad with alpha modulation
        drawList->AddImage(m_LogoTextureID, pMin, pMax, ImVec2(0, 0), ImVec2(1, 1), tintCol);
    }

    // Engine Title text below logo with 1.6x font scale for prominent readability
    std::string titleText = "SHARP ENGINE";
    float titleFontScale = 1.6f;
    ImVec2 baseTitleSize = ImGui::CalcTextSize(titleText.c_str());
    ImVec2 scaledTitleSize(baseTitleSize.x * titleFontScale, baseTitleSize.y * titleFontScale);
    ImVec2 titlePos(screenCenter.x - scaledTitleSize.x * 0.5f, pMax.y + 22.0f);

    ImU32 textCol = IM_COL32(240, 246, 252, static_cast<int>(alpha * 255.0f));
    ImGui::SetWindowFontScale(titleFontScale);
    drawList->AddText(ImGui::GetFont(), ImGui::GetFontSize() * titleFontScale, titlePos, textCol, titleText.c_str());

    // Elegant animated glowing accent bar below title
    float barWidth = std::min(scaledTitleSize.x * 1.25f, 220.0f);
    float barY = titlePos.y + scaledTitleSize.y + 10.0f;
    float barProgress = std::clamp(m_Functions.GetTotalElapsedTime() / m_Functions.GetTotalDuration(), 0.0f, 1.0f);
    float activeBarWidth = barWidth * barProgress;

    // Background track line
    ImU32 barTrackCol = IM_COL32(40, 50, 65, static_cast<int>(alpha * 180.0f));
    drawList->AddLine(
        ImVec2(screenCenter.x - barWidth * 0.5f, barY),
        ImVec2(screenCenter.x + barWidth * 0.5f, barY),
        barTrackCol, 2.5f
    );
    // Active glowing bar line
    ImU32 barGlowCol = IM_COL32(56, 189, 248, static_cast<int>(alpha * 255.0f));
    drawList->AddLine(
        ImVec2(screenCenter.x - barWidth * 0.5f, barY),
        ImVec2(screenCenter.x - barWidth * 0.5f + activeBarWidth, barY),
        barGlowCol, 2.5f
    );

    // Subtitle text below accent bar
    std::string subText = "Precision. Speed. Simplicity.";
    float subFontScale = 1.15f;
    ImVec2 baseSubSize = ImGui::CalcTextSize(subText.c_str());
    ImVec2 scaledSubSize(baseSubSize.x * subFontScale, baseSubSize.y * subFontScale);
    ImVec2 subPos(screenCenter.x - scaledSubSize.x * 0.5f, barY + 14.0f);
    ImU32 subCol = IM_COL32(148, 163, 184, static_cast<int>(alpha * 230.0f));
    drawList->AddText(ImGui::GetFont(), ImGui::GetFontSize() * subFontScale, subPos, subCol, subText.c_str());

    // Reset font scale
    ImGui::SetWindowFontScale(1.0f);

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

} // namespace Sharp::Interface
