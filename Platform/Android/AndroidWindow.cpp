#include "Platform/Android/AndroidWindow.hpp"
#include "Engine/2D/Engine2D.hpp"
#include "Engine/2D/Input/Input.hpp"
#include "Engine/Platform/AndroidAssetManager.hpp"
#include "Interface/Splash/SplashView.hpp"
#include "Interface/Main/MainView.hpp"
#include "Functions/Splash/SplashFunctions.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include "Interface/ThirdParty/imgui/backends/imgui_impl_android.h"
#include "Interface/ThirdParty/imgui/backends/imgui_impl_opengl3.h"

#include <android/log.h>
#include <android/window.h>
#include <android/native_activity.h>
#include <jni.h>
#include <algorithm>
#include <cstring>

#define LOG_TAG "SharpEngine"
#define LOGI(...) ((void)__android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__))
#define LOGW(...) ((void)__android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__))
#define LOGE(...) ((void)__android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__))

namespace {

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

    // Comfortable finger touch paddings and sizes
    io.FontGlobalScale = factor;
    style.ScaleAllSizes(factor);
    style.TouchExtraPadding = ImVec2(4.0f * factor, 4.0f * factor);
    style.ScrollbarSize = std::max(style.ScrollbarSize, 20.0f * factor);
    style.GrabMinSize = std::max(style.GrabMinSize, 22.0f * factor);
    style.FramePadding = ImVec2(std::max(style.FramePadding.x, 10.0f * factor), std::max(style.FramePadding.y, 8.0f * factor));
    style.ItemSpacing = ImVec2(std::max(style.ItemSpacing.x, 8.0f * factor), std::max(style.ItemSpacing.y, 10.0f * factor));
    style.WindowPadding = ImVec2(16.0f * factor, 16.0f * factor);
}

float CalculateMobileScale(int width, int height) {
    int minDim = std::min(width, height);
    if (minDim <= 0) return 2.0f;
    // Standard mobile portrait logical width is ~380dp
    float scale = static_cast<float>(minDim) / 380.0f;
    return std::clamp(scale, 1.4f, 4.0f);
}

void SetImmersiveFullscreen(ANativeActivity* activity) {
    if (!activity || !activity->vm || !activity->clazz) return;

    JNIEnv* env = nullptr;
    jint getEnvRes = activity->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    bool shouldDetach = false;
    if (getEnvRes == JNI_EDETACHED) {
        if (activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) {
            LOGE("Failed to attach current thread to JVM for immersive mode");
            return;
        }
        shouldDetach = true;
    } else if (getEnvRes != JNI_OK || !env) {
        LOGE("Failed to get JNIEnv for immersive mode: %d", getEnvRes);
        return;
    }

    jclass activityClass = env->GetObjectClass(activity->clazz);
    if (!activityClass) {
        LOGE("Failed to find activity class");
        if (shouldDetach) activity->vm->DetachCurrentThread();
        return;
    }

    // activity.getWindow()
    jmethodID getWindowMethod = env->GetMethodID(activityClass, "getWindow", "()Landroid/view/Window;");
    if (!getWindowMethod) {
        LOGE("Failed to find getWindow method");
        if (shouldDetach) activity->vm->DetachCurrentThread();
        return;
    }

    jobject windowObj = env->CallObjectMethod(activity->clazz, getWindowMethod);
    if (!windowObj) {
        LOGE("activity.getWindow() returned null");
        if (shouldDetach) activity->vm->DetachCurrentThread();
        return;
    }

    jclass windowClass = env->GetObjectClass(windowObj);

    // window.getDecorView()
    jmethodID getDecorViewMethod = env->GetMethodID(windowClass, "getDecorView", "()Landroid/view/View;");
    if (!getDecorViewMethod) {
        LOGE("Failed to find getDecorView method");
        env->DeleteLocalRef(windowObj);
        if (shouldDetach) activity->vm->DetachCurrentThread();
        return;
    }

    jobject decorViewObj = env->CallObjectMethod(windowObj, getDecorViewMethod);
    if (decorViewObj) {
        jclass viewClass = env->GetObjectClass(decorViewObj);
        jmethodID setSystemUiVisibilityMethod = env->GetMethodID(viewClass, "setSystemUiVisibility", "(I)V");
        if (setSystemUiVisibilityMethod) {
            // View.SYSTEM_UI_FLAG_LAYOUT_STABLE = 0x00000100
            // View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION = 0x00000200
            // View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN = 0x00000400
            // View.SYSTEM_UI_FLAG_HIDE_NAVIGATION = 0x00000002
            // View.SYSTEM_UI_FLAG_FULLSCREEN = 0x00000004
            // View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY = 0x00001000
            const jint flags = 0x00000100 | 0x00000200 | 0x00000400 | 0x00000002 | 0x00000004 | 0x00001000;
            env->CallVoidMethod(decorViewObj, setSystemUiVisibilityMethod, flags);
            LOGI("Applied sticky immersive fullscreen flags to DecorView");
        }
        env->DeleteLocalRef(viewClass);
        env->DeleteLocalRef(decorViewObj);
    }

    // Set WindowManager.LayoutParams.FLAG_FULLSCREEN and clear translucent flags if needed
    // Window.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN = 0x00000400 | FLAG_KEEP_SCREEN_ON = 0x00000080)
    jmethodID addFlagsMethod = env->GetMethodID(windowClass, "addFlags", "(I)V");
    if (addFlagsMethod) {
        env->CallVoidMethod(windowObj, addFlagsMethod, 0x00000400 | 0x00000080);
    }

    env->DeleteLocalRef(windowClass);
    env->DeleteLocalRef(windowObj);
    env->DeleteLocalRef(activityClass);

    if (shouldDetach) {
        activity->vm->DetachCurrentThread();
    }
}

} // anonymous namespace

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
    DestroyEGL();
    if (m_ImGuiInitialized) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplAndroid_Shutdown();
        ImGui::DestroyContext();
        m_ImGuiInitialized = false;
    }
    m_Window = nullptr;
}

