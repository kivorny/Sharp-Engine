#pragma once

#include <android/native_window.h>
#include <android_native_app_glue.h>
#include <memory>
#include <cstdint>
#include <EGL/egl.h>
#include <GLES3/gl3.h>

namespace Sharp::Interface {
    class MainView;
    class EditorView;
}

namespace Sharp::Platform::Android {

enum class AndroidAppState {
    Splash,
    MainHub,
    Editor
};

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
    bool InitEGL();
    void DestroyEGL();

    struct android_app* m_AppState = nullptr;
    ANativeWindow* m_Window = nullptr;
    bool m_HasFocus = false;
    int32_t m_Width = 0;
    int32_t m_Height = 0;

    // EGL objects
    EGLDisplay m_EglDisplay = EGL_NO_DISPLAY;
    EGLSurface m_EglSurface = EGL_NO_SURFACE;
    EGLContext m_EglContext = EGL_NO_CONTEXT;
    EGLConfig  m_EglConfig = nullptr;
    bool m_ImGuiInitialized = false;

    // Active state and view references for lifecycle & input handling
    AndroidAppState m_CurrentState = AndroidAppState::Splash;
    Interface::MainView* m_ActiveMainView = nullptr;
    Interface::EditorView* m_ActiveEditorView = nullptr;
};

} // namespace Sharp::Platform::Android
