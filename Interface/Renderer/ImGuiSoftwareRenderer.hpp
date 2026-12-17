#pragma once

#include "Engine/2D/Renderer/Framebuffer.hpp"
#include "Engine/2D/Renderer/Texture2D.hpp"
#include "Engine/2D/Renderer/Window2D.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include <memory>
#include <unordered_map>
#include <vector>

namespace Sharp::Interface {

class ImGuiSoftwareRenderer {
public:
    ImGuiSoftwareRenderer() = default;
    ~ImGuiSoftwareRenderer() = default;

    // Initializes ImGui software renderer (builds font atlas texture, sets display size)
    static void Init(int width, int height);

    // Updates ImGui IO display size and delta time
    static void NewFrame(float deltaTime, int width, int height);

    // Synchronizes Sharp Engine Window/Input events into ImGui IO
    static void ProcessInput();

    // Renders ImDrawData directly into the Sharp Framebuffer
    static void RenderDrawData(ImDrawData* drawData, Renderer::Framebuffer& framebuffer);

    // Finalizes the current ImGui frame and renders it into the Sharp Framebuffer
    static void Render(Renderer::Framebuffer& framebuffer);

    // Texture registration for ImGui rendering (arbitrary Texture2D CPU textures)
    static ImTextureID RegisterTexture(const std::shared_ptr<Renderer::Texture2D>& texture);
    static ImTextureID RegisterTexture(const Renderer::Texture2D* texture);
    static void UnregisterTexture(ImTextureID textureId);

    // Re-uploads the pixels of an already registered texture so the GPU copy matches the CPU buffer.
    // On Android/OpenGL this calls glTexSubImage2D (or reallocates with glTexImage2D if the size changed).
    // On Desktop the software renderer samples the CPU Texture2D directly, so this is a safe no-op.
    static void UpdateTexture(ImTextureID textureId, const Renderer::Texture2D* texture);
    static void UpdateTexture(ImTextureID textureId, const std::shared_ptr<Renderer::Texture2D>& texture);
    static const Renderer::Texture2D* GetTexture(ImTextureID textureId);

    // Mobile / Touch UI scaling adaptation
    static void SetTouchMode(bool enabled);
    static bool IsTouchMode() noexcept;
    static void SetScaleFactor(float scaleFactor);
    static float GetScaleFactor() noexcept;

    // User-chosen interface size (settings hub). Multiplies the device
    // scale everywhere: hub, editor and every modal, and survives the
    // style resets the renderer does on touch/resize changes.
    static void SetUserUiScale(float scale);
    static float GetUserUiScale() noexcept;

    // Cleans up resources
    static void Shutdown();

private:
    // Rasterize a single textured/colored triangle into framebuffer with clipping
    static void RasterizeTriangle(
        Renderer::Framebuffer& fb,
        const ImDrawVert& v0,
        const ImDrawVert& v1,
        const ImDrawVert& v2,
        const ImVec4& clipRect,
        const uint8_t* fontPixels,
        int fontWidth,
        int fontHeight,
        const Renderer::Texture2D* customTexture
    );
};

} // namespace Sharp::Interface
