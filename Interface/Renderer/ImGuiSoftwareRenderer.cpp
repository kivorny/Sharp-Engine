#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include "Interface/Fonts/FontManager.hpp"
#include "Engine/2D/Input/Input.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

#if defined(ANDROID) || defined(__ANDROID__)
#include <GLES3/gl3.h>
#endif

namespace Sharp::Interface {

namespace {
    std::vector<uint8_t> s_FontPixelsRGBA;
    int s_FontWidth = 0;
    int s_FontHeight = 0;
    bool s_Initialized = false;

    // Custom textures registry
    std::unordered_map<ImTextureID, const Renderer::Texture2D*> s_CustomTextures;
    std::unordered_map<ImTextureID, std::shared_ptr<Renderer::Texture2D>> s_ManagedTextures;
#if defined(ANDROID) || defined(__ANDROID__)
    std::unordered_map<ImTextureID, GLuint> s_GlTextures;
    // Allocated GPU size of each GL texture (needed to know when glTexSubImage2D is safe)
    std::unordered_map<ImTextureID, std::pair<int32_t, int32_t>> s_GlTextureSizes;
#endif
    uintptr_t s_NextTextureId = 100;

    bool s_TouchMode = false;
    float s_ScaleFactor = 1.0f;
    float s_UserUiScale = 1.0f;

    void ApplyMobileStyle(float factor) {
        if (!ImGui::GetCurrentContext()) return;
        ImGuiIO& io = ImGui::GetIO();
        ImGuiStyle& style = ImGui::GetStyle();

        // Reset style to baseline to avoid cumulative scaling
        style = ImGuiStyle();
        ImGui::StyleColorsDark(&style);
        style.WindowRounding = 8.0f;
        style.FrameRounding = 6.0f;
        style.PopupRounding = 8.0f;
        style.ScrollbarRounding = 6.0f;
        style.GrabRounding = 6.0f;
        style.WindowBorderSize = 1.0f;
        style.FrameBorderSize = 0.0f;
        style.PopupBorderSize = 1.0f;

        // Comfortable finger touch paddings and sizes. The effective
        // scale is the device factor times the user's interface size
        // from the settings hub, so it applies to the whole Engine.
        float effective = factor * s_UserUiScale;
        io.FontGlobalScale = effective;
        style.ScaleAllSizes(effective);
        style.TouchExtraPadding = ImVec2(4.0f * effective, 4.0f * effective);
        style.ScrollbarSize = std::max(style.ScrollbarSize, 20.0f * effective);
        style.GrabMinSize = std::max(style.GrabMinSize, 22.0f * effective);
        style.FramePadding = ImVec2(std::max(style.FramePadding.x, 10.0f * effective), std::max(style.FramePadding.y, 8.0f * effective));
        style.ItemSpacing = ImVec2(std::max(style.ItemSpacing.x, 8.0f * effective), std::max(style.ItemSpacing.y, 10.0f * effective));
        style.WindowPadding = ImVec2(16.0f * effective, 16.0f * effective);
    }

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
    style.WindowRounding = 6.0f;
    style.FrameRounding = 5.0f;
    style.PopupRounding = 6.0f;
    style.ScrollbarRounding = 5.0f;
    style.GrabRounding = 4.0f;

#if defined(ANDROID) || defined(__ANDROID__)
    // On Android, default directly to touch/mobile scaled mode
    s_TouchMode = true;
    s_ScaleFactor = 1.35f;
#endif

    if (s_TouchMode || s_ScaleFactor > 1.0f) {
        ApplyMobileStyle(s_ScaleFactor);
    }

    // Load smooth embedded vector TrueType font (with Latin/Portuguese + UI glyph ranges)
    LoadEngineVectorFont(16.0f);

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

#if defined(ANDROID) || defined(__ANDROID__)
static GLuint UploadTextureToGL(const Renderer::Texture2D* texture) {
    if (!texture || !texture->IsValid()) return 0;

    GLuint texId = 0;
    glGenTextures(1, &texId);
    if (texId == 0) return 0;

    glBindTexture(GL_TEXTURE_2D, texId);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_RGBA,
        texture->GetWidth(),
        texture->GetHeight(),
        0,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        texture->GetData()
    );
    glBindTexture(GL_TEXTURE_2D, 0);

