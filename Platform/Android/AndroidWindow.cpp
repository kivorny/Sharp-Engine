#include "Platform/Android/AndroidWindow.hpp"
#include "Engine/2D/Engine2D.hpp"
#include "Engine/2D/Input/Input.hpp"
#include "Engine/Platform/AndroidAssetManager.hpp"
#include "Interface/Splash/SplashView.hpp"
#include "Interface/Main/MainView.hpp"
#include "Interface/Editor/EditorView.hpp"
#include "Functions/Splash/SplashFunctions.hpp"
#include "Interface/ThirdParty/imgui/imgui.h"
#include "Interface/Fonts/FontManager.hpp"
#include "Interface/ThirdParty/imgui/backends/imgui_impl_android.h"
#include "Interface/ThirdParty/imgui/backends/imgui_impl_opengl3.h"

#include <android/log.h>
#include <android/window.h>
#include <android/native_activity.h>
#include <jni.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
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
    style.TouchExtraPadding = ImVec2(6.0f * factor, 6.0f * factor);
    style.ScrollbarSize = 18.0f * factor;
    style.GrabMinSize = 20.0f * factor;
    style.FramePadding = ImVec2(10.0f * factor, 8.0f * factor);
    style.ItemSpacing = ImVec2(8.0f * factor, 8.0f * factor);
    style.WindowPadding = ImVec2(12.0f * factor, 12.0f * factor);
}

float CalculateMobileScale(int width, int height) {
    int minDim = std::min(width, height);
    if (minDim <= 0) return 1.25f;
    // Balanced touch scale: readable without inflating the UI on 1080p/1440p phones.
    float scale = static_cast<float>(minDim) / 720.0f;
    return std::clamp(scale, 1.15f, 1.55f);
}

