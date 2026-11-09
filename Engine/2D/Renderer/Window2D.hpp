#pragma once

#include "Engine/2D/Renderer/Framebuffer.hpp"
#include <string>
#include <memory>
#include "Engine/2D/Input/Input.hpp"
#include <vector>
#include <cstdint>

namespace Sharp::Renderer {

struct WindowConfig {
    std::string title = "Sharp Engine 2D";
    int32_t width = 800;
    int32_t height = 600;
    bool fullscreen = false; // When true, creates or switches window to full screen mode
    bool headless = false;   // When true, runs in off-screen/memory buffer mode
};

class Window2D {
public:
    Window2D() = default;
    explicit Window2D(const WindowConfig& config);
    ~Window2D();

    static std::unique_ptr<Window2D> Create(const WindowConfig& config);
    static std::unique_ptr<Window2D> Create(const std::string& title, int32_t width, int32_t height, bool headless = false, bool fullscreen = false);

    bool Init();
    void Close();

    [[nodiscard]] bool IsOpen() const noexcept { return m_IsOpen; }
    [[nodiscard]] int32_t GetWidth() const noexcept { return m_Config.width; }
    [[nodiscard]] int32_t GetHeight() const noexcept { return m_Config.height; }
    [[nodiscard]] bool IsHeadless() const noexcept { return m_Config.headless; }
    [[nodiscard]] bool IsFullscreen() const noexcept { return m_Config.fullscreen; }
    void SetFullscreen(bool fullscreen);

    // Poll window and input events (returns false if window should close)
    bool PollEvents();

    // Manual event injection (for headless mode and automated testing)
    void InjectKeyEvent(Input::KeyCode key, bool down);
    void InjectMouseButtonEvent(Input::MouseButton button, bool down);
    void InjectMouseMoveEvent(float x, float y);
    void InjectMouseScrollEvent(float deltaX, float deltaY);
    void InjectTouchEvent(const Input::TouchPoint& touch);

    // Blit Framebuffer to window display or presentation backbuffer
    void Present(const Framebuffer& framebuffer);

    // Access to displayed/presented screen buffer (for testing and verification)
    [[nodiscard]] const std::vector<uint32_t>& GetPresentedBuffer() const noexcept { return m_ScreenBuffer; }

private:
    WindowConfig m_Config;
    bool m_IsOpen = false;
    std::vector<uint32_t> m_ScreenBuffer; // Stored backbuffer copy
    void* m_NativeDisplay = nullptr;      // Platform native display handle (e.g. X11 Display*)
    unsigned long m_NativeWindow = 0;     // Platform native window ID (e.g. X11 Window)
    void* m_NativeGC = nullptr;           // Platform native graphics context
};

} // namespace Sharp::Renderer