    return texId;
}
#endif

ImTextureID ImGuiSoftwareRenderer::RegisterTexture(const std::shared_ptr<Renderer::Texture2D>& texture) {
    if (!texture || !texture->IsValid()) return 0;
#if defined(ANDROID) || defined(__ANDROID__)
    GLuint glTex = UploadTextureToGL(texture.get());
    if (glTex != 0) {
        ImTextureID id = static_cast<ImTextureID>(glTex);
        s_ManagedTextures[id] = texture;
        s_CustomTextures[id] = texture.get();
        s_GlTextures[id] = glTex;
        s_GlTextureSizes[id] = {texture->GetWidth(), texture->GetHeight()};
        return id;
    }
#endif
    ImTextureID id = static_cast<ImTextureID>(s_NextTextureId++);
    s_ManagedTextures[id] = texture;
    s_CustomTextures[id] = texture.get();
    return id;
}

ImTextureID ImGuiSoftwareRenderer::RegisterTexture(const Renderer::Texture2D* texture) {
    if (!texture || !texture->IsValid()) return 0;
#if defined(ANDROID) || defined(__ANDROID__)
    GLuint glTex = UploadTextureToGL(texture);
    if (glTex != 0) {
        ImTextureID id = static_cast<ImTextureID>(glTex);
        s_CustomTextures[id] = texture;
        s_GlTextures[id] = glTex;
        s_GlTextureSizes[id] = {texture->GetWidth(), texture->GetHeight()};
        return id;
    }
#endif
    ImTextureID id = static_cast<ImTextureID>(s_NextTextureId++);
    s_CustomTextures[id] = texture;
    return id;
}

void ImGuiSoftwareRenderer::UnregisterTexture(ImTextureID textureId) {
#if defined(ANDROID) || defined(__ANDROID__)
    auto glIt = s_GlTextures.find(textureId);
    if (glIt != s_GlTextures.end()) {
        GLuint glTex = glIt->second;
        if (glTex != 0) {
            glDeleteTextures(1, &glTex);
        }
        s_GlTextures.erase(glIt);
    }
    s_GlTextureSizes.erase(textureId);
#endif
    s_CustomTextures.erase(textureId);
    s_ManagedTextures.erase(textureId);
}

void ImGuiSoftwareRenderer::UpdateTexture(ImTextureID textureId, const Renderer::Texture2D* texture) {
    if (!texture || !texture->IsValid() || textureId == 0) return;

#if defined(ANDROID) || defined(__ANDROID__)
    auto it = s_GlTextures.find(textureId);
    if (it == s_GlTextures.end() || it->second == 0) return;

    const int32_t width = texture->GetWidth();
    const int32_t height = texture->GetHeight();

    // Preserve whatever texture the caller (e.g. the ImGui OpenGL3 backend) had bound
    GLint previousBinding = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousBinding);

    glBindTexture(GL_TEXTURE_2D, it->second);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    auto sizeIt = s_GlTextureSizes.find(textureId);
    const bool sameSize = sizeIt != s_GlTextureSizes.end()
        && sizeIt->second.first == width
        && sizeIt->second.second == height;

    if (sameSize) {
        // Fast path: overwrite the existing GPU storage with the new CPU pixels
        glTexSubImage2D(
            GL_TEXTURE_2D,
            0,
            0,
            0,
            width,
            height,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            texture->GetData()
        );
    } else {
        // Size changed since registration: glTexSubImage2D would fail, so reallocate storage
        glTexImage2D(
            GL_TEXTURE_2D,
            0,
            GL_RGBA,
            width,
            height,
            0,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            texture->GetData()
        );
        s_GlTextureSizes[textureId] = {width, height};
    }

    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousBinding));
