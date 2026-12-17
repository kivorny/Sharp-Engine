#include "Interface/Splash/SplashView.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iostream>

// ---------------------------------------------------------------------------
// Sharp Engine splash — "A pantera emerge da escuridão"
//
// Choreography (3 s total):
//   0.0–0.6 s  darkness; only the blue eye glows and pulses
//   0.4–1.3 s  the panther emerges: logo fades in while settling from a
//              slight overscale, a diagonal light slash sweeps across it
//   1.0–1.7 s  three claw marks slash in at the bottom left and the
//              SHARP / ENGINE title slides in beside them
//   throughout blue dust rises, progress runs along the bottom edge
// ---------------------------------------------------------------------------

namespace Sharp::Interface {

namespace {

constexpr int kBlack[3]    = { 2, 3, 6 };
constexpr int kNight[3]    = { 9, 14, 26 };     // blue-black
constexpr int kEyeBlue[3]  = { 37, 99, 235 };
constexpr int kLightBlue[3]= { 96, 165, 250 };
constexpr int kSilver[3]   = { 235, 240, 248 };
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

// Deterministic pseudo-random in [0,1) for the dust particles.
inline float Hash(int i, int salt) {
    unsigned int x = static_cast<unsigned int>(i * 374761393 + salt * 668265263);
    x = (x ^ (x >> 13)) * 1274126177u;
    return static_cast<float>((x ^ (x >> 16)) & 0xFFFFu) / 65535.0f;
}

// Left-aligned text with letter tracking. Returns the drawn width.
float DrawTrackedText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos,
                      ImU32 col, const char* text, float tracking) {
    float x = pos.x;
    for (const char* p = text; *p; ++p) {
        char buf[2] = { *p, 0 };
        dl->AddText(font, size, ImVec2(x, pos.y), col, buf);
        x += font->CalcTextSizeA(size, FLT_MAX, 0.0f, buf).x + tracking;
    }
    return x - pos.x - tracking;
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
    // The splash uses the transparent cut-out: only the S with the panther
    // inside, no square image background. Fall back to the requested path.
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
    // Global fade-out at the very end, driven by the splash state machine.
    const float outro = (elapsed > total - 0.8f) ? m_Functions.GetAlpha() : 1.0f;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();
    const float baseFont = ImGui::GetFontSize();
    const ImVec2 size = io.DisplaySize;
    const float minDim = std::min(size.x, size.y);
    const bool portrait = size.y > size.x;
    const float margin = std::max(26.0f, minDim * 0.07f);

    // ------------------------------------------------------------ Background
    // Pure black, cut by a diagonal plane of blue-black in the top right.
    dl->AddRectFilled(ImVec2(0, 0), size, Col(kBlack, 1.0f));
    {
        const ImVec2 pts[4] = {
            ImVec2(size.x * 0.30f, 0.0f),
            ImVec2(size.x, 0.0f),
            ImVec2(size.x, size.y * 0.72f),
            ImVec2(size.x * 0.62f, size.y * 0.40f),
        };
        dl->AddConvexPolyFilled(pts, 4, Col(kNight, 0.85f * outro));
        // Hairline seam along the cut.
        dl->AddLine(pts[0], pts[3], Col(kEyeBlue, 0.20f * outro), 1.0f);
        dl->AddLine(pts[3], pts[2], Col(kEyeBlue, 0.10f * outro), 1.0f);
    }

    // Rising blue dust.
    {
        const int count = 46;
        for (int i = 0; i < count; ++i) {
            const float speed = 0.018f + Hash(i, 3) * 0.030f;
            float y01 = Hash(i, 1) - elapsed * speed;
            y01 -= std::floor(y01);
            const float x = Hash(i, 2) * size.x +
                            std::sin(elapsed * 0.7f + i * 1.7f) * 8.0f;
            const float y = y01 * size.y;
            const float twinkle = 0.5f + 0.5f * std::sin(elapsed * 2.2f + i * 2.3f);
            const float a = (0.05f + 0.20f * twinkle) * outro *
                            EaseInOut(elapsed / 0.9f);
            const int* c = (i % 4 == 0) ? kSilver : kLightBlue;
            dl->AddCircleFilled(ImVec2(x, y), 0.9f + Hash(i, 4) * 1.5f, Col(c, a), 8);
        }
    }

    // ------------------------------------------------------------ The panther
    const float logoBase = std::clamp(minDim * (portrait ? 0.80f : 0.62f),
                                      180.0f, 560.0f);
    const ImVec2 logoCenter(portrait ? size.x * 0.5f : size.x * 0.63f,
                            portrait ? size.y * 0.37f : size.y * 0.44f);

    const float emerge = EaseOutCubic((elapsed - 0.40f) / 0.90f);
    const float logoScale = 1.14f - 0.14f * emerge;   // settles towards us
    const float logoSize = logoBase * logoScale;
    // The eye inside the logo, roughly.
    const ImVec2 eyePos(logoCenter.x + logoBase * 0.11f,
                        logoCenter.y - logoBase * 0.09f);

    // 1) The eye opens first, alone in the darkness.
    {
        const float eyeIn = EaseInOut(elapsed / 0.45f);
        const float eyeOut = 1.0f - EaseInOut((elapsed - 0.75f) / 0.55f);
        const float pulse = 0.75f + 0.25f * std::sin(elapsed * 6.0f);
        const float a = eyeIn * eyeOut * pulse * outro;
        if (a > 0.01f) {
            for (int i = 5; i >= 1; --i) {
                dl->AddCircleFilled(eyePos, 4.0f + i * 7.0f,
                                    Col(kEyeBlue, a * 0.05f), 24);
            }
            dl->AddCircleFilled(eyePos, 3.2f, Col(kLightBlue, a), 16);
            dl->AddCircleFilled(eyePos, 1.4f, Col(kSilver, a), 12);
        }
    }

    // Soft aura once the panther is present.
    if (emerge > 0.01f) {
        const float breathe = 0.85f + 0.15f * std::sin(elapsed * 2.4f);
        for (int i = 14; i >= 1; --i) {
            const float t = static_cast<float>(i) / 14.0f;
            const float r = logoBase * 0.52f * (0.78f + t * 0.80f);
            dl->AddCircleFilled(logoCenter, r,
                                Col(kEyeBlue, emerge * outro * breathe *
                                                  0.026f * (1.0f - t * 0.75f)), 48);
        }
    }

    // 2) The logo itself: transparent, only the S and the panther.
    if (m_LogoTextureID != 0 && emerge > 0.01f) {
        const ImVec2 pMin(logoCenter.x - logoSize * 0.5f,
                          logoCenter.y - logoSize * 0.5f);
        const ImVec2 pMax(logoCenter.x + logoSize * 0.5f,
                          logoCenter.y + logoSize * 0.5f);
        dl->AddImage(m_LogoTextureID, pMin, pMax, ImVec2(0, 0), ImVec2(1, 1),
                     IM_COL32(255, 255, 255,
                              static_cast<int>(emerge * outro * 255.0f)));

        // Diagonal light slash sweeping across the silver.
        const float sweep = (elapsed - 0.85f) / 0.75f;
        if (sweep > 0.0f && sweep < 1.0f) {
            const float cx = pMin.x + logoSize * (sweep * 1.5f - 0.25f);
            const float w = logoSize * 0.16f;
            const float a = std::sin(sweep * 3.14159265f) * 0.13f * outro;
            const ImVec2 band[4] = {
                ImVec2(cx - w, pMax.y), ImVec2(cx + w * 0.2f, pMax.y),
                ImVec2(cx + w + logoSize * 0.35f, pMin.y),
                ImVec2(cx - w * 0.2f + logoSize * 0.35f, pMin.y),
            };
            dl->AddConvexPolyFilled(band, 4, Col(kLightBlue, a));
        }
    }

    // ------------------------------------------------------------ Title block
    // Bottom left, slashed in: claw marks + SHARP / ENGINE.
    const float titleIn = EaseOutCubic((elapsed - 1.00f) / 0.60f);
    const float titleAlpha = titleIn * outro;
    const float slideX = (1.0f - titleIn) * -34.0f;
    const float titleSize = std::clamp(minDim * 0.105f, baseFont * 2.2f, 76.0f);
    const float engineSize = titleSize * 0.34f;
    const float blockBottom = size.y - std::max(64.0f, size.y * 0.10f);
    const float engineY = blockBottom - engineSize;
    const float titleY = engineY - titleSize - 8.0f;
    const float textX = margin + titleSize * 0.62f + slideX;

    if (titleAlpha > 0.01f) {
        // Three claw slashes, drawn one after another.
        for (int i = 0; i < 3; ++i) {
            const float clawIn = EaseOutCubic((elapsed - 1.00f - i * 0.10f) / 0.35f);
            if (clawIn <= 0.01f) continue;
            const float len = (titleSize + engineSize) * 0.92f * clawIn;
            const float x0 = margin + slideX + i * titleSize * 0.20f;
            const float y0 = titleY + 4.0f;
            const ImVec2 a(x0 + len * 0.34f, y0);
            const ImVec2 b(x0, y0 + len);
            const int* c = (i == 1) ? kLightBlue : kSilver;
            dl->AddLine(a, b, Col(c, titleAlpha * (i == 1 ? 0.95f : 0.75f)),
                        std::max(2.5f, titleSize * 0.055f));
        }

        DrawTrackedText(dl, font, titleSize, ImVec2(textX, titleY),
                        Col(kSilver, titleAlpha), "SHARP", titleSize * 0.10f);
        DrawTrackedText(dl, font, engineSize, ImVec2(textX + 2.0f, engineY),
                        Col(kLightBlue, titleAlpha), "ENGINE", engineSize * 0.78f);
    }

    // Top-left studio mark.
    {
        const float a = EaseInOut((elapsed - 0.55f) / 0.6f) * outro;
        if (a > 0.01f) {
            const float fs = baseFont * 0.92f;
            dl->AddRectFilled(ImVec2(margin, margin + 1.0f),
                              ImVec2(margin + 7.0f, margin + 8.0f),
                              Col(kEyeBlue, a));
            DrawTrackedText(dl, font, fs, ImVec2(margin + 14.0f, margin),
                            Col(kMuted, 0.9f * a), "KIVORNY", fs * 0.42f);
        }
    }

    // ------------------------------------------------------------ Progress
    // Status bottom-right; the bar itself is the bottom edge of the screen.
    {
        const float fs = baseFont * 0.90f;
        const char* status = progress < 0.35f ? "Inicializando..."
                           : progress < 0.75f ? "Carregando módulos..."
                                              : "Pronto";
        char pct[8];
        std::snprintf(pct, sizeof(pct), "%d%%",
                      static_cast<int>(progress * 100.0f + 0.5f));
        const float a = EaseInOut((elapsed - 0.70f) / 0.5f) * outro;
        if (a > 0.01f) {
            const float sw = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, status).x;
            const float pw = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, pct).x;
            const float y = size.y - 30.0f - fs;
            if (portrait) {
                dl->AddText(font, fs, ImVec2(size.x - margin - sw, y),
                            Col(kMuted, 0.9f * a), status);
                dl->AddText(font, fs, ImVec2(margin, y),
                            Col(kLightBlue, 0.95f * a), pct);
            } else {
                dl->AddText(font, fs, ImVec2(size.x - margin - sw - pw - 14.0f, y),
                            Col(kMuted, 0.9f * a), status);
                dl->AddText(font, fs, ImVec2(size.x - margin - pw, y),
                            Col(kLightBlue, 0.95f * a), pct);
            }
        }

        const float barH = 3.0f;
        dl->AddRectFilled(ImVec2(0, size.y - barH), size,
                          Col(kSilver, 0.10f * outro));
        const float fillW = size.x * EaseInOut(progress);
        if (fillW > 1.0f) {
            dl->AddRectFilledMultiColor(
                ImVec2(0, size.y - barH), ImVec2(fillW, size.y),
                Col(kEyeBlue, outro), Col(kLightBlue, outro),
                Col(kLightBlue, outro), Col(kEyeBlue, outro));
            dl->AddCircleFilled(ImVec2(fillW, size.y - barH * 0.5f), 6.0f,
                                Col(kEyeBlue, 0.25f * outro), 16);
        }
    }

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

} // namespace Sharp::Interface
