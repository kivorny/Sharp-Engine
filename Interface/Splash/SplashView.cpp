#include "Interface/Splash/SplashView.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <iostream>

namespace Sharp::Interface {

namespace {

constexpr float kPi = 3.14159265358979f;

// Palette (deep navy -> electric cyan accent)
constexpr int kBgTop[3]    = { 8, 12, 22 };
constexpr int kBgBottom[3] = { 2, 4, 9 };
constexpr int kAccent[3]   = { 56, 189, 248 };   // cyan
constexpr int kAccent2[3]  = { 129, 140, 248 };  // soft indigo
constexpr int kText[3]     = { 240, 246, 252 };
constexpr int kMuted[3]    = { 120, 135, 158 };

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

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

    const ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoDecoration |
                                         ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoResize |
                                         ImGuiWindowFlags_NoSavedSettings |
                                         ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::Begin("##SharpSplashView", nullptr, windowFlags);

    const float alpha   = m_Functions.GetAlpha();
    const float scale   = m_Functions.GetScale();
    const float glow    = m_Functions.GetGlow();
    const float elapsed = m_Functions.GetTotalElapsedTime();
    const float total   = std::max(m_Functions.GetTotalDuration(), 0.001f);
    const float progress = std::clamp(elapsed / total, 0.0f, 1.0f);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();
    const float baseFont = ImGui::GetFontSize();
    const ImVec2 size = io.DisplaySize;
    const ImVec2 center(size.x * 0.5f, size.y * 0.5f);
    const float minDim = std::min(size.x, size.y);
    const bool portrait = size.y > size.x;

    // ---------------------------------------------------------------- Background
    // Vertical gradient
    dl->AddRectFilledMultiColor(ImVec2(0, 0), size,
                                Col(kBgTop, 1.0f), Col(kBgTop, 1.0f),
                                Col(kBgBottom, 1.0f), Col(kBgBottom, 1.0f));

    // Subtle dot grid that fades towards the edges
    {
        const float spacing = std::clamp(minDim * 0.055f, 22.0f, 48.0f);
        const float maxDist = std::sqrt(center.x * center.x + center.y * center.y);
        for (float y = std::fmod(center.y, spacing); y < size.y; y += spacing) {
            for (float x = std::fmod(center.x, spacing); x < size.x; x += spacing) {
                const float dx = x - center.x, dy = y - center.y;
                const float d = std::sqrt(dx * dx + dy * dy) / maxDist;
                const float a = (1.0f - d) * 0.10f * alpha;
                if (a > 0.005f) dl->AddCircleFilled(ImVec2(x, y), 1.1f, Col(kMuted, a), 6);
            }
        }
    }

    // ---------------------------------------------------------------- Logo block
    // Provide generous breathing room on mobile by keeping dynamicBase balanced
    const float dynamicBase = std::clamp(minDim * (portrait ? 0.46f : 0.36f), 100.0f, m_BaseLogoSize);
    const float logoSize = dynamicBase * scale;
    const ImVec2 logoCenter(center.x, center.y - size.y * (portrait ? 0.09f : 0.08f));

    // Soft layered aura (many thin layers -> smooth falloff)
    if (glow > 0.01f) {
        const float baseR = dynamicBase * 0.50f;
        const int layers = 12;
        for (int i = layers; i >= 1; --i) {
            const float t = static_cast<float>(i) / layers;
            const float r = baseR * (0.85f + t * 0.70f);
            const float a = glow * alpha * 0.035f * (1.0f - t * 0.7f);
            const int* c = (i % 2 == 0) ? kAccent : kAccent2;
            dl->AddCircleFilled(logoCenter, r, Col(c, a), 64);
        }
    }

    // Orbit ring + rotating accent arcs
    {
        const float ringR = dynamicBase * 0.58f * (0.9f + 0.1f * scale);
        dl->AddCircle(logoCenter, ringR, Col(kAccent, 0.10f * alpha), 96, 1.0f);

        const float rot = elapsed * 1.6f;
        const float sweep = kPi * 0.45f;
        for (int k = 0; k < 2; ++k) {
            const float start = rot + k * kPi;
            dl->PathArcTo(logoCenter, ringR, start, start + sweep, 32);
            dl->PathStroke(Col(k == 0 ? kAccent : kAccent2, 0.85f * alpha), ImDrawFlags_None, 2.0f);
            // Bright head dot
            const ImVec2 head(logoCenter.x + std::cos(start + sweep) * ringR,
                              logoCenter.y + std::sin(start + sweep) * ringR);
            dl->AddCircleFilled(head, 2.8f, Col(kText, alpha), 12);
            dl->AddCircleFilled(head, 6.0f, Col(kAccent, 0.18f * alpha), 16);
        }

        // Outer counter-rotating dashed ring
        const float outerR = ringR + 10.0f;
        const int dashes = 40;
        for (int i = 0; i < dashes; ++i) {
            if (i % 3 != 0) continue;
            const float a0 = -elapsed * 0.5f + (2.0f * kPi * i) / dashes;
            dl->PathArcTo(logoCenter, outerR, a0, a0 + 0.06f, 4);
            dl->PathStroke(Col(kMuted, 0.25f * alpha), ImDrawFlags_None, 1.0f);
        }
    }