bool AndroidWindow::Init() {
    if (!m_AppState) return false;

    m_AppState->userData = this;
    m_AppState->onAppCmd = AppHandleCmd;
    m_AppState->onInputEvent = AppHandleInput;

    if (m_AppState->activity && m_AppState->activity->assetManager) {
        Sharp::Platform::AndroidAssetManager::SetAssetManager(m_AppState->activity->assetManager);
    }

    // Configure Fullscreen and Keep Screen On flags for Android NativeActivity
    if (m_AppState->activity) {
        uint32_t addFlags = AWINDOW_FLAG_FULLSCREEN | AWINDOW_FLAG_KEEP_SCREEN_ON | AWINDOW_FLAG_LAYOUT_NO_LIMITS;
        ANativeActivity_setWindowFlags(m_AppState->activity, addFlags, 0);
        SetImmersiveFullscreen(m_AppState->activity);
        LOGI("Configured Android window flags and sticky immersive fullscreen");
    }

    return true;
}

bool AndroidWindow::InitEGL() {
    if (!m_Window) return false;

    // 1. eglGetDisplay
    if (m_EglDisplay == EGL_NO_DISPLAY) {
        m_EglDisplay = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (m_EglDisplay == EGL_NO_DISPLAY) {
            LOGE("eglGetDisplay failed: 0x%x", eglGetError());
            return false;
        }

        // 2. eglInitialize
        EGLint major = 0, minor = 0;
        if (!eglInitialize(m_EglDisplay, &major, &minor)) {
            LOGE("eglInitialize failed: 0x%x", eglGetError());
            return false;
        }
        LOGI("EGL initialized: version %d.%d", major, minor);
    }

    // 3. eglChooseConfig (RGBA8888, ES3)
    if (m_EglConfig == nullptr) {
        const EGLint attribs[] = {
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
            EGL_BLUE_SIZE, 8,
            EGL_GREEN_SIZE, 8,
            EGL_RED_SIZE, 8,
            EGL_ALPHA_SIZE, 8,
            EGL_DEPTH_SIZE, 0,
            EGL_STENCIL_SIZE, 0,
            EGL_NONE
        };

        EGLint numConfigs = 0;
        if (!eglChooseConfig(m_EglDisplay, attribs, &m_EglConfig, 1, &numConfigs) || numConfigs <= 0) {
            LOGE("eglChooseConfig failed: 0x%x", eglGetError());
            return false;
        }
    }

    // 4. eglCreateWindowSurface
    if (m_EglSurface == EGL_NO_SURFACE) {
        m_EglSurface = eglCreateWindowSurface(m_EglDisplay, m_EglConfig, m_Window, nullptr);
        if (m_EglSurface == EGL_NO_SURFACE) {
            LOGE("eglCreateWindowSurface failed: 0x%x", eglGetError());
            return false;
        }
    }

    // 5. eglCreateContext (OpenGL ES 3.0)
    if (m_EglContext == EGL_NO_CONTEXT) {
        const EGLint contextAttribs[] = {
            EGL_CONTEXT_CLIENT_VERSION, 3,
            EGL_NONE
        };
        m_EglContext = eglCreateContext(m_EglDisplay, m_EglConfig, EGL_NO_CONTEXT, contextAttribs);
        if (m_EglContext == EGL_NO_CONTEXT) {
            LOGE("eglCreateContext failed: 0x%x", eglGetError());
            return false;
        }
    }

    // 6. eglMakeCurrent
    if (!eglMakeCurrent(m_EglDisplay, m_EglSurface, m_EglSurface, m_EglContext)) {
        LOGE("eglMakeCurrent failed: 0x%x", eglGetError());
        return false;
    }

    // 7. eglSwapInterval(1)
    eglSwapInterval(m_EglDisplay, 1);

    // Query dimensions
    eglQuerySurface(m_EglDisplay, m_EglSurface, EGL_WIDTH, &m_Width);
    eglQuerySurface(m_EglDisplay, m_EglSurface, EGL_HEIGHT, &m_Height);
    if (m_Width <= 0 || m_Height <= 0) {
        m_Width = ANativeWindow_getWidth(m_Window);
        m_Height = ANativeWindow_getHeight(m_Window);
    }

    LOGI("EGL and GLES 3.0 initialized successfully. Surface dimensions: %d x %d", m_Width, m_Height);
    glViewport(0, 0, m_Width, m_Height);

    return true;
}

