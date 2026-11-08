#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include "Engine/2D/Input/Input.hpp"
#include <algorithm>
#include <cmath>

namespace Sharp::Interface {

namespace {
    std::vector<uint8_t> s_FontPixelsRGBA;
    int s_FontWidth = 0;
    int s_FontHeight = 0;
    bool s_Initialized = false;

    // Custom textures registry
    std::unordered_map<ImTextureID, const Renderer::Texture2D*> s_CustomTextures;
    std::unordered_map<ImTextureID, std::shared_ptr<Renderer::Texture2D>> s_ManagedTextures;
    uintptr_t s_NextTextureId = 100;

    // Fast pixel alpha blending helper
    inline uint32_t FastBlend(uint32_t dst, uint32_t src) noexcept {
        uint32_t sa = (src >> 24) & 0xFF;
        if (sa == 0) return dst;
        if (sa == 255) return src;

        uint32_t invSa = 255 - sa;

        uint32_t sr = src & 0xFF;
        uint32_t sg = (src >> 8) & 0xFF;
        uint32_t sb = (src >> 16) & 0xFF;

        uint32_t dr = dst & 0xFF;
        uint32_t dg = (dst >> 8) & 0xFF;
        uint32_t db = (dst >> 16) & 0xFF;
        uint32_t da = (dst >> 24) & 0xFF;

        uint32_t outR = (sr * sa + dr * invSa + 127) / 255;
        uint32_t outG = (sg * sa + dg * invSa + 127) / 255;
        uint32_t outB = (sb * sa + db * invSa + 127) / 255;
        uint32_t outA = sa + (da * invSa + 127) / 255;

        return outR | (outG << 8) | (outB << 16) | (outA << 24);
    }
}

void ImGuiSoftwareRenderer::Init(int width, int height) {
    if (s_Initialized) return;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
    io.IniFilename = nullptr; // Don't create imgui.ini

    // Setup style
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 5.0f;
    style.FrameRounding = 4.0f;
    style.PopupRounding = 4.0f;
    style.ScrollbarRounding = 4.0f;
    style.GrabRounding = 3.0f;

    // Build Font Atlas as RGBA32
    unsigned char* pixels = nullptr;
    int texW = 0, texH = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &texW, &texH);

    s_FontWidth = texW;
    s_FontHeight = texH;
    s_FontPixelsRGBA.assign(pixels, pixels + (texW * texH * 4));
    io.Fonts->SetTexID((ImTextureID)(intptr_t)1);

    s_Initialized = true;
}

void ImGuiSoftwareRenderer::NewFrame(float deltaTime, int width, int height) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
    io.DeltaTime = deltaTime > 0.0f ? deltaTime : (1.0f / 60.0f);
    ProcessInput();
    ImGui::NewFrame();
}