#else
    // Desktop software path: RenderDrawData samples the registered CPU Texture2D every frame,
    // so the latest pixels are already visible. Nothing to upload.
    (void)textureId;
#endif
}

void ImGuiSoftwareRenderer::UpdateTexture(ImTextureID textureId, const std::shared_ptr<Renderer::Texture2D>& texture) {
    UpdateTexture(textureId, texture ? texture.get() : nullptr);
}

const Renderer::Texture2D* ImGuiSoftwareRenderer::GetTexture(ImTextureID textureId) {
    auto it = s_CustomTextures.find(textureId);
    if (it != s_CustomTextures.end()) {
        return it->second;
    }
    return nullptr;
}

void ImGuiSoftwareRenderer::SetTouchMode(bool enabled) {
    s_TouchMode = enabled;
    if (enabled && s_ScaleFactor <= 1.0f) {
        s_ScaleFactor = 1.35f;
    } else if (!enabled && s_ScaleFactor > 1.0f) {
        s_ScaleFactor = 1.0f;
    }
    if (s_Initialized) {
        ApplyMobileStyle(s_ScaleFactor);
    }
}

bool ImGuiSoftwareRenderer::IsTouchMode() noexcept {
    return s_TouchMode;
}

void ImGuiSoftwareRenderer::SetScaleFactor(float scaleFactor) {
    s_ScaleFactor = std::max(0.5f, std::min(scaleFactor, 4.0f));
    s_TouchMode = (s_ScaleFactor > 1.1f);
    if (s_Initialized) {
        ApplyMobileStyle(s_ScaleFactor);
    }
}

float ImGuiSoftwareRenderer::GetScaleFactor() noexcept {
    return s_ScaleFactor;
}

void ImGuiSoftwareRenderer::SetUserUiScale(float scale) {
    s_UserUiScale = std::max(0.6f, std::min(scale, 1.8f));
    if (s_Initialized) {
        ApplyMobileStyle(s_ScaleFactor);
    }
}

float ImGuiSoftwareRenderer::GetUserUiScale() noexcept {
    return s_UserUiScale;
}

void ImGuiSoftwareRenderer::Shutdown() {
    if (s_Initialized) {
        ImGui::DestroyContext();
        s_FontPixelsRGBA.clear();
#if defined(ANDROID) || defined(__ANDROID__)
        for (auto& pair : s_GlTextures) {
            if (pair.second != 0) {
                glDeleteTextures(1, &pair.second);
            }
        }
        s_GlTextures.clear();
        s_GlTextureSizes.clear();
#endif
        s_CustomTextures.clear();
        s_ManagedTextures.clear();
        s_FontWidth = 0;
        s_FontHeight = 0;
        s_Initialized = false;
        s_TouchMode = false;
        s_ScaleFactor = 1.0f;
    }
}

