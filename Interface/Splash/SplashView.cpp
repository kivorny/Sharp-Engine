#include "Interface/Splash/SplashView.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iostream>

// ---------------------------------------------------------------------------
// Sharp Engine splash — "As facetas se montam"
//
// The logo is a faceted silver panther inside an S, on pure black. This
// splash is built from exactly that: pure black screen, and the logo
// assembles itself from horizontal facet strips that slide in from
// alternating sides and lock into place. Nothing on screen that is not
// already in the logo: black, silver and the blue of the eye.
// ---------------------------------------------------------------------------

namespace Sharp::Interface {

namespace {

constexpr int kSilver[3]   = { 235, 240, 248 };
constexpr int kEyeBlue[3]  = { 37, 99, 235 };
constexpr int kLightBlue[3]= { 96, 165, 250 };
constexpr int kMuted[3]    = { 128, 140, 162 };

inline ImU32 Col(const int c[3], float a) {
    return IM_COL32(c[0], c[1], c[2], static_cast<int>(std::clamp(a, 0.0f, 1.0f) * 255.0f));
}

inline float Clamp01(float t) { return std::clamp(t, 0.0f, 1.0f); }

inline float EaseOutCubic(float t) {
    t = Clamp01(t);
    const float f = 1.0f - t;
    return 1.0f - f * f * f;
}

inline float EaseInOut(float t) {
    t = Clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}

// Centered text with letter tracking.
void DrawTrackedCentered(ImDrawList* dl, ImFont* font, float size, float centerX,
                         float y, ImU32 col, const char* text, float tracking) {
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

float TrackedWidth(ImFont* font, float size, const char* text, float tracking) {
    float total = 0.0f;
    int count = 0;
    for (const char* p = text; *p; ++p, ++count) {
        char buf[2] = { *p, 0 };
        total += font->CalcTextSizeA(size, FLT_MAX, 0.0f, buf).x;
    }
    if (count > 1) total += tracking * static_cast<float>(count - 1);
    return total;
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
    // Transparent cut-out: only the S with the panther inside, no background.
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

    const float elapsed  = m_Functions.GetTotalElapsedTime();
    const float total    = std::max(m_Functions.GetTotalDuration(), 0.001f);
    const float progress = Clamp01(elapsed / total);
    const float outro = (elapsed > total - 0.8f) ? m_Functions.GetAlpha() : 1.0f;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();
    const float baseFont = ImGui::GetFontSize();
    const ImVec2 size = io.DisplaySize;
    const float minDim = std::min(size.x, size.y);
    const bool portrait = size.y > size.x;

    // Pure black, exactly the logo's own background.
    dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, 255));

    // ------------------------------------------------------------ Logo
    const float logoSize = std::clamp(minDim * (portrait ? 0.82f : 0.66f),
                                      200.0f, 600.0f);
    const ImVec2 logoCenter(size.x * 0.5f,
                            size.y * (portrait ? 0.40f : 0.42f));
    const ImVec2 pMin(logoCenter.x - logoSize * 0.5f,
                      logoCenter.y - logoSize * 0.5f);

    // Faint silver breath behind the panther once it has assembled.
    const float assembled = EaseOutCubic((elapsed - 0.15f) / 1.05f);
    if (assembled > 0.01f) {
        const float breathe = 0.85f + 0.15f * std::sin(elapsed * 2.2f);
        for (int i = 12; i >= 1; --i) {
            const float t = static_cast<float>(i) / 12.0f;
            const float r = logoSize * 0.50f * (0.80f + t * 0.65f);
            dl->AddCircleFilled(logoCenter, r,
                                Col(kSilver, assembled * outro * breathe *
                                                 0.016f * (1.0f - t * 0.7f)), 48);
        }
    }

