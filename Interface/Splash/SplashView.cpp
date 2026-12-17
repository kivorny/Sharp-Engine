#include "Interface/Splash/SplashView.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <iostream>

namespace Sharp::Interface {

namespace {

// Palette taken from the logo itself: near-black, silver panther, blue eye.
constexpr int kBgTop[3]    = { 10, 15, 26 };    // deep blue-black
constexpr int kBgBottom[3] = { 2, 3, 6 };       // almost pure black
constexpr int kAccent[3]   = { 37, 99, 235 };   // eye blue
constexpr int kAccentHi[3] = { 96, 165, 250 };  // light blue
constexpr int kSilver[3]   = { 235, 240, 248 }; // panther silver
constexpr int kMuted[3]    = { 128, 140, 162 };

inline ImU32 Col(const int c[3], float a) {
    return IM_COL32(c[0], c[1], c[2], static_cast<int>(std::clamp(a, 0.0f, 1.0f) * 255.0f));
}

inline float EaseOutCubic(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    const float f = 1.0f - t;
    return 1.0f - f * f * f;
}

// Draws text with extra tracking (letter spacing), horizontally centered on centerX.
void DrawTrackedText(ImDrawList* dl, ImFont* font, float size, float centerX, float y,
                     ImU32 col, const char* text, float tracking) {
    float total = 0.0f;
    int count = 0;
    for (const char* p = text; *p; ++p, ++count) {
        char buf[2] = { *p, 0 };
        total += font->CalcTextSizeA(size, FLT_MAX, 0.0f, buf).x;
    }
    if (count > 1) total += tracking * static_cast<float>(count - 1);

    float x = centerX - total * 0.5f;
    for (const char* p = text; *p; ++p) {
        char buf[2] = { *p, 0 };
        dl->AddText(font, size, ImVec2(x, y), col, buf);
        x += font->CalcTextSizeA(size, FLT_MAX, 0.0f, buf).x + tracking;
    }
}

} // namespace

SplashView::SplashView() = default;

SplashView::~SplashView() {
    if (m_LogoTextureID != 0) {
        ImGuiSoftwareRenderer::UnregisterTexture(m_LogoTextureID);
        m_LogoTextureID = 0;
    }
}

bool SplashView::Initialize(const std::string& logoPath) {
    // Prefer the transparent cut-out (just the S with the panther inside) so
    // no square image background shows on the splash. Fall back to the
    // requested path when the transparent asset is not available.
    const std::array<std::string, 3> candidates = {
        "Logo/logo-transparent.png",
        "logo-transparent.png",
        logoPath,
    };
    for (const std::string& path : candidates) {
        m_LogoTexture = Renderer::Texture2D::LoadFromFile(path);
        if (m_LogoTexture && m_LogoTexture->IsValid()) break;
    }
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

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

    const ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoDecoration |
                                         ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoResize |
                                         ImGuiWindowFlags_NoSavedSettings |
                                         ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::Begin("##SharpSplashView", nullptr, windowFlags);

    const float alpha    = m_Functions.GetAlpha();
    const float scale    = m_Functions.GetScale();
    const float glow     = m_Functions.GetGlow();
    const float elapsed  = m_Functions.GetTotalElapsedTime();
    const float total    = std::max(m_Functions.GetTotalDuration(), 0.001f);
    const float progress = std::clamp(elapsed / total, 0.0f, 1.0f);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();
    const float baseFont = ImGui::GetFontSize();
    const ImVec2 size = io.DisplaySize;
    const ImVec2 center(size.x * 0.5f, size.y * 0.5f);
    const float minDim = std::min(size.x, size.y);
    const bool portrait = size.y > size.x;

    // ---------------------------------------------------------------- Background
    // Clean near-black gradient, matching the logo's own black.
    dl->AddRectFilledMultiColor(ImVec2(0, 0), size,
                                Col(kBgTop, 1.0f), Col(kBgTop, 1.0f),
                                Col(kBgBottom, 1.0f), Col(kBgBottom, 1.0f));

    // ---------------------------------------------------------------- Logo
    const float dynamicBase = std::clamp(minDim * (portrait ? 0.68f : 0.52f), 140.0f, m_BaseLogoSize);
    const float logoSize = dynamicBase * scale;
    const ImVec2 logoCenter(center.x, center.y - size.y * (portrait ? 0.10f : 0.09f));

    // Very soft blue aura behind the panther, in the eye's colour.
    if (glow > 0.01f) {
        const float baseR = dynamicBase * 0.52f;
        const int layers = 16;
        for (int i = layers; i >= 1; --i) {
            const float t = static_cast<float>(i) / layers;
            const float r = baseR * (0.80f + t * 0.85f);
            const float a = glow * alpha * 0.028f * (1.0f - t * 0.75f);
            dl->AddCircleFilled(logoCenter, r, Col(kAccent, a), 64);
        }
    }

    // Transparent logo: only the S with the panther inside, no image box.
    const ImVec2 pMin(logoCenter.x - logoSize * 0.5f, logoCenter.y - logoSize * 0.5f);
    const ImVec2 pMax(logoCenter.x + logoSize * 0.5f, logoCenter.y + logoSize * 0.5f);
    if (m_LogoTextureID != 0) {
        dl->AddImage(m_LogoTextureID, pMin, pMax, ImVec2(0, 0), ImVec2(1, 1),
                     IM_COL32(255, 255, 255, static_cast<int>(alpha * 255.0f)));
    }

    // ---------------------------------------------------------------- Typography
    const float textReveal = EaseOutCubic((elapsed - 0.25f) / 0.8f);
    const float textAlpha = alpha * textReveal;
    const float slide = (1.0f - textReveal) * 10.0f;

    const float titleSize = std::clamp(minDim * 0.060f, baseFont * 1.4f, baseFont * 2.4f);
    const float titleY = logoCenter.y + dynamicBase * 0.5f +
                         std::max(20.0f, minDim * 0.045f) + slide;

    DrawTrackedText(dl, font, titleSize, center.x, titleY, Col(kSilver, textAlpha),
                    "SHARP", titleSize * 0.30f);
    const float engineSize = titleSize * 0.42f;
    const float engineY = titleY + titleSize + 6.0f;
    DrawTrackedText(dl, font, engineSize, center.x, engineY, Col(kAccentHi, textAlpha),
                    "ENGINE", engineSize * 0.62f);

    // ---------------------------------------------------------------- Progress
    const float barW = std::clamp(minDim * 0.46f, 180.0f, 340.0f);
    const float barH = 3.0f;
    const float barY = engineY + engineSize + std::max(26.0f, minDim * 0.045f);
    const ImVec2 bMin(center.x - barW * 0.5f, barY);
    const ImVec2 bMax(center.x + barW * 0.5f, barY + barH);
    dl->AddRectFilled(bMin, bMax, Col(kSilver, 0.12f * alpha), barH);

    const float fillW = barW * EaseOutCubic(progress);
    if (fillW > 1.0f) {
        const ImVec2 fMax(bMin.x + fillW, bMax.y);
        dl->AddRectFilledMultiColor(bMin, fMax,
                                    Col(kAccent, alpha), Col(kAccentHi, alpha),
                                    Col(kAccentHi, alpha), Col(kAccent, alpha));
        const ImVec2 tip(fMax.x, barY + barH * 0.5f);
        dl->AddCircleFilled(tip, 7.0f, Col(kAccent, 0.22f * alpha), 16);
        dl->AddCircleFilled(tip, 2.6f, Col(kSilver, 0.95f * alpha), 12);
    }

    // Status + percentage under the bar.
    {
        const float smallSize = baseFont * 0.90f;
        const char* status = progress < 0.35f ? "Inicializando..."
                           : progress < 0.75f ? "Carregando módulos..."
                                              : "Pronto";
        const float sy = bMax.y + 12.0f;

        char pct[8];
        std::snprintf(pct, sizeof(pct), "%d%%", static_cast<int>(progress * 100.0f + 0.5f));
        const float pw = font->CalcTextSizeA(smallSize, FLT_MAX, 0.0f, pct).x;
        const float sw = font->CalcTextSizeA(smallSize, FLT_MAX, 0.0f, status).x;

        if (barW < (sw + pw + 20.0f)) {
            dl->AddText(font, smallSize, ImVec2(center.x - sw * 0.5f, sy),
                        Col(kMuted, 0.9f * textAlpha), status);
            dl->AddText(font, smallSize, ImVec2(center.x - pw * 0.5f, sy + smallSize + 4.0f),
                        Col(kAccentHi, 0.9f * textAlpha), pct);
        } else {
            dl->AddText(font, smallSize, ImVec2(bMin.x, sy),
                        Col(kMuted, 0.9f * textAlpha), status);
            dl->AddText(font, smallSize, ImVec2(bMax.x - pw, sy),
                        Col(kAccentHi, 0.95f * textAlpha), pct);
        }
    }

    // ---------------------------------------------------------------- Footer
    {
        const char* tagline = "Precisão  \xC2\xB7  Velocidade  \xC2\xB7  Simplicidade";
        const float fs = baseFont * 0.9f;
        const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, tagline);
        const float margin = std::max(24.0f, size.y * 0.04f);
        dl->AddText(font, fs, ImVec2(center.x - ts.x * 0.5f, size.y - margin - ts.y),
                    Col(kMuted, 0.7f * textAlpha), tagline);
    }

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

} // namespace Sharp::Interface
