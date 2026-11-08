#include "Platform/Android/AndroidWindow.hpp"
#include "Engine/2D/Engine2D.hpp"
#include "Engine/2D/Input/Input.hpp"
#include "Engine/Platform/AndroidAssetManager.hpp"
#include "Interface/Renderer/ImGuiSoftwareRenderer.hpp"
#include "Interface/Splash/SplashView.hpp"
#include "Interface/Main/MainView.hpp"
#include "Functions/Splash/SplashFunctions.hpp"

#include <android/log.h>
#include <algorithm>
#include <cstring>

#define LOG_TAG "SharpEngine"
#define LOGI(...) ((void)__android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__))
#define LOGW(...) ((void)__android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__))
#define LOGE(...) ((void)__android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__))

namespace {

enum class AndroidAppState {
    Splash,
    MainHub
};

static void AppHandleCmd(struct android_app* app, int32_t cmd) {
    auto* window = static_cast<Sharp::Platform::Android::AndroidWindow*>(app->userData);
    if (!window) return;

    switch (cmd) {
        case APP_CMD_SAVE_STATE:
            break;
        case APP_CMD_INIT_WINDOW:
            if (app->window != nullptr) {
                LOGI("APP_CMD_INIT_WINDOW received");
                window->OnInitWindow(app->window);
            }
            break;
        case APP_CMD_TERM_WINDOW:
            LOGI("APP_CMD_TERM_WINDOW received");
            window->OnTermWindow();
            break;
        case APP_CMD_GAINED_FOCUS:
            LOGI("APP_CMD_GAINED_FOCUS received");
            window->OnGainFocus();
            break;
        case APP_CMD_LOST_FOCUS:
            LOGI("APP_CMD_LOST_FOCUS received");
            window->OnLostFocus();
            break;
        case APP_CMD_CONFIG_CHANGED:
            LOGI("APP_CMD_CONFIG_CHANGED received");
            break;
        case APP_CMD_LOW_MEMORY:
            LOGW("APP_CMD_LOW_MEMORY received");
            break;
        default:
            break;
    }
}

static int32_t AppHandleInput(struct android_app* app, AInputEvent* event) {
    auto* window = static_cast<Sharp::Platform::Android::AndroidWindow*>(app->userData);
    if (window) {
        return window->HandleInput(event);
    }
    return 0;
}

} // anonymous namespace

namespace Sharp::Platform::Android {

AndroidWindow::AndroidWindow(struct android_app* state)
    : m_AppState(state) {
}

AndroidWindow::~AndroidWindow() {
    OnTermWindow();
}

bool AndroidWindow::Init() {
    if (!m_AppState) return false;

    m_AppState->userData = this;
    m_AppState->onAppCmd = AppHandleCmd;
    m_AppState->onInputEvent = AppHandleInput;

    if (m_AppState->activity && m_AppState->activity->assetManager) {
        Sharp::Platform::AndroidAssetManager::SetAssetManager(m_AppState->activity->assetManager);
    }

    return true;
}

void AndroidWindow::OnInitWindow(ANativeWindow* window) {
    m_Window = window;
    if (!m_Window) return;

    // Get native display resolution
    int32_t width = ANativeWindow_getWidth(m_Window);
    int32_t height = ANativeWindow_getHeight(m_Window);

    if (width <= 0 || height <= 0) {
        width = 1280;
        height = 720;
    }

    // Set buffer geometry to native resolution with WINDOW_FORMAT_RGBA_8888
    ANativeWindow_setBuffersGeometry(m_Window, width, height, WINDOW_FORMAT_RGBA_8888);

    m_Width = width;
    m_Height = height;

    LOGI("AndroidWindow initialized with resolution: %d x %d", m_Width, m_Height);

    // Create / recreate software Framebuffer matching native resolution
    m_Framebuffer = std::make_shared<Renderer::Framebuffer>(
        m_Width, m_Height, Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f)
    );

    // Initialize ImGui Software Renderer with native display dimensions and mobile scaling
    Interface::ImGuiSoftwareRenderer::Init(m_Width, m_Height);
    Interface::ImGuiSoftwareRenderer::SetTouchMode(true);
    // Adapt scale factor for mobile DPI / resolutions:
    float mobileScale = 1.35f;
    if (m_Width >= 1080 || m_Height >= 1080) {
        mobileScale = 1.5f;
    }
    Interface::ImGuiSoftwareRenderer::SetScaleFactor(mobileScale);
}

void AndroidWindow::OnTermWindow() {
    if (m_Window) {
        LOGI("Releasing Android ANativeWindow reference");
        m_Window = nullptr;
    }
}

void AndroidWindow::OnGainFocus() {
    m_HasFocus = true;
}

void AndroidWindow::OnLostFocus() {
    m_HasFocus = false;
}

