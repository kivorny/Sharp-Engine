#pragma once

#include "Interface/ThirdParty/imgui/imgui.h"
#include "Interface/Fonts/EmbeddedDejaVuSans.hpp"

namespace Sharp::Interface {

inline ImFont* LoadEngineVectorFont(float fontSize = 16.0f) {
    ImGuiIO& io = ImGui::GetIO();

    ImFontGlyphRangesBuilder builder;
    builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
    builder.AddText("⚙♥☆▲■▾▶✎⊞⊘•·✓✕⋮");
    static ImVector<ImWchar> s_EngineFontRanges;
    s_EngineFontRanges.clear();
    builder.BuildRanges(&s_EngineFontRanges);

    ImFontConfig fontCfg;
    fontCfg.FontDataOwnedByAtlas = false;
    fontCfg.OversampleH = 1;
    fontCfg.OversampleV = 1;
    fontCfg.PixelSnapH = true;

    return io.Fonts->AddFontFromMemoryTTF(
        const_cast<unsigned char*>(s_EmbeddedFontData),
        static_cast<int>(s_EmbeddedFontDataSize),
        fontSize,
        &fontCfg,
        s_EngineFontRanges.Data
    );
}

} // namespace Sharp::Interface
