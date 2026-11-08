#include "Engine/2D/Input/Input.hpp"
#include "Engine/2D/Renderer/Camera2D.hpp"
#include <array>
#include <algorithm>

namespace Sharp::Input {

namespace {

struct InputState {
    static constexpr size_t KeyCount = static_cast<size_t>(KeyCode::Count);
    static constexpr size_t MouseBtnCount = static_cast<size_t>(MouseButton::Count);

    std::array<bool, KeyCount> currentKeys{};
    std::array<bool, KeyCount> previousKeys{};

    std::array<bool, MouseBtnCount> currentMouseButtons{};
    std::array<bool, MouseBtnCount> previousMouseButtons{};

    Math::Vector2 currentMousePos{0.0f, 0.0f};
    Math::Vector2 previousMousePos{0.0f, 0.0f};
    Math::Vector2 mouseDelta{0.0f, 0.0f};
    bool hasFirstMousePos = false;

    Math::Vector2 mouseScrollDelta{0.0f, 0.0f};

    std::vector<TouchPoint> touches;

    void Reset() {
        currentKeys.fill(false);
        previousKeys.fill(false);
        currentMouseButtons.fill(false);
        previousMouseButtons.fill(false);
        currentMousePos = {0.0f, 0.0f};
        previousMousePos = {0.0f, 0.0f};
        mouseDelta = {0.0f, 0.0f};
        hasFirstMousePos = false;
        mouseScrollDelta = {0.0f, 0.0f};
        touches.clear();
    }
};

InputState& GetState() {
    static InputState state;
    return state;
}

const TouchPoint s_EmptyTouch{};

} // anonymous namespace

bool Input::IsKeyDown(KeyCode key) {
    auto& state = GetState();
    size_t index = static_cast<size_t>(key);
    if (index >= InputState::KeyCount) return false;

    if (key == KeyCode::Shift) {
        return state.currentKeys[static_cast<size_t>(KeyCode::LeftShift)] ||
               state.currentKeys[static_cast<size_t>(KeyCode::RightShift)] ||
               state.currentKeys[static_cast<size_t>(KeyCode::Shift)];
    }
    if (key == KeyCode::Control) {
        return state.currentKeys[static_cast<size_t>(KeyCode::LeftControl)] ||
               state.currentKeys[static_cast<size_t>(KeyCode::RightControl)] ||
               state.currentKeys[static_cast<size_t>(KeyCode::Control)];
    }
    if (key == KeyCode::Alt) {
        return state.currentKeys[static_cast<size_t>(KeyCode::LeftAlt)] ||
               state.currentKeys[static_cast<size_t>(KeyCode::RightAlt)] ||
               state.currentKeys[static_cast<size_t>(KeyCode::Alt)];
    }

    return state.currentKeys[index];
}

bool Input::IsKeyPressed(KeyCode key) {
    auto& state = GetState();
    size_t index = static_cast<size_t>(key);
    if (index >= InputState::KeyCount) return false;

    if (key == KeyCode::Shift) {
        bool curr = IsKeyDown(KeyCode::Shift);
        bool prev = state.previousKeys[static_cast<size_t>(KeyCode::LeftShift)] ||
                    state.previousKeys[static_cast<size_t>(KeyCode::RightShift)] ||
                    state.previousKeys[static_cast<size_t>(KeyCode::Shift)];
        return curr && !prev;
    }
    if (key == KeyCode::Control) {
        bool curr = IsKeyDown(KeyCode::Control);
        bool prev = state.previousKeys[static_cast<size_t>(KeyCode::LeftControl)] ||
                    state.previousKeys[static_cast<size_t>(KeyCode::RightControl)] ||
                    state.previousKeys[static_cast<size_t>(KeyCode::Control)];
        return curr && !prev;
    }
    if (key == KeyCode::Alt) {
        bool curr = IsKeyDown(KeyCode::Alt);
        bool prev = state.previousKeys[static_cast<size_t>(KeyCode::LeftAlt)] ||
                    state.previousKeys[static_cast<size_t>(KeyCode::RightAlt)] ||
                    state.previousKeys[static_cast<size_t>(KeyCode::Alt)];
        return curr && !prev;
    }

    return state.currentKeys[index] && !state.previousKeys[index];
}

bool Input::IsKeyReleased(KeyCode key) {
    auto& state = GetState();
    size_t index = static_cast<size_t>(key);
    if (index >= InputState::KeyCount) return false;

    if (key == KeyCode::Shift) {
        bool curr = IsKeyDown(KeyCode::Shift);
        bool prev = state.previousKeys[static_cast<size_t>(KeyCode::LeftShift)] ||
                    state.previousKeys[static_cast<size_t>(KeyCode::RightShift)] ||
                    state.previousKeys[static_cast<size_t>(KeyCode::Shift)];
        return !curr && prev;
    }
    if (key == KeyCode::Control) {
        bool curr = IsKeyDown(KeyCode::Control);
        bool prev = state.previousKeys[static_cast<size_t>(KeyCode::LeftControl)] ||
                    state.previousKeys[static_cast<size_t>(KeyCode::RightControl)] ||
                    state.previousKeys[static_cast<size_t>(KeyCode::Control)];
        return !curr && prev;
    }
    if (key == KeyCode::Alt) {
        bool curr = IsKeyDown(KeyCode::Alt);
        bool prev = state.previousKeys[static_cast<size_t>(KeyCode::LeftAlt)] ||
                    state.previousKeys[static_cast<size_t>(KeyCode::RightAlt)] ||
                    state.previousKeys[static_cast<size_t>(KeyCode::Alt)];
        return !curr && prev;
    }

    return !state.currentKeys[index] && state.previousKeys[index];
}

bool Input::IsMouseButtonDown(MouseButton button) {
    auto& state = GetState();
    size_t index = static_cast<size_t>(button);
    if (index >= InputState::MouseBtnCount) return false;
    return state.currentMouseButtons[index];
}

bool Input::IsMouseButtonPressed(MouseButton button) {
    auto& state = GetState();
    size_t index = static_cast<size_t>(button);
    if (index >= InputState::MouseBtnCount) return false;
    return state.currentMouseButtons[index] && !state.previousMouseButtons[index];
}

bool Input::IsMouseButtonReleased(MouseButton button) {
    auto& state = GetState();
    size_t index = static_cast<size_t>(button);
    if (index >= InputState::MouseBtnCount) return false;
    return !state.currentMouseButtons[index] && state.previousMouseButtons[index];
}

Math::Vector2 Input::GetMousePosition() {
    return GetState().currentMousePos;
}

Math::Vector2 Input::GetMouseDelta() {
    return GetState().mouseDelta;
}

Math::Vector2 Input::GetMouseScrollDelta() {
    return GetState().mouseScrollDelta;
}

size_t Input::GetTouchCount() {
    return GetState().touches.size();
}

const TouchPoint& Input::GetTouch(size_t index) {
    auto& touches = GetState().touches;
    if (index >= touches.size()) {
        return s_EmptyTouch;
    }
    return touches[index];
}

void Input::NewFrame() {
    auto& state = GetState();
    // Copy current state to previous state
    state.previousKeys = state.currentKeys;
    state.previousMouseButtons = state.currentMouseButtons;

    // Reset accumulated deltas for new frame
    state.previousMousePos = state.currentMousePos;
    state.mouseDelta = {0.0f, 0.0f};
    state.mouseScrollDelta = {0.0f, 0.0f};

    // Clean up ended/canceled touches and update began/moved -> stationary
    std::vector<TouchPoint> activeTouches;
    activeTouches.reserve(state.touches.size());
    for (auto& touch : state.touches) {
        if (touch.phase != TouchPhase::Ended && touch.phase != TouchPhase::Canceled) {
            touch.delta = {0.0f, 0.0f};
            touch.phase = TouchPhase::Stationary;
            activeTouches.push_back(touch);
        }
    }
    state.touches = std::move(activeTouches);
}

void Input::EndFrame() {
    // Currently no-op or placeholder for frame-end cleanup
}

void Input::Reset() {
    GetState().Reset();
}

void Input::SetKeyState(KeyCode key, bool down) {
    size_t index = static_cast<size_t>(key);
    if (index < InputState::KeyCount) {
        GetState().currentKeys[index] = down;
    }
}

void Input::SetMouseButtonState(MouseButton button, bool down) {
    size_t index = static_cast<size_t>(button);
    if (index < InputState::MouseBtnCount) {
        GetState().currentMouseButtons[index] = down;
    }
}

void Input::SetMousePosition(const Math::Vector2& pos) {
    auto& state = GetState();
    if (!state.hasFirstMousePos) {
        state.previousMousePos = pos;
        state.currentMousePos = pos;
        state.mouseDelta = {0.0f, 0.0f};
        state.hasFirstMousePos = true;
    } else {
        state.mouseDelta += (pos - state.currentMousePos);
        state.currentMousePos = pos;
    }
}

void Input::SetMouseScrollDelta(const Math::Vector2& scrollDelta) {
    GetState().mouseScrollDelta += scrollDelta;
}

void Input::SetTouch(const TouchPoint& touch) {
    auto& touches = GetState().touches;
    for (auto& t : touches) {
        if (t.id == touch.id) {
            t.delta = touch.position - t.position;
            t.position = touch.position;
            t.phase = touch.phase;
            return;
        }
    }
    touches.push_back(touch);
}

void Input::RemoveTouch(int32_t touchId) {
    auto& touches = GetState().touches;
    touches.erase(
        std::remove_if(touches.begin(), touches.end(), [touchId](const TouchPoint& t) {
            return t.id == touchId;
        }),
        touches.end()
    );
}

void Input::SetTouchDown(int32_t touchId, const Math::Vector2& pos) {
    TouchPoint touch;
    touch.id = touchId;
    touch.position = pos;
    touch.delta = {0.0f, 0.0f};
    touch.phase = TouchPhase::Began;
    SetTouch(touch);

    // Map primary/first touch to mouse position and left mouse down
    SetMousePosition(pos);
    SetMouseButtonState(MouseButton::Left, true);
}

void Input::SetTouchPosition(int32_t touchId, const Math::Vector2& pos) {
    TouchPoint touch;
    touch.id = touchId;
    touch.position = pos;
    touch.delta = {0.0f, 0.0f};
    touch.phase = TouchPhase::Moved;
    SetTouch(touch);

    SetMousePosition(pos);
}

void Input::SetTouchUp(int32_t touchId, const Math::Vector2& pos) {
    TouchPoint touch;
    touch.id = touchId;
    touch.position = pos;
    touch.delta = {0.0f, 0.0f};
    touch.phase = TouchPhase::Ended;
    SetTouch(touch);

    SetMousePosition(pos);
    SetMouseButtonState(MouseButton::Left, false);
}

Math::Vector2 Input::GetMouseWorldPosition(const Renderer::Camera2D& camera) {
    return camera.ScreenToWorld(GetMousePosition());
}

} // namespace Sharp::Input