void ImGuiSoftwareRenderer::ProcessInput() {
    ImGuiIO& io = ImGui::GetIO();

    // Mouse position
    const Math::Vector2 mousePos = Input::Input::GetMousePosition();
    io.MousePos = ImVec2(mousePos.x, mousePos.y);

    // Mouse buttons
    io.MouseDown[0] = Input::Input::IsMouseButtonDown(Input::MouseButton::Left);
    io.MouseDown[1] = Input::Input::IsMouseButtonDown(Input::MouseButton::Right);
    io.MouseDown[2] = Input::Input::IsMouseButtonDown(Input::MouseButton::Middle);

    // Mouse wheel
    const Math::Vector2 scroll = Input::Input::GetMouseScrollDelta();
    io.MouseWheelH += scroll.x;
    io.MouseWheel += scroll.y;

    // Keys mapping
    io.AddKeyEvent(ImGuiKey_Tab, Input::Input::IsKeyDown(Input::KeyCode::Tab));
    io.AddKeyEvent(ImGuiKey_LeftArrow, Input::Input::IsKeyDown(Input::KeyCode::Left));
    io.AddKeyEvent(ImGuiKey_RightArrow, Input::Input::IsKeyDown(Input::KeyCode::Right));
    io.AddKeyEvent(ImGuiKey_UpArrow, Input::Input::IsKeyDown(Input::KeyCode::Up));
    io.AddKeyEvent(ImGuiKey_DownArrow, Input::Input::IsKeyDown(Input::KeyCode::Down));
    io.AddKeyEvent(ImGuiKey_PageUp, Input::Input::IsKeyDown(Input::KeyCode::PageUp));
    io.AddKeyEvent(ImGuiKey_PageDown, Input::Input::IsKeyDown(Input::KeyCode::PageDown));
    io.AddKeyEvent(ImGuiKey_Home, Input::Input::IsKeyDown(Input::KeyCode::Home));
    io.AddKeyEvent(ImGuiKey_End, Input::Input::IsKeyDown(Input::KeyCode::End));
    io.AddKeyEvent(ImGuiKey_Insert, Input::Input::IsKeyDown(Input::KeyCode::Insert));
    io.AddKeyEvent(ImGuiKey_Delete, Input::Input::IsKeyDown(Input::KeyCode::Delete));
    io.AddKeyEvent(ImGuiKey_Backspace, Input::Input::IsKeyDown(Input::KeyCode::Backspace));
    io.AddKeyEvent(ImGuiKey_Space, Input::Input::IsKeyDown(Input::KeyCode::Space));
    io.AddKeyEvent(ImGuiKey_Enter, Input::Input::IsKeyDown(Input::KeyCode::Enter));
    io.AddKeyEvent(ImGuiKey_Escape, Input::Input::IsKeyDown(Input::KeyCode::Escape));

    // Modifiers
    io.AddKeyEvent(ImGuiMod_Ctrl, Input::Input::IsKeyDown(Input::KeyCode::LeftControl) || Input::Input::IsKeyDown(Input::KeyCode::RightControl));
    io.AddKeyEvent(ImGuiMod_Shift, Input::Input::IsKeyDown(Input::KeyCode::LeftShift) || Input::Input::IsKeyDown(Input::KeyCode::RightShift));
    io.AddKeyEvent(ImGuiMod_Alt, Input::Input::IsKeyDown(Input::KeyCode::LeftAlt) || Input::Input::IsKeyDown(Input::KeyCode::RightAlt));

    // Alphanumeric keys
    for (int k = static_cast<int>(Input::KeyCode::A); k <= static_cast<int>(Input::KeyCode::Z); ++k) {
        Input::KeyCode code = static_cast<Input::KeyCode>(k);
        ImGuiKey imKey = static_cast<ImGuiKey>(ImGuiKey_A + (k - static_cast<int>(Input::KeyCode::A)));
        io.AddKeyEvent(imKey, Input::Input::IsKeyDown(code));
        if (Input::Input::IsKeyPressed(code)) {
            char base = (io.KeyShift) ? 'A' : 'a';
            char c = static_cast<char>(base + (k - static_cast<int>(Input::KeyCode::A)));
            io.AddInputCharacter(c);
        }
    }
    for (int k = static_cast<int>(Input::KeyCode::Num0); k <= static_cast<int>(Input::KeyCode::Num9); ++k) {
        Input::KeyCode code = static_cast<Input::KeyCode>(k);
        ImGuiKey imKey = static_cast<ImGuiKey>(ImGuiKey_0 + (k - static_cast<int>(Input::KeyCode::Num0)));
        io.AddKeyEvent(imKey, Input::Input::IsKeyDown(code));
        if (Input::Input::IsKeyPressed(code)) {
            char c = static_cast<char>('0' + (k - static_cast<int>(Input::KeyCode::Num0)));
            io.AddInputCharacter(c);
        }
    }
}

ImTextureID ImGuiSoftwareRenderer::RegisterTexture(const std::shared_ptr<Renderer::Texture2D>& texture) {
    if (!texture || !texture->IsValid()) return 0;
    ImTextureID id = static_cast<ImTextureID>(s_NextTextureId++);
    s_ManagedTextures[id] = texture;
    s_CustomTextures[id] = texture.get();
    return id;
}

ImTextureID ImGuiSoftwareRenderer::RegisterTexture(const Renderer::Texture2D* texture) {
    if (!texture || !texture->IsValid()) return 0;
    ImTextureID id = static_cast<ImTextureID>(s_NextTextureId++);
    s_CustomTextures[id] = texture;
    return id;
}

