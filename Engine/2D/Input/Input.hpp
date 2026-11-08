#pragma once

#include "Engine/2D/Math/Vector2.hpp"
#include <cstdint>
#include <vector>

namespace Sharp::Renderer {
    class Camera2D;
}

namespace Sharp::Input {

enum class KeyCode : uint16_t {
    Unknown = 0,

    // Printable / Alphabet
    A, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,

    // Numbers
    Num0, Num1, Num2, Num3, Num4,
    Num5, Num6, Num7, Num8, Num9,

    // Function keys
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,

    // Modifiers & Controls
    Space,
    Enter,
    Escape,
    Tab,
    Backspace,
    Insert,
    Delete,
    Right,
    Left,
    Down,
    Up,
    PageUp,
    PageDown,
    Home,
    End,
    CapsLock,
    ScrollLock,
    NumLock,
    PrintScreen,
    Pause,

    // Specific modifier keys
    LeftShift,
    RightShift,
    LeftControl,
    RightControl,
    LeftAlt,
    RightAlt,
    LeftSuper,
    RightSuper,

    // Generic modifiers (map to either left or right)
    Shift,
    Control,
    Alt,

    Count
};

enum class MouseButton : uint8_t {
    Left = 0,
    Right = 1,
    Middle = 2,
    Button4 = 3,
    Button5 = 4,

    Count = 5
};

enum class TouchPhase : uint8_t {
    Began,
    Moved,
    Stationary,
    Ended,
    Canceled
};

struct TouchPoint {
    int32_t id = 0;
    Math::Vector2 position{0.0f, 0.0f};
    Math::Vector2 delta{0.0f, 0.0f};
    TouchPhase phase = TouchPhase::Began;
};

class Input {
public:
    // Keyboard queries
    [[nodiscard]] static bool IsKeyDown(KeyCode key);
    [[nodiscard]] static bool IsKeyPressed(KeyCode key);
    [[nodiscard]] static bool IsKeyReleased(KeyCode key);

    // Mouse queries
    [[nodiscard]] static bool IsMouseButtonDown(MouseButton button);
    [[nodiscard]] static bool IsMouseButtonPressed(MouseButton button);
    [[nodiscard]] static bool IsMouseButtonReleased(MouseButton button);
    [[nodiscard]] static Math::Vector2 GetMousePosition();
    [[nodiscard]] static Math::Vector2 GetMouseDelta();
    [[nodiscard]] static Math::Vector2 GetMouseScrollDelta();

    // Touch queries (Android / Mobile)
    [[nodiscard]] static size_t GetTouchCount();
    [[nodiscard]] static const TouchPoint& GetTouch(size_t index);

    // Frame lifecycle
    static void NewFrame();
    static void EndFrame();
    static void Reset();

    // Event injection (used by Window2D and test automation)
    static void SetKeyState(KeyCode key, bool down);
    static void SetMouseButtonState(MouseButton button, bool down);
    static void SetMousePosition(const Math::Vector2& pos);
    static void SetMouseScrollDelta(const Math::Vector2& scrollDelta);

    // Touch injection
    static void SetTouch(const TouchPoint& touch);
    static void RemoveTouch(int32_t touchId);
    static void SetTouchDown(int32_t touchId, const Math::Vector2& pos);
    static void SetTouchPosition(int32_t touchId, const Math::Vector2& pos);
    static void SetTouchUp(int32_t touchId, const Math::Vector2& pos);

    // Camera 2D Integration
    [[nodiscard]] static Math::Vector2 GetMouseWorldPosition(const Renderer::Camera2D& camera);
};

} // namespace Sharp::Input
