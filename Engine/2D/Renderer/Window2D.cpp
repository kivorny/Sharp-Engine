#include "Engine/2D/Renderer/Window2D.hpp"
#include <algorithm>
#include <cstring>
#include <cstdlib>

#if defined(__linux__) && !defined(__ANDROID__)
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#define HAS_X11 1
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

std::unique_ptr<Window2D> Window2D::Create(const std::string& title, int32_t width, int32_t height, bool headless) {
    WindowConfig config;
    config.title = title;
    config.width = width;
    config.height = height;
    config.headless = headless;
    return Create(config);
}

bool Window2D::Init() {
    m_ScreenBuffer.assign(static_cast<size_t>(m_Config.width * m_Config.height), 0xFF000000);
    m_IsOpen = true;

    // Headless or CI environment detection (no DISPLAY variable)
    const char* displayEnv = std::getenv("DISPLAY");
    if (m_Config.headless || !displayEnv || displayEnv[0] == '\0') {
        m_Config.headless = true;
        return true;
    }

#if HAS_X11
    Display* display = XOpenDisplay(nullptr);
    if (!display) {
        // Fall back to headless gracefully if display cannot be opened
        m_Config.headless = true;
        return true;
    }

    int screen = DefaultScreen(display);
    Window root = RootWindow(display, screen);

    Window window = XCreateSimpleWindow(
        display, root,
        100, 100,
        static_cast<unsigned int>(m_Config.width),
        static_cast<unsigned int>(m_Config.height),
        1,
        BlackPixel(display, screen),
        WhitePixel(display, screen)
    );

    XStoreName(display, window, m_Config.title.c_str());
    XSelectInput(display, window, ExposureMask | KeyPressMask | StructureNotifyMask);
    XMapWindow(display, window);

    GC gc = XCreateGC(display, window, 0, nullptr);

    m_NativeDisplay = display;
    m_NativeWindow = static_cast<unsigned long>(window);
    m_NativeGC = gc;
#endif

    return true;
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
            }
        }
    }
#endif

    return m_IsOpen;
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