void ImGuiSoftwareRenderer::UnregisterTexture(ImTextureID textureId) {
    s_CustomTextures.erase(textureId);
    s_ManagedTextures.erase(textureId);
}

const Renderer::Texture2D* ImGuiSoftwareRenderer::GetTexture(ImTextureID textureId) {
    auto it = s_CustomTextures.find(textureId);
    if (it != s_CustomTextures.end()) {
        return it->second;
    }
    return nullptr;
}

void ImGuiSoftwareRenderer::Shutdown() {
    if (s_Initialized) {
        ImGui::DestroyContext();
        s_FontPixelsRGBA.clear();
        s_CustomTextures.clear();
        s_ManagedTextures.clear();
        s_FontWidth = 0;
        s_FontHeight = 0;
        s_Initialized = false;
    }
}

void ImGuiSoftwareRenderer::RenderDrawData(ImDrawData* drawData, Renderer::Framebuffer& framebuffer) {
    if (!drawData || drawData->CmdListsCount == 0) return;

    const uint8_t* fontPixels = s_FontPixelsRGBA.empty() ? nullptr : s_FontPixelsRGBA.data();
    const int fontW = s_FontWidth;
    const int fontH = s_FontHeight;

    for (int n = 0; n < drawData->CmdListsCount; n++) {
        const ImDrawList* cmdList = drawData->CmdLists[n];
        const ImDrawVert* vtxBuffer = cmdList->VtxBuffer.Data;
        const ImDrawIdx* idxBuffer = cmdList->IdxBuffer.Data;

        for (int cmd_i = 0; cmd_i < cmdList->CmdBuffer.Size; cmd_i++) {
            const ImDrawCmd* pcmd = &cmdList->CmdBuffer[cmd_i];

            if (pcmd->UserCallback != nullptr) {
                pcmd->UserCallback(cmdList, pcmd);
                continue;
            }

            ImVec4 clipRect = pcmd->ClipRect;
            clipRect.x -= drawData->DisplayPos.x;
            clipRect.y -= drawData->DisplayPos.y;
            clipRect.z -= drawData->DisplayPos.x;
            clipRect.w -= drawData->DisplayPos.y;

            const Renderer::Texture2D* customTex = nullptr;
            const uint8_t* fontPix = fontPixels;
            int fw = fontW;
            int fh = fontH;

            // Check if this command uses a registered custom texture (or font texture ID 1)
            if (pcmd->TextureId != (ImTextureID)1 && pcmd->TextureId != 0) {
                customTex = GetTexture(pcmd->TextureId);
                if (customTex) {
                    fontPix = nullptr; // use custom texture
                }
            }

            for (unsigned int i = 0; i < pcmd->ElemCount; i += 3) {
                const ImDrawVert& v0 = vtxBuffer[idxBuffer[pcmd->IdxOffset + i + 0]];
                const ImDrawVert& v1 = vtxBuffer[idxBuffer[pcmd->IdxOffset + i + 1]];
                const ImDrawVert& v2 = vtxBuffer[idxBuffer[pcmd->IdxOffset + i + 2]];

                RasterizeTriangle(framebuffer, v0, v1, v2, clipRect, fontPix, fw, fh, customTex);
            }
        }
    }
}

