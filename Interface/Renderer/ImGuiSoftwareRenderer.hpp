#pragma once

#include "Engine/2D/Renderer/Framebuffer.hpp"
#include "Engine/2D/Renderer/Window2D.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include <memory>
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
        int fontHeight
    );
};

} // namespace Sharp::Interface