void ImGuiSoftwareRenderer::RenderDrawData(ImDrawData* drawData, Renderer::Framebuffer& framebuffer) {
    if (!drawData || drawData->CmdListsCount == 0) return;

    const uint8_t* fontPixels = s_FontPixelsRGBA.empty() ? nullptr : s_FontPixelsRGBA.data();
    const int fontW = s_FontWidth;
    const int fontH = s_FontHeight;
    const int fbWidth = framebuffer.GetWidth();
    const int fbHeight = framebuffer.GetHeight();
    uint32_t* fbPixels = framebuffer.GetPixels32();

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

            unsigned int i = 0;
            while (i < pcmd->ElemCount) {
                // Fast-path: Detect axis-aligned quads (2 consecutive triangles forming an axis-aligned rectangle)
                if (i + 6 <= pcmd->ElemCount) {
                    ImDrawIdx i0 = idxBuffer[pcmd->IdxOffset + i + 0];
                    ImDrawIdx i1 = idxBuffer[pcmd->IdxOffset + i + 1];
                    ImDrawIdx i2 = idxBuffer[pcmd->IdxOffset + i + 2];
                    ImDrawIdx i3 = idxBuffer[pcmd->IdxOffset + i + 3];
                    ImDrawIdx i4 = idxBuffer[pcmd->IdxOffset + i + 4];
                    ImDrawIdx i5 = idxBuffer[pcmd->IdxOffset + i + 5];

                    if (i3 == i0 && i4 == i2 && i5 != i1) {
                        const ImDrawVert& v0 = vtxBuffer[i0];
                        const ImDrawVert& v1 = vtxBuffer[i1];
                        const ImDrawVert& v2 = vtxBuffer[i2];
                        const ImDrawVert& v3 = vtxBuffer[i5];

                        if (v0.pos.x == v3.pos.x && v1.pos.x == v2.pos.x &&
                            v0.pos.y == v1.pos.y && v3.pos.y == v2.pos.y &&
                            v1.pos.x >= v0.pos.x && v2.pos.y >= v0.pos.y &&
                            v0.col == v1.col && v1.col == v2.col && v2.col == v3.col) {

                            float qMinX = std::max(0.0f, std::max(clipRect.x, v0.pos.x));
                            float qMinY = std::max(0.0f, std::max(clipRect.y, v0.pos.y));
                            float qMaxX = std::min(static_cast<float>(fbWidth - 1), std::min(clipRect.z - 1.0f, v2.pos.x));
                            float qMaxY = std::min(static_cast<float>(fbHeight - 1), std::min(clipRect.w - 1.0f, v2.pos.y));

                            if (qMinX <= qMaxX && qMinY <= qMaxY) {
                                int x0 = static_cast<int>(std::floor(qMinX));
                                int y0 = static_cast<int>(std::floor(qMinY));
                                int x1 = static_cast<int>(std::ceil(qMaxX));
                                int y1 = static_cast<int>(std::ceil(qMaxY));

                                bool sameUV = (v0.uv.x == v1.uv.x && v0.uv.y == v1.uv.y &&
                                               v1.uv.x == v2.uv.x && v1.uv.y == v2.uv.y);
                                uint32_t col = v0.col;
                                uint32_t colA = (col >> 24) & 0xFF;

                                if (colA > 0) {
                                    if (!customTex && (!fontPix || sameUV)) {
                                        // Solid axis-aligned rectangle
                                        if (colA == 255) {
                                            for (int y = y0; y <= y1; ++y) {
                                                uint32_t* dstRow = fbPixels + (y * fbWidth);
                                                std::fill(dstRow + x0, dstRow + x1 + 1, col);
                                            }
                                        } else {
                                            for (int y = y0; y <= y1; ++y) {
                                                uint32_t* dstRow = fbPixels + (y * fbWidth);
                                                for (int x = x0; x <= x1; ++x) {
                                                    dstRow[x] = FastBlend(dstRow[x], col);
                                                }
                                            }
                                        }
                                        i += 6;
                                        continue;
                                    } else if (!customTex && fontPix) {
                                        // Font texture axis-aligned glyph rectangle
                                        float invW = (v2.pos.x > v0.pos.x) ? (1.0f / (v2.pos.x - v0.pos.x)) : 0.0f;
                                        float invH = (v2.pos.y > v0.pos.y) ? (1.0f / (v2.pos.y - v0.pos.y)) : 0.0f;
                                        float uvMinX = v0.uv.x, uvMinY = v0.uv.y;
                                        float uvMaxX = v2.uv.x, uvMaxY = v2.uv.y;
                                        float dU = (uvMaxX - uvMinX) * invW;
                                        float dV = (uvMaxY - uvMinY) * invH;

                                        uint32_t colR = col & 0xFF;
                                        uint32_t colG = (col >> 8) & 0xFF;
                                        uint32_t colB = (col >> 16) & 0xFF;

                                        for (int y = y0; y <= y1; ++y) {
                                            uint32_t* dstRow = fbPixels + (y * fbWidth);
                                            float vCoord = uvMinY + (static_cast<float>(y) + 0.5f - v0.pos.y) * dV;
                                            int ty = std::clamp(static_cast<int>(vCoord * fh), 0, fh - 1);
                                            const uint8_t* fontRow = fontPix + (ty * fw * 4);

                                            float uCoord = uvMinX + (static_cast<float>(x0) + 0.5f - v0.pos.x) * dU;
                                            for (int x = x0; x <= x1; ++x) {
                                                int tx = std::clamp(static_cast<int>(uCoord * fw), 0, fw - 1);
                                                uint32_t fontA = fontRow[tx * 4 + 3];
                                                if (fontA > 0) {
                                                    uint32_t finalA = (colA * fontA + 127) / 255;
                                                    if (finalA > 0) {
                                                        uint32_t finalR = (colR * fontRow[tx * 4 + 0] + 127) / 255;
                                                        uint32_t finalG = (colG * fontRow[tx * 4 + 1] + 127) / 255;
                                                        uint32_t finalB = (colB * fontRow[tx * 4 + 2] + 127) / 255;
                                                        uint32_t srcColor = (finalA << 24) | (finalB << 16) | (finalG << 8) | finalR;
                                                        dstRow[x] = FastBlend(dstRow[x], srcColor);
                                                    }
                                                }
                                                uCoord += dU;
                                            }
                                        }
                                        i += 6;
                                        continue;
                                    } else if (customTex && customTex->IsValid()) {
                                        // Custom texture axis-aligned quad (e.g. logos, icons, images)
                                        const uint8_t* ctexData = customTex->GetData();
                                        int32_t ctexW = customTex->GetWidth();
                                        int32_t ctexH = customTex->GetHeight();

                                        float quadW = v2.pos.x - v0.pos.x;
                                        float quadH = v2.pos.y - v0.pos.y;
                                        float invW = (quadW > 0.0f) ? (1.0f / quadW) : 0.0f;
                                        float invH = (quadH > 0.0f) ? (1.0f / quadH) : 0.0f;
                                        float uvMinX = v0.uv.x, uvMinY = v0.uv.y;
                                        float uvMaxX = v2.uv.x, uvMaxY = v2.uv.y;
                                        float dU = (uvMaxX - uvMinX) * invW;
                                        float dV = (uvMaxY - uvMinY) * invH;

                                        uint32_t tintR = col & 0xFF;
                                        uint32_t tintG = (col >> 8) & 0xFF;
                                        uint32_t tintB = (col >> 16) & 0xFF;
                                        bool isOpaqueWhite = (col == 0xFFFFFFFF);

                                        // Fast point/nearest scanline sampling when appropriate or fast-math
                                        for (int y = y0; y <= y1; ++y) {
                                            uint32_t* dstRow = fbPixels + (y * fbWidth);
                                            float vCoord = uvMinY + (static_cast<float>(y) + 0.5f - v0.pos.y) * dV;
                                            vCoord = vCoord - std::floor(vCoord);
                                            int32_t ty = std::clamp(static_cast<int32_t>(vCoord * static_cast<float>(ctexH)), 0, ctexH - 1);
                                            const uint32_t* texRow32 = reinterpret_cast<const uint32_t*>(ctexData + (ty * ctexW * 4));

                                            float uCoord = uvMinX + (static_cast<float>(x0) + 0.5f - v0.pos.x) * dU;
                                            for (int x = x0; x <= x1; ++x) {
                                                float uMod = uCoord - std::floor(uCoord);
                                                int32_t tx = std::clamp(static_cast<int32_t>(uMod * static_cast<float>(ctexW)), 0, ctexW - 1);
                                                uint32_t texPixel = texRow32[tx];
                                                uint32_t srcAlpha = (texPixel >> 24) & 0xFF;

                                                if (srcAlpha > 0) {
                                                    if (isOpaqueWhite) {
                                                        dstRow[x] = FastBlend(dstRow[x], texPixel);
                                                    } else {
                                                        uint32_t finalA = (colA * srcAlpha + 127) / 255;
                                                        if (finalA > 0) {
                                                            uint32_t finalR = (tintR * (texPixel & 0xFF) + 127) / 255;
                                                            uint32_t finalG = (tintG * ((texPixel >> 8) & 0xFF) + 127) / 255;
                                                            uint32_t finalB = (tintB * ((texPixel >> 16) & 0xFF) + 127) / 255;
                                                            dstRow[x] = FastBlend(dstRow[x], (finalA << 24) | (finalB << 16) | (finalG << 8) | finalR);
                                                        }
                                                    }
                                                }
                                                uCoord += dU;
                                            }
                                        }
                                        i += 6;
                                        continue;
                                    }
                                }
                            }
                        }
                    }
                }

                const ImDrawVert& v0 = vtxBuffer[idxBuffer[pcmd->IdxOffset + i + 0]];
                const ImDrawVert& v1 = vtxBuffer[idxBuffer[pcmd->IdxOffset + i + 1]];
                const ImDrawVert& v2 = vtxBuffer[idxBuffer[pcmd->IdxOffset + i + 2]];
                i += 3;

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

    // Check triangle characteristics
    bool sameUV = (v0.uv.x == v1.uv.x && v0.uv.y == v1.uv.y &&
                   v1.uv.x == v2.uv.x && v1.uv.y == v2.uv.y);
    bool isSolidCol = (v0.col == v1.col && v1.col == v2.col);
    bool noTexture = (!customTexture && (!fontPixels || sameUV));

    uint32_t* fbPixels = fb.GetPixels32();

    if (noTexture && isSolidCol) {
        // Fast edge-walk for solid triangles
        uint32_t solidColor = v0.col;
        uint32_t solidAlpha = (solidColor >> 24) & 0xFF;
        if (solidAlpha == 0) return;

        ImDrawVert tv0 = v0, tv1 = v1, tv2 = v2;
        if (tv0.pos.y > tv1.pos.y) std::swap(tv0, tv1);
        if (tv0.pos.y > tv2.pos.y) std::swap(tv0, tv2);
        if (tv1.pos.y > tv2.pos.y) std::swap(tv1, tv2);

        float minY = std::max(0.0f, std::max(clipRect.y, tv0.pos.y));
        float maxY = std::min(static_cast<float>(fbHeight - 1), std::min(clipRect.w - 1.0f, tv2.pos.y));
        if (minY > maxY) return;

        int y0 = static_cast<int>(std::floor(minY));
        int y2 = static_cast<int>(std::ceil(maxY));

        float totalH = tv2.pos.y - tv0.pos.y;
        if (totalH < 1e-4f) return;

        int clipMinX = static_cast<int>(std::max(0.0f, clipRect.x));
        int clipMaxX = static_cast<int>(std::min(static_cast<float>(fbWidth - 1), clipRect.z - 1.0f));

        for (int y = y0; y <= y2; ++y) {
            float py = static_cast<float>(y) + 0.5f;
            if (py < tv0.pos.y || py > tv2.pos.y) continue;

            float t02 = (py - tv0.pos.y) / totalH;
            float xLong = tv0.pos.x + t02 * (tv2.pos.x - tv0.pos.x);

            float xShort;
            if (py < tv1.pos.y) {
                float segH = tv1.pos.y - tv0.pos.y;
                if (segH < 1e-4f) continue;
                float t01 = (py - tv0.pos.y) / segH;
                xShort = tv0.pos.x + t01 * (tv1.pos.x - tv0.pos.x);
            } else {
                float segH = tv2.pos.y - tv1.pos.y;
                if (segH < 1e-4f) continue;
                float t12 = (py - tv1.pos.y) / segH;
                xShort = tv1.pos.x + t12 * (tv2.pos.x - tv1.pos.x);
            }

            float xa = std::min(xLong, xShort);
            float xb = std::max(xLong, xShort);

            int spanLeft = std::max(clipMinX, static_cast<int>(std::floor(xa)));
            int spanRight = std::min(clipMaxX, static_cast<int>(std::ceil(xb)));

            if (spanLeft <= spanRight) {
                uint32_t* dstRow = fbPixels + (y * fbWidth);
                if (solidAlpha == 255) {
                    std::fill(dstRow + spanLeft, dstRow + spanRight + 1, solidColor);
                } else {
                    for (int x = spanLeft; x <= spanRight; ++x) {
                        dstRow[x] = FastBlend(dstRow[x], solidColor);
                    }
                }
            }
        }
        return;
    }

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

    // Edge equation coefficients: w(x, y) = (x - vA.x) * A + (y - vA.y) * B
    float A0 = (v2.pos.y - v1.pos.y), B0 = -(v2.pos.x - v1.pos.x);
    float A1 = (v0.pos.y - v2.pos.y), B1 = -(v0.pos.x - v2.pos.x);
    float A2 = (v1.pos.y - v0.pos.y), B2 = -(v1.pos.x - v0.pos.x);

    if (area < 0.0f) {
        A0 = -A0; B0 = -B0;
        A1 = -A1; B1 = -B1;
        A2 = -A2; B2 = -B2;
    }

    float startPx = static_cast<float>(x0) + 0.5f;
    float startPy = static_cast<float>(y0) + 0.5f;

    float sign = (area > 0.0f) ? 1.0f : -1.0f;
    float w0_row = sign * ((startPx - v1.pos.x) * (v2.pos.y - v1.pos.y) - (startPy - v1.pos.y) * (v2.pos.x - v1.pos.x));
    float w1_row = sign * ((startPx - v2.pos.x) * (v0.pos.y - v2.pos.y) - (startPy - v2.pos.y) * (v0.pos.x - v2.pos.x));
    float w2_row = sign * ((startPx - v0.pos.x) * (v1.pos.y - v0.pos.y) - (startPy - v0.pos.y) * (v1.pos.x - v0.pos.x));

    const uint8_t* texData = nullptr;
    int32_t texW = 0, texH = 0;
    if (customTexture && customTexture->IsValid()) {
        texData = customTexture->GetData();
        texW = customTexture->GetWidth();
        texH = customTexture->GetHeight();
    }

    if (!customTexture && fontPixels && isSolidCol) {
        // Fast-path: Single-color font glyph triangle (typical text)
        uint32_t baseCol = v0.col;
        uint32_t colR = baseCol & 0xFF;
        uint32_t colG = (baseCol >> 8) & 0xFF;
        uint32_t colB = (baseCol >> 16) & 0xFF;
        uint32_t colA = (baseCol >> 24) & 0xFF;
        if (colA == 0) return;

        for (int y = y0; y <= y1; ++y) {
            float w0 = w0_row;
            float w1 = w1_row;
            float w2 = w2_row;
            uint32_t* dstRow = fbPixels + (y * fbWidth);

            int spanLeft = -1;
            int spanRight = -1;

            for (int x = x0; x <= x1; ++x) {
                if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) {
                    if (spanLeft < 0) spanLeft = x;
                    spanRight = x;
                } else if (spanLeft >= 0) {
                    break;
                }
                w0 += A0; w1 += A1; w2 += A2;
            }

            if (spanLeft >= 0) {
                float curW0 = sign * (((static_cast<float>(spanLeft) + 0.5f) - v1.pos.x) * (v2.pos.y - v1.pos.y) - ((static_cast<float>(y) + 0.5f) - v1.pos.y) * (v2.pos.x - v1.pos.x));
                float curW1 = sign * (((static_cast<float>(spanLeft) + 0.5f) - v2.pos.x) * (v0.pos.y - v2.pos.y) - ((static_cast<float>(y) + 0.5f) - v2.pos.y) * (v0.pos.x - v2.pos.x));
                float curW2 = sign * (((static_cast<float>(spanLeft) + 0.5f) - v0.pos.x) * (v1.pos.y - v0.pos.y) - ((static_cast<float>(y) + 0.5f) - v0.pos.y) * (v1.pos.x - v0.pos.x));

                for (int x = spanLeft; x <= spanRight; ++x) {
                    float b0Coord = curW0 * invArea;
                    float b1Coord = curW1 * invArea;
                    float b2Coord = curW2 * invArea;

                    float u = b0Coord * v0.uv.x + b1Coord * v1.uv.x + b2Coord * v2.uv.x;
                    float v = b0Coord * v0.uv.y + b1Coord * v1.uv.y + b2Coord * v2.uv.y;

                    int tx = std::clamp(static_cast<int>(u * fontWidth), 0, fontWidth - 1);
                    int ty = std::clamp(static_cast<int>(v * fontHeight), 0, fontHeight - 1);
                    const uint8_t* texel = &fontPixels[(ty * fontWidth + tx) * 4];
                    uint32_t fontA = texel[3];

                    if (fontA > 0) {
                        uint32_t finalA = (colA * fontA + 127) / 255;
                        if (finalA > 0) {
                            uint32_t finalR = (colR * texel[0] + 127) / 255;
                            uint32_t finalG = (colG * texel[1] + 127) / 255;
                            uint32_t finalB = (colB * texel[2] + 127) / 255;
                            uint32_t srcColor = (finalA << 24) | (finalB << 16) | (finalG << 8) | finalR;
                            dstRow[x] = FastBlend(dstRow[x], srcColor);
                        }
                    }

                    curW0 += A0; curW1 += A1; curW2 += A2;
                }
            }

            w0_row += B0; w1_row += B1; w2_row += B2;
        }
    } else {
        // Fallback general triangle (varying vertex colors, custom textures)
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

        for (int y = y0; y <= y1; ++y) {
            float w0 = w0_row;
            float w1 = w1_row;
            float w2 = w2_row;
            uint32_t* dstRow = fbPixels + (y * fbWidth);

            int spanLeft = -1;
            int spanRight = -1;

            for (int x = x0; x <= x1; ++x) {
                if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) {
                    if (spanLeft < 0) spanLeft = x;
                    spanRight = x;
                } else if (spanLeft >= 0) {
                    break;
                }
                w0 += A0; w1 += A1; w2 += A2;
            }

            if (spanLeft >= 0) {
                float curW0 = sign * (((static_cast<float>(spanLeft) + 0.5f) - v1.pos.x) * (v2.pos.y - v1.pos.y) - ((static_cast<float>(y) + 0.5f) - v1.pos.y) * (v2.pos.x - v1.pos.x));
                float curW1 = sign * (((static_cast<float>(spanLeft) + 0.5f) - v2.pos.x) * (v0.pos.y - v2.pos.y) - ((static_cast<float>(y) + 0.5f) - v2.pos.y) * (v0.pos.x - v2.pos.x));
                float curW2 = sign * (((static_cast<float>(spanLeft) + 0.5f) - v0.pos.x) * (v1.pos.y - v0.pos.y) - ((static_cast<float>(y) + 0.5f) - v0.pos.y) * (v1.pos.x - v0.pos.x));

                for (int x = spanLeft; x <= spanRight; ++x) {
                    float b0Coord = curW0 * invArea;
                    float b1Coord = curW1 * invArea;
                    float b2Coord = curW2 * invArea;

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

                    curW0 += A0; curW1 += A1; curW2 += A2;
                }
            }

            w0_row += B0; w1_row += B1; w2_row += B2;
        }
    }
}

void ImGuiSoftwareRenderer::Render(Renderer::Framebuffer& framebuffer) {
    if (!s_Initialized || !ImGui::GetCurrentContext()) {
        throw std::logic_error("ImGuiSoftwareRenderer::Render requires an initialized ImGui context.");
    }

    ImGui::Render();
    RenderDrawData(ImGui::GetDrawData(), framebuffer);
}

} // namespace Sharp::Interface