void AndroidWindow::DestroyEGL() {
    if (m_EglDisplay != EGL_NO_DISPLAY) {
        eglMakeCurrent(m_EglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (m_EglSurface != EGL_NO_SURFACE) {
            eglDestroySurface(m_EglDisplay, m_EglSurface);
            m_EglSurface = EGL_NO_SURFACE;
        }
        if (m_EglContext != EGL_NO_CONTEXT) {
            eglDestroyContext(m_EglDisplay, m_EglContext);
            m_EglContext = EGL_NO_CONTEXT;
        }
        eglTerminate(m_EglDisplay);
        m_EglDisplay = EGL_NO_DISPLAY;
    }
    m_EglConfig = nullptr;
}

void AndroidWindow::OnInitWindow(ANativeWindow* window) {
    m_Window = window;
    if (!m_Window) return;

    if (!InitEGL()) {
        LOGE("OnInitWindow: InitEGL failed!");
        return;
    }

    // Initialize ImGui if not initialized yet
    if (!m_ImGuiInitialized) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;

        ImGui::StyleColorsDark();
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowRounding = 6.0f;
        style.FrameRounding = 5.0f;
        style.PopupRounding = 6.0f;
        style.ScrollbarRounding = 5.0f;
        style.GrabRounding = 4.0f;

        float mobileScale = CalculateMobileScale(m_Width, m_Height);
        ApplyMobileStyle(mobileScale);
        LOGI("Applied responsive mobile scale: %.2f (Resolution: %d x %d)", mobileScale, m_Width, m_Height);

        ImGui_ImplAndroid_Init(m_Window);
        ImGui_ImplOpenGL3_Init("#version 300 es");

        m_ImGuiInitialized = true;
        LOGI("ImGui Android & OpenGL3 backends initialized successfully");
    } else {
        // Reconnection after pause/resume
        ImGui_ImplOpenGL3_CreateDeviceObjects();
    }
}

void AndroidWindow::OnTermWindow() {
    if (m_ImGuiInitialized) {
        ImGui_ImplOpenGL3_DestroyDeviceObjects();
    }
    if (m_EglDisplay != EGL_NO_DISPLAY && m_EglSurface != EGL_NO_SURFACE) {
        eglMakeCurrent(m_EglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglDestroySurface(m_EglDisplay, m_EglSurface);
        m_EglSurface = EGL_NO_SURFACE;
    }
    if (m_Window) {
        LOGI("Releasing Android ANativeWindow reference");
        m_Window = nullptr;
    }
}

void AndroidWindow::OnGainFocus() {
    m_HasFocus = true;
    if (m_AppState && m_AppState->activity) {
        uint32_t addFlags = AWINDOW_FLAG_FULLSCREEN | AWINDOW_FLAG_KEEP_SCREEN_ON | AWINDOW_FLAG_LAYOUT_NO_LIMITS;
        ANativeActivity_setWindowFlags(m_AppState->activity, addFlags, 0);
        SetImmersiveFullscreen(m_AppState->activity);
    }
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
                break;

            case AMOTION_EVENT_ACTION_MOVE: {
                size_t pointerCount = AMotionEvent_getPointerCount(event);
                for (size_t i = 0; i < pointerCount; ++i) {
                    int32_t id = AMotionEvent_getPointerId(event, i);
                    float px = AMotionEvent_getX(event, i);
                    float py = AMotionEvent_getY(event, i);
                    Input::Input::SetTouchPosition(id, Math::Vector2{px, py});
                }
                break;
            }

            case AMOTION_EVENT_ACTION_UP:
            case AMOTION_EVENT_ACTION_POINTER_UP:
                Input::Input::SetTouchUp(pointerId, touchPos);
                break;

            case AMOTION_EVENT_ACTION_CANCEL:
                Input::Input::RemoveTouch(pointerId);
                Input::Input::SetMouseButtonState(Input::MouseButton::Left, false);
                break;

            default:
                break;
        }
    }

    if (m_ImGuiInitialized) {
        return ImGui_ImplAndroid_HandleInputEvent(event);
    }
    return 0;
}