void ImGuiSoftwareRenderer::RasterizeTriangle(
    Renderer::Framebuffer& fb,
    const ImDrawVert& v0,
    const ImDrawVert& v1,
    const ImDrawVert& v2,
    const ImVec4& clipRect,
    const uint8_t* fontPixels,
    int fontWidth,
    int fontHeight,
    const Renderer::Texture2D* customTexture
) {
    const int fbWidth = fb.GetWidth();
    const int fbHeight = fb.GetHeight();

    // Bounding box of triangle clamped to framebuffer and clipRect
    float minX = std::max(0.0f, std::max(clipRect.x, std::min({v0.pos.x, v1.pos.x, v2.pos.x})));
    float minY = std::max(0.0f, std::max(clipRect.y, std::min({v0.pos.y, v1.pos.y, v2.pos.y})));
    float maxX = std::min(static_cast<float>(fbWidth - 1), std::min(clipRect.z - 1.0f, std::max({v0.pos.x, v1.pos.x, v2.pos.x})));
    float maxY = std::min(static_cast<float>(fbHeight - 1), std::min(clipRect.w - 1.0f, std::max({v0.pos.y, v1.pos.y, v2.pos.y})));

    if (minX > maxX || minY > maxY) return;

    int x0 = static_cast<int>(std::floor(minX));
    int y0 = static_cast<int>(std::floor(minY));
    int x1 = static_cast<int>(std::ceil(maxX));
    int y1 = static_cast<int>(std::ceil(maxY));

    float area = (v2.pos.x - v0.pos.x) * (v1.pos.y - v0.pos.y) - (v2.pos.y - v0.pos.y) * (v1.pos.x - v0.pos.x);
    if (std::abs(area) < 1e-5f) return;
    float invArea = 1.0f / area;

    // In Dear ImGui, a quad or triangle with identical UV coords on font texture (e.g. io.Fonts->TexUvWhitePixel)
    // is a solid/gradient geometric primitive without an actual pattern texture.
    bool sameUV = (v0.uv.x == v1.uv.x && v0.uv.y == v1.uv.y &&
                   v1.uv.x == v2.uv.x && v1.uv.y == v2.uv.y);
    bool isSolidCol = (v0.col == v1.col && v1.col == v2.col);
    bool noTexture = (!customTexture && (!fontPixels || sameUV));
    uint32_t solidColor = isSolidCol ? v0.col : 0;
    uint32_t solidAlpha = (solidColor >> 24) & 0xFF;

    auto unpackCol = [](ImU32 col) {
        float r = static_cast<float>((col >> IM_COL32_R_SHIFT) & 0xFF);
        float g = static_cast<float>((col >> IM_COL32_G_SHIFT) & 0xFF);
        float b = static_cast<float>((col >> IM_COL32_B_SHIFT) & 0xFF);
        float a = static_cast<float>((col >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
        return std::make_tuple(r, g, b, a);
    };

    auto [r0, g0, b0, a0] = unpackCol(v0.col);
    auto [r1, g1, b1, a1] = unpackCol(v1.col);
    auto [r2, g2, b2, a2] = unpackCol(v2.col);

    // Edge equation coefficients: w(x, y) = (x - vA.x) * A + (y - vA.y) * B
    float A0 = (v2.pos.y - v1.pos.y), B0 = -(v2.pos.x - v1.pos.x);
    float A1 = (v0.pos.y - v2.pos.y), B1 = -(v0.pos.x - v2.pos.x);
    float A2 = (v1.pos.y - v0.pos.y), B2 = -(v1.pos.x - v0.pos.x);

    float startPx = static_cast<float>(x0) + 0.5f;
    float startPy = static_cast<float>(y0) + 0.5f;

    float w0_row = (startPx - v1.pos.x) * A0 + (startPy - v1.pos.y) * B0;
    float w1_row = (startPx - v2.pos.x) * A1 + (startPy - v2.pos.y) * B1;
    float w2_row = (startPx - v0.pos.x) * A2 + (startPy - v0.pos.y) * B2;

    uint32_t* fbPixels = fb.GetPixels32();

    const uint8_t* texData = nullptr;
    int32_t texW = 0, texH = 0;
    if (customTexture && customTexture->IsValid()) {
        texData = customTexture->GetData();
        texW = customTexture->GetWidth();
        texH = customTexture->GetHeight();
    }

    for (int y = y0; y <= y1; ++y) {
        float w0 = w0_row;
        float w1 = w1_row;
        float w2 = w2_row;
        uint32_t* dstRow = fbPixels + (y * fbWidth);

        for (int x = x0; x <= x1; ++x) {
            if ((area > 0.0f && (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f)) ||
                (area < 0.0f && (w0 <= 0.0f && w1 <= 0.0f && w2 <= 0.0f))) {

                if (noTexture && isSolidCol) {
                    if (solidAlpha == 255) {
                        dstRow[x] = solidColor;
                    } else if (solidAlpha > 0) {
                        dstRow[x] = FastBlend(dstRow[x], solidColor);
                    }
                } else {
                    float b0Coord = w0 * invArea;
                    float b1Coord = w1 * invArea;
                    float b2Coord = w2 * invArea;

                    float r = b0Coord * r0 + b1Coord * r1 + b2Coord * r2;
                    float g = b0Coord * g0 + b1Coord * g1 + b2Coord * g2;
                    float b = b0Coord * b0 + b1Coord * b1 + b2Coord * b2;
                    float a = b0Coord * a0 + b1Coord * a1 + b2Coord * a2;

                    float u = b0Coord * v0.uv.x + b1Coord * v1.uv.x + b2Coord * v2.uv.x;
                    float v = b0Coord * v0.uv.y + b1Coord * v1.uv.y + b2Coord * v2.uv.y;

                    if (texData && texW > 0 && texH > 0) {
                        u = u - std::floor(u);
                        v = v - std::floor(v);
                        float fx = u * static_cast<float>(texW) - 0.5f;
                        float fy = v * static_cast<float>(texH) - 0.5f;

                        int32_t tx0 = std::clamp(static_cast<int32_t>(std::floor(fx)), 0, texW - 1);
                        int32_t ty0 = std::clamp(static_cast<int32_t>(std::floor(fy)), 0, texH - 1);
                        int32_t tx1 = std::clamp(tx0 + 1, 0, texW - 1);
                        int32_t ty1 = std::clamp(ty0 + 1, 0, texH - 1);

                        float s = fx - std::floor(fx);
                        float t = fy - std::floor(fy);

                        const uint8_t* p00 = texData + (ty0 * texW + tx0) * 4;
                        const uint8_t* p10 = texData + (ty0 * texW + tx1) * 4;
                        const uint8_t* p01 = texData + (ty1 * texW + tx0) * 4;
                        const uint8_t* p11 = texData + (ty1 * texW + tx1) * 4;

                        float invS = 1.0f - s;
                        float invT = 1.0f - t;
                        float w00 = invS * invT;
                        float w10 = s * invT;
                        float w01 = invS * t;
                        float w11 = s * t;

                        float texR = w00 * p00[0] + w10 * p10[0] + w01 * p01[0] + w11 * p11[0];
                        float texG = w00 * p00[1] + w10 * p10[1] + w01 * p01[1] + w11 * p11[1];
                        float texB = w00 * p00[2] + w10 * p10[2] + w01 * p01[2] + w11 * p11[2];
                        float texA = (w00 * p00[3] + w10 * p10[3] + w01 * p01[3] + w11 * p11[3]) * (1.0f / 255.0f);

                        r = (r * texR) * (1.0f / 255.0f);
                        g = (g * texG) * (1.0f / 255.0f);
                        b = (b * texB) * (1.0f / 255.0f);
                        a = a * texA;
                    } else if (fontPixels && fontWidth > 0 && fontHeight > 0) {
                        int tx = std::clamp(static_cast<int>(u * fontWidth), 0, fontWidth - 1);
                        int ty = std::clamp(static_cast<int>(v * fontHeight), 0, fontHeight - 1);
                        const uint8_t* texel = &fontPixels[(ty * fontWidth + tx) * 4];
                        r = (r * texel[0]) * (1.0f / 255.0f);
                        g = (g * texel[1]) * (1.0f / 255.0f);
                        b = (b * texel[2]) * (1.0f / 255.0f);
                        a = (a * texel[3]) * (1.0f / 255.0f);
                    }

                    if (a > 0.0f) {
                        uint8_t ur = static_cast<uint8_t>(std::clamp(r, 0.0f, 255.0f));
                        uint8_t ug = static_cast<uint8_t>(std::clamp(g, 0.0f, 255.0f));
                        uint8_t ub = static_cast<uint8_t>(std::clamp(b, 0.0f, 255.0f));
                        uint8_t ua = static_cast<uint8_t>(std::clamp(a * 255.0f, 0.0f, 255.0f));

                        uint32_t srcColor = (static_cast<uint32_t>(ua) << 24) |
                                            (static_cast<uint32_t>(ub) << 16) |
                                            (static_cast<uint32_t>(ug) << 8) |
                                            (static_cast<uint32_t>(ur));

                        dstRow[x] = FastBlend(dstRow[x], srcColor);
                    }
                }
            }
            w0 += A0;
            w1 += A1;
            w2 += A2;
        }
        w0_row += B0;
        w1_row += B1;
        w2_row += B2;
    }
}

} // namespace Sharp::Interface