    // The facets assemble: horizontal strips slide in from alternating
    // sides, staggered, and lock into the S.
    if (m_LogoTextureID != 0) {
        const int strips = 14;
        const float stripH = logoSize / static_cast<float>(strips);
        for (int i = 0; i < strips; ++i) {
            const float t = EaseOutCubic((elapsed - 0.15f - i * 0.045f) / 0.65f);
            if (t <= 0.01f) continue;
            const float dir = (i % 2 == 0) ? -1.0f : 1.0f;
            const float offset = dir * (1.0f - t) * logoSize * 0.22f;
            const float y0 = pMin.y + stripH * static_cast<float>(i);
            const float v0 = static_cast<float>(i) / static_cast<float>(strips);
            const float v1 = static_cast<float>(i + 1) / static_cast<float>(strips);
            dl->AddImage(m_LogoTextureID,
                         ImVec2(pMin.x + offset, y0),
                         ImVec2(pMin.x + offset + logoSize, y0 + stripH + 1.0f),
                         ImVec2(0.0f, v0), ImVec2(1.0f, v1),
                         IM_COL32(255, 255, 255,
                                  static_cast<int>(t * outro * 255.0f)));
        }

        // One blue glint travels down the assembled silver.
        const float glint = (elapsed - 1.35f) / 0.70f;
        if (glint > 0.0f && glint < 1.0f) {
            const float y = pMin.y + logoSize * glint;
            const float a = std::sin(glint * 3.14159265f) * 0.10f * outro;
            dl->AddRectFilled(ImVec2(pMin.x, y - logoSize * 0.05f),
                              ImVec2(pMin.x + logoSize, y + logoSize * 0.05f),
                              Col(kLightBlue, a));
        }
    }

    // ------------------------------------------------------------ Name
    // SHARP in silver, ENGINE in the blue of the eye, one line, centered.
    const float nameIn = EaseOutCubic((elapsed - 1.05f) / 0.55f);
    const float nameAlpha = nameIn * outro;
    const float nameSize = std::clamp(minDim * 0.072f, baseFont * 1.6f, 56.0f);
    const float tracking = nameSize * 0.22f;
    const float nameY = logoCenter.y + logoSize * 0.5f +
                        std::max(26.0f, minDim * 0.05f) +
                        (1.0f - nameIn) * 12.0f;
    if (nameAlpha > 0.01f) {
        const float sharpW = TrackedWidth(font, nameSize, "SHARP", tracking);
        const float engineW = TrackedWidth(font, nameSize, "ENGINE", tracking);
        const float gap = nameSize * 0.55f;
        const float startX = size.x * 0.5f - (sharpW + gap + engineW) * 0.5f;
        // Draw each word left-aligned from its start point.
        auto drawWord = [&](const char* word, float x, const int c[3]) {
            for (const char* p = word; *p; ++p) {
                char buf[2] = { *p, 0 };
                dl->AddText(font, nameSize, ImVec2(x, nameY),
                            Col(c, nameAlpha), buf);
                x += font->CalcTextSizeA(nameSize, FLT_MAX, 0.0f, buf).x + tracking;
            }
        };
        drawWord("SHARP", startX, kSilver);
        drawWord("ENGINE", startX + sharpW + gap, kLightBlue);
    }

    // ------------------------------------------------------------ Progress
    const float barW = std::clamp(minDim * 0.42f, 170.0f, 320.0f);
    const float barH = 2.5f;
    const float barY = nameY + nameSize + std::max(30.0f, minDim * 0.055f);
    const ImVec2 bMin(size.x * 0.5f - barW * 0.5f, barY);
    const ImVec2 bMax(size.x * 0.5f + barW * 0.5f, barY + barH);
    const float barAlpha = EaseInOut((elapsed - 0.80f) / 0.5f) * outro;
    if (barAlpha > 0.01f) {
        dl->AddRectFilled(bMin, bMax, Col(kSilver, 0.14f * barAlpha), barH);
        const float fillW = barW * EaseInOut(progress);
        if (fillW > 1.0f) {
            dl->AddRectFilledMultiColor(
                bMin, ImVec2(bMin.x + fillW, bMax.y),
                Col(kEyeBlue, barAlpha), Col(kLightBlue, barAlpha),
                Col(kLightBlue, barAlpha), Col(kEyeBlue, barAlpha));
        }

        const float fs = baseFont * 0.90f;
        const char* status = progress < 0.35f ? "Inicializando..."
                           : progress < 0.75f ? "Carregando módulos..."
                                              : "Pronto";
        char pct[8];
        std::snprintf(pct, sizeof(pct), "%d%%",
                      static_cast<int>(progress * 100.0f + 0.5f));
        const float sy = bMax.y + 14.0f;
        const float pw = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, pct).x;
        dl->AddText(font, fs, ImVec2(bMin.x, sy), Col(kMuted, 0.9f * barAlpha), status);
        dl->AddText(font, fs, ImVec2(bMax.x - pw, sy),
                    Col(kLightBlue, 0.95f * barAlpha), pct);
    }

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

} // namespace Sharp::Interface