int32_t AndroidWindow::HandleInput(AInputEvent* event) {
    int32_t eventType = AInputEvent_getType(event);
    if (eventType == AINPUT_EVENT_TYPE_MOTION) {
        int32_t action = AMotionEvent_getAction(event);
        size_t actionMasked = action & AMOTION_EVENT_ACTION_MASK;
        size_t pointerIndex = (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;

        int32_t pointerId = AMotionEvent_getPointerId(event, pointerIndex);
        float x = AMotionEvent_getX(event, pointerIndex);
        float y = AMotionEvent_getY(event, pointerIndex);

        Math::Vector2 touchPos{x, y};

        switch (actionMasked) {
            case AMOTION_EVENT_ACTION_DOWN:
            case AMOTION_EVENT_ACTION_POINTER_DOWN:
                Input::Input::SetTouchDown(pointerId, touchPos);
                return 1;

            case AMOTION_EVENT_ACTION_MOVE: {
                size_t pointerCount = AMotionEvent_getPointerCount(event);
                for (size_t i = 0; i < pointerCount; ++i) {
                    int32_t id = AMotionEvent_getPointerId(event, i);
                    float px = AMotionEvent_getX(event, i);
                    float py = AMotionEvent_getY(event, i);
                    Input::Input::SetTouchPosition(id, Math::Vector2{px, py});
                }
                return 1;
            }

            case AMOTION_EVENT_ACTION_UP:
            case AMOTION_EVENT_ACTION_POINTER_UP:
                Input::Input::SetTouchUp(pointerId, touchPos);
                return 1;

            case AMOTION_EVENT_ACTION_CANCEL:
                Input::Input::RemoveTouch(pointerId);
                Input::Input::SetMouseButtonState(Input::MouseButton::Left, false);
                return 1;

            default:
                break;
        }
    }
    return 0;
}

void AndroidWindow::BlitToWindow(const Renderer::Framebuffer& framebuffer) {
    if (!m_Window) return;

    ANativeWindow_Buffer buffer;
    if (ANativeWindow_lock(m_Window, &buffer, nullptr) < 0) {
        LOGW("ANativeWindow_lock failed");
        return;
    }

    const uint32_t* srcPixels = framebuffer.GetPixels32();
    uint32_t* dstPixels = static_cast<uint32_t*>(buffer.bits);

    int32_t copyWidth = std::min(m_Width, buffer.width);
    int32_t copyHeight = std::min(m_Height, buffer.height);
    int32_t srcStride = framebuffer.GetWidth();
    int32_t dstStride = buffer.stride;

    if (srcStride == dstStride && copyWidth == srcStride) {
        std::memcpy(dstPixels, srcPixels, copyWidth * copyHeight * sizeof(uint32_t));
    } else {
        for (int32_t y = 0; y < copyHeight; ++y) {
            std::memcpy(
                dstPixels + (y * dstStride),
                srcPixels + (y * srcStride),
                copyWidth * sizeof(uint32_t)
            );
        }
    }

    ANativeWindow_unlockAndPost(m_Window);
}

void AndroidWindow::Run() {
    LOGI("Sharp Engine Android NativeActivity Run loop starting...");

    Time2D::SetTargetFPS(60);

    // Initialize Splash and Main views
    Interface::SplashView splashView;
    splashView.Initialize("Logo/logo.png");

    Interface::MainView mainView;
    mainView.Initialize("Saves/projects.cfg");

    AndroidAppState currentState = AndroidAppState::Splash;

    while (true) {
        int ident;
        int events;
        struct android_poll_source* source = nullptr;

        // Poll events: when window is active and focused, don't block (-1 vs 0 timeout)
        while ((ident = ALooper_pollOnce(
                    (m_Window != nullptr && m_HasFocus) ? 0 : -1,
                    nullptr,
                    &events,
                    (void**)&source)) >= 0) {

            if (source != nullptr) {
                source->process(m_AppState, source);
            }

            // Check if application is exiting
            if (m_AppState->destroyRequested != 0) {
                LOGI("Application destroyRequested received. Cleaning up...");
                Interface::ImGuiSoftwareRenderer::Shutdown();
                return;
            }
        }

        // Only render if we have a valid native window
        if (m_Window != nullptr && m_Framebuffer != nullptr) {
            Time2D::Update();
            float dt = Time2D::GetDeltaTime();
            if (dt <= 0.0f || dt > 0.1f) {
                dt = 1.0f / 60.0f;
            }

            Input::Input::NewFrame();

            // Prepare ImGui Frame
            Interface::ImGuiSoftwareRenderer::NewFrame(dt, m_Width, m_Height);

            // State Machine transitions: Splash -> MainHub
            if (currentState == AndroidAppState::Splash) {
                splashView.UpdateAndRender(dt);
                if (splashView.IsFinished()) {
                    currentState = AndroidAppState::MainHub;
                    mainView.ResetIntroAnimation();
                    LOGI("Splash screen finished. Transitioned to Main Project Hub.");
                }
            } else if (currentState == AndroidAppState::MainHub) {
                mainView.UpdateAndRender(dt);
            }

            ImGui::Render();

            // Clear Framebuffer and draw ImGui DrawData
            m_Framebuffer->Clear(Renderer::Color(0.051f, 0.067f, 0.090f, 1.0f));
            Interface::ImGuiSoftwareRenderer::RenderDrawData(ImGui::GetDrawData(), *m_Framebuffer);

            // Blit pixels to ANativeWindow buffer and post to screen
            BlitToWindow(*m_Framebuffer);
        }
    }
}

} // namespace Sharp::Platform::Android

// Pure C++ NativeActivity entry point
extern "C" void android_main(struct android_app* state) {
    LOGI("Sharp Engine NativeActivity android_main entry point reached!");

    Sharp::Platform::Android::AndroidWindow androidWindow(state);
    if (!androidWindow.Init()) {
        LOGE("Failed to initialize AndroidWindow.");
        return;
    }

    androidWindow.Run();
    LOGI("Sharp Engine NativeActivity android_main exited.");
}