    // Logo image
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

    const float titleSize = std::clamp(minDim * 0.055f, baseFont * 1.3f, baseFont * 2.2f);
    const float tracking = titleSize * 0.25f;
    const float ringBottom = logoCenter.y + dynamicBase * 0.58f + 10.0f;
    const float titleY = ringBottom + std::max(18.0f, minDim * 0.038f) + slide;

    DrawTrackedText(dl, font, titleSize, center.x, titleY, Col(kText, textAlpha), "SHARP", tracking);
    const float engineSize = titleSize * 0.40f;
    const float engineY = titleY + titleSize + 4.0f;
    DrawTrackedText(dl, font, engineSize, center.x, engineY, Col(kAccent, textAlpha),
                    "E N G I N E", engineSize * 0.32f);

    // ---------------------------------------------------------------- Progress
    const float barW = std::clamp(minDim * 0.44f, 180.0f, 320.0f);
    const float barH = 4.0f;
    const float barY = engineY + engineSize + std::max(22.0f, minDim * 0.040f);
    const ImVec2 bMin(center.x - barW * 0.5f, barY);
    const ImVec2 bMax(center.x + barW * 0.5f, barY + barH);
    dl->AddRectFilled(bMin, bMax, Col(kMuted, 0.22f * alpha), barH);

    const float fillW = barW * EaseOutCubic(progress);
    if (fillW > 1.0f) {
        const ImVec2 fMax(bMin.x + fillW, bMax.y);
        dl->AddRectFilledMultiColor(bMin, fMax,
                                    Col(kAccent2, alpha), Col(kAccent, alpha),
                                    Col(kAccent, alpha), Col(kAccent2, alpha));
        // Glow at the leading edge
        const ImVec2 tip(fMax.x, barY + barH * 0.5f);
        dl->AddCircleFilled(tip, 8.0f, Col(kAccent, 0.20f * alpha), 16);
        dl->AddCircleFilled(tip, 3.0f, Col(kText, 0.95f * alpha), 12);
    }

    // Status + percentage under the bar (with generous spacing and overlap prevention)
    {
        const float smallSize = baseFont * 0.90f;
        const char* status = progress < 0.35f ? "Initializing core..."
                           : progress < 0.75f ? "Loading modules..."
                                              : "Ready";
        const float sy = bMax.y + 12.0f;

        char pct[8];
        std::snprintf(pct, sizeof(pct), "%d%%", static_cast<int>(progress * 100.0f + 0.5f));
        const float pw = font->CalcTextSizeA(smallSize, FLT_MAX, 0.0f, pct).x;
        const float sw = font->CalcTextSizeA(smallSize, FLT_MAX, 0.0f, status).x;

        // If bar is too narrow to display both side-by-side with padding, stack or adjust
        if (barW < (sw + pw + 20.0f)) {
            // Stack centered
            dl->AddText(font, smallSize, ImVec2(center.x - sw * 0.5f, sy), Col(kMuted, 0.9f * textAlpha), status);
            dl->AddText(font, smallSize, ImVec2(center.x - pw * 0.5f, sy + smallSize + 4.0f), Col(kAccent, 0.9f * textAlpha), pct);
        } else {
            dl->AddText(font, smallSize, ImVec2(bMin.x, sy), Col(kMuted, 0.9f * textAlpha), status);
            dl->AddText(font, smallSize, ImVec2(bMax.x - pw, sy), Col(kAccent, 0.95f * textAlpha), pct);
        }
    }

    // ---------------------------------------------------------------- Footer
    {
        const char* tagline = "Precision  \xC2\xB7  Speed  \xC2\xB7  Simplicity";
        const float fs = baseFont * 0.9f;
        const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, tagline);
        const float margin = std::max(24.0f, size.y * 0.04f);
        dl->AddText(font, fs, ImVec2(center.x - ts.x * 0.5f, size.y - margin - ts.y),
                    Col(kMuted, 0.7f * textAlpha), tagline);
    }

    // Corner brackets frame
    {
        const float m = std::max(16.0f, minDim * 0.04f);
        const float len = std::max(18.0f, minDim * 0.05f);
        const ImU32 c = Col(kMuted, 0.35f * alpha);
        const float th = 1.2f;
        dl->AddLine(ImVec2(m, m), ImVec2(m + len, m), c, th);
        dl->AddLine(ImVec2(m, m), ImVec2(m, m + len), c, th);
        dl->AddLine(ImVec2(size.x - m, m), ImVec2(size.x - m - len, m), c, th);
        dl->AddLine(ImVec2(size.x - m, m), ImVec2(size.x - m, m + len), c, th);
        dl->AddLine(ImVec2(m, size.y - m), ImVec2(m + len, size.y - m), c, th);
        dl->AddLine(ImVec2(m, size.y - m), ImVec2(m, size.y - m - len), c, th);
        dl->AddLine(ImVec2(size.x - m, size.y - m), ImVec2(size.x - m - len, size.y - m), c, th);
        dl->AddLine(ImVec2(size.x - m, size.y - m), ImVec2(size.x - m, size.y - m - len), c, th);
    }

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

} // namespace Sharp::Interface