// ---------------------------------------------------------------------------
// Soft keyboard (JNI). ANativeActivity_showSoftInput is ignored by many devices
// for NativeActivity, so we call InputMethodManager.toggleSoftInput directly.
// ---------------------------------------------------------------------------
void SetSoftKeyboardVisible(ANativeActivity* activity, bool visible) {
    if (!activity || !activity->vm) return;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (activity->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
        attached = true;
    }
    jobject act = activity->clazz;
    jclass ctxCls = env->FindClass("android/content/Context");
    jfieldID fid = env->GetStaticFieldID(ctxCls, "INPUT_METHOD_SERVICE", "Ljava/lang/String;");
    jobject svcName = env->GetStaticObjectField(ctxCls, fid);
    jclass actCls = env->GetObjectClass(act);
    jmethodID getSys = env->GetMethodID(actCls, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;");
    jobject imm = env->CallObjectMethod(act, getSys, svcName);
    if (imm) {
        jclass immCls = env->GetObjectClass(imm);
        if (visible) {
            jmethodID toggle = env->GetMethodID(immCls, "toggleSoftInput", "(II)V");
            env->CallVoidMethod(imm, toggle, 2 /*SHOW_FORCED*/, 0);
        } else {
            jmethodID getWin = env->GetMethodID(actCls, "getWindow", "()Landroid/view/Window;");
            jobject win = env->CallObjectMethod(act, getWin);
            jclass winCls = env->GetObjectClass(win);
            jmethodID getDecor = env->GetMethodID(winCls, "getDecorView", "()Landroid/view/View;");
            jobject decor = env->CallObjectMethod(win, getDecor);
            jclass viewCls = env->GetObjectClass(decor);
            jmethodID getTok = env->GetMethodID(viewCls, "getWindowToken", "()Landroid/os/IBinder;");
            jobject tok = env->CallObjectMethod(decor, getTok);
            jmethodID hide = env->GetMethodID(immCls, "hideSoftInputFromWindow", "(Landroid/os/IBinder;I)Z");
            env->CallBooleanMethod(imm, hide, tok, 0);
        }
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (attached) activity->vm->DetachCurrentThread();
}

// Converts a key event to its unicode char via KeyEvent.getUnicodeChar (soft keyboard letters).
int GetUnicodeChar(ANativeActivity* activity, int32_t action, int32_t keyCode, int32_t metaState) {
    if (!activity || !activity->vm) return 0;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (activity->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return 0;
        attached = true;
    }
    int result = 0;
    jclass keCls = env->FindClass("android/view/KeyEvent");
    if (keCls) {
        jmethodID ctor = env->GetMethodID(keCls, "<init>", "(II)V");
        jmethodID getUc = env->GetMethodID(keCls, "getUnicodeChar", "(I)I");
        jobject ke = env->NewObject(keCls, ctor, action, keyCode);
        if (ke) {
            result = env->CallIntMethod(ke, getUc, metaState);
            env->DeleteLocalRef(ke);
        }
        env->DeleteLocalRef(keCls);
    }
    if (env->ExceptionCheck()) { env->ExceptionClear(); result = 0; }
    if (attached) activity->vm->DetachCurrentThread();
    return result;
}

void SetImmersiveFullscreen(ANativeActivity* activity) {
    // IMPORTANT: android_main runs on the native_app_glue thread, NOT on the Java UI thread.
    // Calling View.setSystemUiVisibility / Window.addFlags through JNI from this thread throws
    // CalledFromWrongThreadException; the pending Java exception then makes ART abort the
    // process on the next JNI call, so the app crashed on every launch.
    // ANativeActivity_setWindowFlags is thread-safe (it posts the change to the UI thread).
    if (!activity) return;
    ANativeActivity_setWindowFlags(
        activity,
        AWINDOW_FLAG_FULLSCREEN | AWINDOW_FLAG_KEEP_SCREEN_ON | AWINDOW_FLAG_LAYOUT_NO_LIMITS,
        0);
    LOGI("Applied fullscreen window flags (thread-safe)");
}

} // anonymous namespace

namespace {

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
    if (m_AppState->activity) {
        Sharp::Platform::AndroidAssetManager::SetActivity(m_AppState->activity);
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

        // Load smooth embedded vector TrueType font (with Latin/Portuguese + UI glyph ranges)
        Interface::LoadEngineVectorFont(16.0f);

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
    if (m_AppState && m_AppState->activity) {
        SetSoftKeyboardVisible(m_AppState->activity, false);
    }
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

    if (eventType == AINPUT_EVENT_TYPE_KEY && m_ImGuiInitialized && m_AppState && m_AppState->activity) {
        int32_t keyAction = AKeyEvent_getAction(event);
        int32_t keyCode = AKeyEvent_getKeyCode(event);

        if (keyAction == AKEY_EVENT_ACTION_UP && keyCode == AKEYCODE_BACK) {
            if (m_CurrentState == AndroidAppState::Editor && m_ActiveEditorView) {
                // If sub-modals or dropdowns are open, close them first
                if (m_ActiveEditorView->IsMeshPreviewOpen()) {
                    m_ActiveEditorView->RequestCloseMeshPreview();
                    return 1;
                }
                if (m_ActiveEditorView->IsHamburgerMenuOpen()) {
                    m_ActiveEditorView->SetHamburgerMenuOpen(false);
                    return 1;
                }
                if (m_ActiveEditorView->IsProjectHubOpen()) {
                    m_ActiveEditorView->SetProjectHubOpen(false);
                    return 1;
                }
                if (m_ActiveEditorView->IsExportHubOpen()) {
                    m_ActiveEditorView->SetExportHubOpen(false);
                    return 1;
                }
                if (m_ActiveEditorView->IsRestartConfirmModalOpen()) {
                    m_ActiveEditorView->SetRestartConfirmModalOpen(false);
                    return 1;
                }
                if (m_ActiveEditorView->IsExitConfirmModalOpen()) {
                    m_ActiveEditorView->SetExitConfirmModalOpen(false);
                    return 1;
                }
                // When back is pressed on main editor screen, trigger exit flow (shows unsaved modal if modified)
                m_ActiveEditorView->TriggerMenuOption("Sair");
                return 1;
            } else if (m_CurrentState == AndroidAppState::MainHub && m_ActiveMainView) {
                if (m_ActiveMainView->IsCreateModalOpen()) {
                    m_ActiveMainView->OpenCreateModal(false);
                    return 1;
                }
                if (m_ActiveMainView->IsImportModalOpen()) {
                    m_ActiveMainView->OpenImportModal(false);
                    return 1;
                }
                if (m_ActiveMainView->IsRenameModalOpen()) {
                    m_ActiveMainView->OpenRenameModal(false);
                    return 1;
                }
                if (m_ActiveMainView->IsDeleteModalOpen()) {
                    m_ActiveMainView->OpenDeleteModal(false);
                    return 1;
                }
            }
        }

        if (keyAction == AKEY_EVENT_ACTION_DOWN && keyCode != AKEYCODE_DEL && keyCode != AKEYCODE_ENTER) {
            int uc = GetUnicodeChar(m_AppState->activity, keyAction, keyCode, AKeyEvent_getMetaState(event));
            if (uc > 0) {
                ImGui::GetIO().AddInputCharacter(static_cast<unsigned int>(uc));
            }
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
    std::unique_ptr<Interface::EditorView> editorView;

    m_CurrentState = AndroidAppState::Splash;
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
                m_ActiveEditorView = nullptr;
                m_ActiveMainView = nullptr;
                editorView.reset();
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
                m_ActiveMainView = mainView.get();
                viewsInitialized = true;

                // Player mode: an exported game carries game/project.sharp
                // inside the APK. Extract it and run the game directly,
                // without splash hub or editor chrome.
                std::vector<uint8_t> probe;
                if (Sharp::Platform::AndroidAssetManager::ReadAsset(
                        "game/project.sharp", probe)) {
                    std::string documents =
                        Sharp::Platform::AndroidAssetManager::
                            GetExternalDocumentsDirectory();
                    if (!documents.empty()) {
                        std::filesystem::path gameDir =
                            std::filesystem::path(documents) / "SharpPlayer" / "game";
                        std::error_code ec;
                        // Clean previous extraction: LoadProject writes a
                        // default scene.sharp here, and stale files from
                        // an older export must not shadow the new game.
                        std::filesystem::remove_all(gameDir, ec);
                        ec.clear();
                        int extractedFiles = 0;
                        for (const std::string& asset :
                             Sharp::Platform::AndroidAssetManager::
                                 ListAssetsRecursive("game")) {
                            std::vector<uint8_t> bytes;
                            if (!Sharp::Platform::AndroidAssetManager::ReadAsset(
                                    asset, bytes)) {
                                continue;
                            }
                            std::filesystem::path relative =
                                std::filesystem::path(asset).lexically_relative("game");
                            std::filesystem::path destination = gameDir / relative;
                            std::filesystem::create_directories(
                                destination.parent_path(), ec);
                            std::ofstream out(destination, std::ios::binary | std::ios::trunc);
                            if (out) {
                                out.write(reinterpret_cast<const char*>(bytes.data()),
                                          static_cast<std::streamsize>(bytes.size()));
                                ++extractedFiles;
                            }
                        }
                        LOGI("Player mode: %d arquivos do jogo extraidos para %s",
                             extractedFiles, gameDir.string().c_str());
                        editorView = std::make_unique<Interface::EditorView>();
                        m_ActiveEditorView = editorView.get();
                        editorView->SetPlayerMode(true);
                        if (editorView->OpenProject(gameDir.string())) {
                            editorView->TriggerPlayToggle();
                            m_CurrentState = AndroidAppState::Editor;
                            LOGI("Player mode: jogo exportado iniciado.");
                        }
                    }
                }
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

            // State Machine transitions: Splash -> MainHub -> Editor -> MainHub
            if (m_CurrentState == AndroidAppState::Splash) {
                if (splashView) {
                    splashView->UpdateAndRender(dt);
                    if (splashView->IsFinished()) {
                        m_CurrentState = AndroidAppState::MainHub;
                        if (mainView) {
                            mainView->ResetIntroAnimation();
                        }
                        LOGI("Splash screen finished. Transitioned to Main Project Hub.");
                    }
                }
            } else if (m_CurrentState == AndroidAppState::MainHub) {
                if (mainView && mainView->HasProjectToOpen()) {
                    std::string projPath = mainView->GetProjectToOpenPath();
                    mainView->ClearProjectToOpen();
                    if (!editorView) {
                        LOGI("Player mode: %d arquivos do jogo extraidos para %s",
                             extractedFiles, gameDir.string().c_str());
                        editorView = std::make_unique<Interface::EditorView>();
                    }
                    m_ActiveEditorView = editorView.get();
                    if (editorView->OpenProject(projPath)) {
                        m_CurrentState = AndroidAppState::Editor;
                        LOGI("Transicionado do Hub para o Editor: %s", projPath.c_str());
                    }
                } else if (mainView) {
                    mainView->UpdateAndRender(dt);
                }
            } else if (m_CurrentState == AndroidAppState::Editor) {
                if (editorView) {
                    editorView->UpdateAndRender(dt);
                    if (editorView->ShouldReturnToHub()) {
                        editorView->ClearReturnToHub();
                        m_CurrentState = AndroidAppState::MainHub;
                        if (mainView) {
                            mainView->Initialize("Saves/projects.cfg");
                            mainView->SkipIntroAnimation();
                        }
                        LOGI("Retornou do Editor para o Hub.");
                    }
                }
            }

            // Virtual Keyboard (Soft Input) support for Android NativeActivity
            static bool s_SoftInputVisible = false;
            if (!m_HasFocus) {
                s_SoftInputVisible = false;
            }

            if (io.WantTextInput && !s_SoftInputVisible) {
                if (m_AppState && m_AppState->activity) {
                    SetSoftKeyboardVisible(m_AppState->activity, true);
                    s_SoftInputVisible = true;
                }
            } else if (!io.WantTextInput && s_SoftInputVisible) {
                if (m_AppState && m_AppState->activity) {
                    SetSoftKeyboardVisible(m_AppState->activity, false);
                    s_SoftInputVisible = false;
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