void AndroidWindow::Run() {
    LOGI("Sharp Engine Android NativeActivity GPU Run loop starting...");

    Time2D::SetTargetFPS(60);

    std::unique_ptr<Interface::SplashView> splashView;
    std::unique_ptr<Interface::MainView> mainView;

    AndroidAppState currentState = AndroidAppState::Splash;
    bool viewsInitialized = false;

    while (true) {
        int ident;
        int events;
        struct android_poll_source* source = nullptr;

        // Poll events: when window is active and focused, don't block (-1 vs 0 timeout)
        while ((ident = ALooper_pollOnce(
                    (m_Window != nullptr && m_HasFocus && m_EglSurface != EGL_NO_SURFACE) ? 0 : -1,
                    nullptr,
                    &events,
                    (void**)&source)) >= 0) {

            if (source != nullptr) {
                source->process(m_AppState, source);
            }

            // Check if application is exiting
            if (m_AppState->destroyRequested != 0) {
                LOGI("Application destroyRequested received. Cleaning up...");
                splashView.reset();
                mainView.reset();
                if (m_ImGuiInitialized) {
                    ImGui_ImplOpenGL3_Shutdown();
                    ImGui_ImplAndroid_Shutdown();
                    ImGui::DestroyContext();
                    m_ImGuiInitialized = false;
                }
                DestroyEGL();
                return;
            }
        }

        // Only render if we have a valid native window and valid EGL surface
        if (m_Window != nullptr && m_EglDisplay != EGL_NO_DISPLAY && m_EglSurface != EGL_NO_SURFACE && m_EglContext != EGL_NO_CONTEXT) {
            // Update surface size / handle rotation or size change
            EGLint currentW = 0, currentH = 0;
            eglQuerySurface(m_EglDisplay, m_EglSurface, EGL_WIDTH, &currentW);
            eglQuerySurface(m_EglDisplay, m_EglSurface, EGL_HEIGHT, &currentH);
            if (currentW > 0 && currentH > 0 && (currentW != m_Width || currentH != m_Height)) {
                m_Width = currentW;
                m_Height = currentH;
                float newScale = CalculateMobileScale(m_Width, m_Height);
                ApplyMobileStyle(newScale);
                LOGI("Surface dimensions changed to %d x %d, updated mobile scale: %.2f", m_Width, m_Height, newScale);
            }

            // Lazy initialization of views when GL context is valid
            if (!viewsInitialized) {
                splashView = std::make_unique<Interface::SplashView>();
                splashView->Initialize("Logo/logo.png");

                mainView = std::make_unique<Interface::MainView>();
                mainView->Initialize("Saves/projects.cfg");
                viewsInitialized = true;
            }

            Time2D::Update();
            float dt = Time2D::GetDeltaTime();
            if (dt <= 0.0f || dt > 0.1f) {
                dt = 1.0f / 60.0f;
            }

            Input::Input::NewFrame();

            // Prepare ImGui Frame via official backends
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplAndroid_NewFrame();
            ImGuiIO& io = ImGui::GetIO();
            io.DisplaySize = ImVec2(static_cast<float>(m_Width), static_cast<float>(m_Height));
            ImGui::NewFrame();

            // State Machine transitions: Splash -> MainHub
            if (currentState == AndroidAppState::Splash) {
                if (splashView) {
                    splashView->UpdateAndRender(dt);
                    if (splashView->IsFinished()) {
                        currentState = AndroidAppState::MainHub;
                        if (mainView) {
                            mainView->ResetIntroAnimation();
                        }
                        LOGI("Splash screen finished. Transitioned to Main Project Hub.");
                    }
                }
            } else if (currentState == AndroidAppState::MainHub) {
                if (mainView) {
                    mainView->UpdateAndRender(dt);
                }
            }

            ImGui::Render();

            // Clear buffer with engine background color and draw ImGui via GPU
            glViewport(0, 0, m_Width, m_Height);
            glClearColor(0.051f, 0.067f, 0.090f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);

            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

            // Present to screen via GPU EGL buffer swap
            eglSwapBuffers(m_EglDisplay, m_EglSurface);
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
