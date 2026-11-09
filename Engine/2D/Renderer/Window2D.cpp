#include "Engine/2D/Renderer/Window2D.hpp"
#include <algorithm>
#include <cstring>
#include <cstdlib>

#if defined(SHARP_HAS_X11) && SHARP_HAS_X11
    #if defined(__has_include)
        #if __has_include(<X11/Xlib.h>) && __has_include(<X11/Xutil.h>) && __has_include(<X11/Xatom.h>)
            #include <X11/Xlib.h>
            #include <X11/Xutil.h>
            #include <X11/Xatom.h>
            #include <X11/keysym.h>
            #define HAS_X11 1
        #else
            #define HAS_X11 0
        #endif
    #else
        #include <X11/Xlib.h>
        #include <X11/Xutil.h>
        #include <X11/Xatom.h>
        #include <X11/keysym.h>
        #define HAS_X11 1
    #endif
#else
    #define HAS_X11 0
#endif

namespace Sharp::Renderer {

Window2D::Window2D(const WindowConfig& config)
    : m_Config(config) {
}

Window2D::~Window2D() {
    Close();
}

std::unique_ptr<Window2D> Window2D::Create(const WindowConfig& config) {
    auto window = std::make_unique<Window2D>(config);
    if (!window->Init()) {
        return nullptr;
    }
    return window;
}

std::unique_ptr<Window2D> Window2D::Create(const std::string& title, int32_t width, int32_t height, bool headless, bool fullscreen) {
    WindowConfig config;
    config.title = title;
    config.width = width;
    config.height = height;
    config.headless = headless;
    config.fullscreen = fullscreen;
    return Create(config);
}

bool Window2D::Init() {
    // Headless or CI environment detection (no DISPLAY variable)
    const char* displayEnv = std::getenv("DISPLAY");
    if (m_Config.headless || !displayEnv || displayEnv[0] == '\0') {
        m_Config.headless = true;
        m_ScreenBuffer.assign(static_cast<size_t>(m_Config.width * m_Config.height), 0xFF000000);
        m_IsOpen = true;
        return true;
    }

#if HAS_X11
    Display* display = XOpenDisplay(nullptr);
    if (!display) {
        // Fall back to headless gracefully if display cannot be opened
        m_Config.headless = true;
        m_ScreenBuffer.assign(static_cast<size_t>(m_Config.width * m_Config.height), 0xFF000000);
        m_IsOpen = true;
        return true;
    }

    int screen = DefaultScreen(display);
    Window root = RootWindow(display, screen);

    int posX = 100;
    int posY = 100;
    unsigned int winW = static_cast<unsigned int>(m_Config.width);
    unsigned int winH = static_cast<unsigned int>(m_Config.height);

    if (m_Config.fullscreen) {
        int screenW = DisplayWidth(display, screen);
        int screenH = DisplayHeight(display, screen);
        if (screenW > 0 && screenH > 0) {
            winW = static_cast<unsigned int>(screenW);
            winH = static_cast<unsigned int>(screenH);
            m_Config.width = static_cast<int32_t>(winW);
            m_Config.height = static_cast<int32_t>(winH);
            posX = 0;
            posY = 0;
        }
    }

    Window window = XCreateSimpleWindow(
        display, root,
        posX, posY,
        winW,
        winH,
        0,
        BlackPixel(display, screen),
        WhitePixel(display, screen)
    );

    XStoreName(display, window, m_Config.title.c_str());
    XSelectInput(display, window,
        ExposureMask |
        KeyPressMask | KeyReleaseMask |
        ButtonPressMask | ButtonReleaseMask |
        PointerMotionMask |
        StructureNotifyMask
    );

    if (m_Config.fullscreen) {
        Atom wmState = XInternAtom(display, "_NET_WM_STATE", False);
        Atom fullscreenAtom = XInternAtom(display, "_NET_WM_STATE_FULLSCREEN", False);
        if (wmState != None && fullscreenAtom != None) {
            XChangeProperty(
                display, window, wmState, XA_ATOM, 32,
                PropModeReplace, reinterpret_cast<unsigned char*>(&fullscreenAtom), 1
            );
        }
    }

    XMapWindow(display, window);

    GC gc = XCreateGC(display, window, 0, nullptr);

    m_NativeDisplay = display;
    m_NativeWindow = static_cast<unsigned long>(window);
    m_NativeGC = gc;
#endif

    m_ScreenBuffer.assign(static_cast<size_t>(m_Config.width * m_Config.height), 0xFF000000);
    m_IsOpen = true;
    return true;
}

void Window2D::SetFullscreen(bool fullscreen) {
    if (m_Config.fullscreen == fullscreen) return;
    m_Config.fullscreen = fullscreen;

#if HAS_X11
    if (m_NativeDisplay && !m_Config.headless) {
        Display* display = reinterpret_cast<Display*>(m_NativeDisplay);
        Window window = static_cast<Window>(m_NativeWindow);
        int screen = DefaultScreen(display);
        Window root = RootWindow(display, screen);

        Atom wmState = XInternAtom(display, "_NET_WM_STATE", False);
        Atom fullscreenAtom = XInternAtom(display, "_NET_WM_STATE_FULLSCREEN", False);

        if (wmState != None && fullscreenAtom != None) {
            XEvent xev{};
            xev.type = ClientMessage;
            xev.xclient.window = window;
            xev.xclient.message_type = wmState;
            xev.xclient.format = 32;
            xev.xclient.data.l[0] = fullscreen ? 1 : 0; // 1 = _NET_WM_STATE_ADD, 0 = _NET_WM_STATE_REMOVE
            xev.xclient.data.l[1] = static_cast<long>(fullscreenAtom);
            xev.xclient.data.l[2] = 0;
            xev.xclient.data.l[3] = 1;

            XSendEvent(
                display, root, False,
                SubstructureRedirectMask | SubstructureNotifyMask,
                &xev
            );
            XFlush(display);
        }

        if (fullscreen) {
            int screenW = DisplayWidth(display, screen);
            int screenH = DisplayHeight(display, screen);
            if (screenW > 0 && screenH > 0) {
                m_Config.width = static_cast<int32_t>(screenW);
                m_Config.height = static_cast<int32_t>(screenH);
                m_ScreenBuffer.assign(static_cast<size_t>(m_Config.width * m_Config.height), 0xFF000000);
            }
        }
    }
#endif
}

void Window2D::Close() {
    if (!m_IsOpen) return;

#if HAS_X11
    if (m_NativeDisplay) {
        Display* display = reinterpret_cast<Display*>(m_NativeDisplay);
        if (m_NativeGC) {
            XFreeGC(display, reinterpret_cast<GC>(m_NativeGC));
            m_NativeGC = nullptr;
        }
        if (m_NativeWindow) {
            XDestroyWindow(display, static_cast<Window>(m_NativeWindow));
            m_NativeWindow = 0;
        }
        XCloseDisplay(display);
        m_NativeDisplay = nullptr;
    }
#endif

    m_IsOpen = false;
}

#if HAS_X11
namespace {

Input::KeyCode XKeySymToSharpKey(KeySym sym) {
    if (sym >= XK_a && sym <= XK_z) {
        return static_cast<Input::KeyCode>(static_cast<uint16_t>(Input::KeyCode::A) + (sym - XK_a));
    }
    if (sym >= XK_A && sym <= XK_Z) {
        return static_cast<Input::KeyCode>(static_cast<uint16_t>(Input::KeyCode::A) + (sym - XK_A));
    }
    if (sym >= XK_0 && sym <= XK_9) {
        return static_cast<Input::KeyCode>(static_cast<uint16_t>(Input::KeyCode::Num0) + (sym - XK_0));
    }
    if (sym >= XK_F1 && sym <= XK_F12) {
        return static_cast<Input::KeyCode>(static_cast<uint16_t>(Input::KeyCode::F1) + (sym - XK_F1));
    }

    switch (sym) {
        case XK_space: return Input::KeyCode::Space;
        case XK_Return: return Input::KeyCode::Enter;
        case XK_Escape: return Input::KeyCode::Escape;
        case XK_Tab: return Input::KeyCode::Tab;
        case XK_BackSpace: return Input::KeyCode::Backspace;
        case XK_Insert: return Input::KeyCode::Insert;
        case XK_Delete: return Input::KeyCode::Delete;
        case XK_Right: return Input::KeyCode::Right;
        case XK_Left: return Input::KeyCode::Left;
        case XK_Down: return Input::KeyCode::Down;
        case XK_Up: return Input::KeyCode::Up;
        case XK_Page_Up: return Input::KeyCode::PageUp;
        case XK_Page_Down: return Input::KeyCode::PageDown;
        case XK_Home: return Input::KeyCode::Home;
        case XK_End: return Input::KeyCode::End;
        case XK_Caps_Lock: return Input::KeyCode::CapsLock;
        case XK_Scroll_Lock: return Input::KeyCode::ScrollLock;
        case XK_Num_Lock: return Input::KeyCode::NumLock;
        case XK_Print: return Input::KeyCode::PrintScreen;
        case XK_Pause: return Input::KeyCode::Pause;
        case XK_Shift_L: return Input::KeyCode::LeftShift;
        case XK_Shift_R: return Input::KeyCode::RightShift;
        case XK_Control_L: return Input::KeyCode::LeftControl;
        case XK_Control_R: return Input::KeyCode::RightControl;
        case XK_Alt_L: return Input::KeyCode::LeftAlt;
        case XK_Alt_R: return Input::KeyCode::RightAlt;
        case XK_Super_L: return Input::KeyCode::LeftSuper;
        case XK_Super_R: return Input::KeyCode::RightSuper;
        default: return Input::KeyCode::Unknown;
    }
}

} // anonymous namespace
#endif

bool Window2D::PollEvents() {
    if (!m_IsOpen) return false;

#if HAS_X11
    if (m_NativeDisplay && !m_Config.headless) {
        Display* display = reinterpret_cast<Display*>(m_NativeDisplay);
        while (XPending(display) > 0) {
            XEvent event;
            XNextEvent(display, &event);
            if (event.type == DestroyNotify) {
                m_IsOpen = false;
                return false;
            } else if (event.type == KeyPress || event.type == KeyRelease) {
                bool isDown = (event.type == KeyPress);
                KeySym sym = XLookupKeysym(&event.xkey, 0);
                Input::KeyCode code = XKeySymToSharpKey(sym);
                if (code != Input::KeyCode::Unknown) {
                    Input::Input::SetKeyState(code, isDown);
                }
            } else if (event.type == ButtonPress || event.type == ButtonRelease) {
                bool isDown = (event.type == ButtonPress);
                unsigned int button = event.xbutton.button;
                if (button == Button1) {
                    Input::Input::SetMouseButtonState(Input::MouseButton::Left, isDown);
                } else if (button == Button2) {
                    Input::Input::SetMouseButtonState(Input::MouseButton::Middle, isDown);
                } else if (button == Button3) {
                    Input::Input::SetMouseButtonState(Input::MouseButton::Right, isDown);
                } else if (button == Button4) {
                    // Scroll up
                    if (isDown) {
                        Input::Input::SetMouseScrollDelta({0.0f, 1.0f});
                    }
                } else if (button == Button5) {
                    // Scroll down
                    if (isDown) {
                        Input::Input::SetMouseScrollDelta({0.0f, -1.0f});
                    }
                }
            } else if (event.type == MotionNotify) {
                Input::Input::SetMousePosition({
                    static_cast<float>(event.xmotion.x),
                    static_cast<float>(event.xmotion.y)
                });
            }
        }
    }
#endif

    return m_IsOpen;
}

void Window2D::InjectKeyEvent(Input::KeyCode key, bool down) {
    Input::Input::SetKeyState(key, down);
}

void Window2D::InjectMouseButtonEvent(Input::MouseButton button, bool down) {
    Input::Input::SetMouseButtonState(button, down);
}

void Window2D::InjectMouseMoveEvent(float x, float y) {
    Input::Input::SetMousePosition({x, y});
}

void Window2D::InjectMouseScrollEvent(float deltaX, float deltaY) {
    Input::Input::SetMouseScrollDelta({deltaX, deltaY});
}

void Window2D::InjectTouchEvent(const Input::TouchPoint& touch) {
    Input::Input::SetTouch(touch);
}

void Window2D::Present(const Framebuffer& framebuffer) {
    if (!m_IsOpen) return;

    // Copy framebuffer to screen buffer with clipping / resizing if needed
    int32_t copyW = std::min(m_Config.width, framebuffer.GetWidth());
    int32_t copyH = std::min(m_Config.height, framebuffer.GetHeight());

    const uint32_t* src = framebuffer.GetPixels32();
    uint32_t* dst = m_ScreenBuffer.data();

    if (src && dst) {
        for (int32_t y = 0; y < copyH; ++y) {
            std::memcpy(
                dst + (y * m_Config.width),
                src + (y * framebuffer.GetWidth()),
                static_cast<size_t>(copyW) * sizeof(uint32_t)
            );
        }
    }

#if HAS_X11
    if (m_NativeDisplay && !m_Config.headless) {
        Display* display = reinterpret_cast<Display*>(m_NativeDisplay);
        Window window = static_cast<Window>(m_NativeWindow);
        GC gc = reinterpret_cast<GC>(m_NativeGC);

        // Convert RGBA to native BGRA/ARGB for standard X11 24/32-bit visual if needed
        std::vector<uint32_t> x11Pixels(m_ScreenBuffer.size());
        for (size_t i = 0; i < m_ScreenBuffer.size(); ++i) {
            uint32_t c = m_ScreenBuffer[i];
            uint32_t r = c & 0xFF;
            uint32_t g = (c >> 8) & 0xFF;
            uint32_t b = (c >> 16) & 0xFF;
            x11Pixels[i] = (r << 16) | (g << 8) | b;
        }

        XImage* image = XCreateImage(
            display,
            DefaultVisual(display, DefaultScreen(display)),
            24,
            ZPixmap,
            0,
            reinterpret_cast<char*>(x11Pixels.data()),
            static_cast<unsigned int>(m_Config.width),
            static_cast<unsigned int>(m_Config.height),
            32,
            0
        );

        if (image) {
            XPutImage(
                display, window, gc, image,
                0, 0, 0, 0,
                static_cast<unsigned int>(m_Config.width),
                static_cast<unsigned int>(m_Config.height)
            );
            image->data = nullptr; // Don't let XDestroyImage free x11Pixels
            XDestroyImage(image);
            XFlush(display);
        }
    }
#endif
}

} // namespace Sharp::Renderer
