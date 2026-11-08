#pragma once

#include <android/native_window.h>
#include <android_native_app_glue.h>
#include <memory>
#include <cstdint>
#include "Engine/2D/Renderer/Framebuffer.hpp"

namespace Sharp::Platform::Android {

class AndroidWindow {
public:
    explicit AndroidWindow(struct android_app* state);
    ~AndroidWindow();

    // Initializes Android callbacks and looper event handling
    bool Init();

    // Runs main application lifecycle, event loop, and render frames
    void Run();

    // Called on APP_CMD_INIT_WINDOW
    void OnInitWindow(ANativeWindow* window);

    // Called on APP_CMD_TERM_WINDOW
    void OnTermWindow();

    // Called on APP_CMD_GAINED_FOCUS / APP_CMD_LOST_FOCUS
    void OnGainFocus();
    void OnLostFocus();

    // Handle Android motion/touch input events
    int32_t HandleInput(AInputEvent* event);

    [[nodiscard]] bool HasFocus() const noexcept { return m_HasFocus; }
    [[nodiscard]] bool HasWindow() const noexcept { return m_Window != nullptr; }
    [[nodiscard]] int32_t GetWidth() const noexcept { return m_Width; }
    [[nodiscard]] int32_t GetHeight() const noexcept { return m_Height; }

private:
    void RenderFrame();
    void BlitToWindow(const Renderer::Framebuffer& framebuffer);

    struct android_app* m_AppState = nullptr;
    ANativeWindow* m_Window = nullptr;
    bool m_HasFocus = false;
    bool m_IsAnimating = false;
    int32_t m_Width = 0;
    int32_t m_Height = 0;

    std::shared_ptr<Renderer::Framebuffer> m_Framebuffer;
};

} // namespace Sharp::Platform::Android
