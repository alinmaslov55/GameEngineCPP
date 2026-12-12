#include "Engine/Core/Input/Input.h"
#include "Engine/Renderer/Cameras/PerspectiveCamera.h"
#include "Engine/Utils/Logger.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Engine {

namespace {

constexpr size_t kMaxMouseButtons = InputActionMap::kMaxMouseButtons;
constexpr float kTriggerPressThreshold = 0.5f;
constexpr float kTriggerReleaseThreshold = 0.35f;
constexpr float kDeviceSwitchAxisThreshold = 0.25f;
constexpr float kDeviceSwitchMouseMotionThreshold = 25.0f;
constexpr float kMouseTravelWindowSec = 0.25f;
constexpr float kMouseIdleToKeyboardOnlySec = 1.25f;
constexpr float kLegacySingleAxisDeadzone = 8000.0f / 32767.0f;
constexpr float kAimStickDeadzone = 0.20f;
constexpr float kCursorFootDeadzone = 0.35f;
constexpr float kRightStickAimHoldSec = 0.40f;

struct InputState {
    std::array<bool, SDL_SCANCODE_COUNT> CurrKeys{};
    std::array<bool, SDL_SCANCODE_COUNT> PrevKeys{};
    std::array<bool, SDL_SCANCODE_COUNT> LatchedKeysDown{};
    std::array<uint64_t, SDL_SCANCODE_COUNT> KeyPressOrder{};
    uint64_t NextKeyPressSeq = 1;
    uint64_t InputFrameCount = 0;

    std::array<bool, kMaxMouseButtons> CurrMouseButtons{};
    std::array<bool, kMaxMouseButtons> PrevMouseButtons{};
    std::array<bool, kMaxMouseButtons> LatchedMouseButtonsDown{};
    std::array<bool, kMaxMouseButtons> ConsumedMouseButtons{};
    glm::vec2 MousePosition{0.0f, 0.0f};
    float ScrollDeltaX = 0.0f;
    float ScrollDeltaY = 0.0f;

    std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> CurrPadButtons{};
    std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> PrevPadButtons{};
    std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> LatchedPadButtonsDown{};
    std::array<float, SDL_GAMEPAD_AXIS_COUNT> CurrPadAxes{};
    std::array<float, SDL_GAMEPAD_AXIS_COUNT> PrevPadAxes{};
    std::array<bool, SDL_GAMEPAD_AXIS_COUNT> CurrTriggerLatched{};
    std::array<bool, SDL_GAMEPAD_AXIS_COUNT> PrevTriggerLatched{};

    InputDeviceMode ActiveDeviceMode = InputDeviceMode::KeyboardMouse;
    ControlSchemePreference SchemePreference = ControlSchemePreference::Auto;
    float MouseIdleTimer = 0.0f;
    float AccumulatedMouseTravelPx = 0.0f;
    float MouseTravelWindowTimer = 0.0f;
    float RightStickAimHoldTimer = 0.0f;
    glm::vec2 LastRightStickAimXZ{ 0.0f, 0.0f };
    bool KeyboardActivityThisFrame = false;
    bool GamepadConnectedForTesting = false;
    bool GameplayInputBlocked = false;
    bool WindowFocusLostThisFrame = false;
    bool PauseOnFocusLossEnabled = true;

    glm::vec2 ViewportTopLeft{ 0.0f, 0.0f };
    glm::vec2 ViewportSize{ 0.0f, 0.0f };

    float LastRumbleLow01 = 0.0f;
    float LastRumbleHigh01 = 0.0f;
    uint32_t LastRumbleDurationMs = 0;
    uint32_t RumbleCallCount = 0;

    InputActionMap Actions;

    void ResetBuffers() noexcept {
        CurrKeys.fill(false);
        PrevKeys.fill(false);
        LatchedKeysDown.fill(false);
        KeyPressOrder.fill(0);
        NextKeyPressSeq = 1;
        InputFrameCount = 0;
        CurrMouseButtons.fill(false);
        PrevMouseButtons.fill(false);
        LatchedMouseButtonsDown.fill(false);
        ConsumedMouseButtons.fill(false);
        MousePosition = { 0.0f, 0.0f };
        ScrollDeltaX = 0.0f;
        ScrollDeltaY = 0.0f;
        CurrPadButtons.fill(false);
        PrevPadButtons.fill(false);
        LatchedPadButtonsDown.fill(false);
        CurrPadAxes.fill(0.0f);
        PrevPadAxes.fill(0.0f);
        CurrTriggerLatched.fill(false);
        PrevTriggerLatched.fill(false);
        ActiveDeviceMode = InputDeviceMode::KeyboardMouse;
        SchemePreference = ControlSchemePreference::Auto;
        MouseIdleTimer = 0.0f;
        AccumulatedMouseTravelPx = 0.0f;
        MouseTravelWindowTimer = 0.0f;
        RightStickAimHoldTimer = 0.0f;
        LastRightStickAimXZ = { 0.0f, 0.0f };
        KeyboardActivityThisFrame = false;
        GamepadConnectedForTesting = false;
        GameplayInputBlocked = false;
        WindowFocusLostThisFrame = false;
        PauseOnFocusLossEnabled = true;
        ViewportTopLeft = { 0.0f, 0.0f };
        ViewportSize = { 0.0f, 0.0f };
        LastRumbleLow01 = 0.0f;
        LastRumbleHigh01 = 0.0f;
        LastRumbleDurationMs = 0;
        RumbleCallCount = 0;
        ENGINE_CORE_TRACE("InputState: Buffers reset");
    }
};

InputState s_State;

bool IsValidScancode(SDL_Scancode key) noexcept {
    return InputActionMap::IsValidScancode(key);
}

bool IsValidMouseButton(int button) noexcept {
    return InputActionMap::IsValidMouseButton(button);
}

bool IsValidGamepadButton(SDL_GamepadButton btn) noexcept {
    return InputActionMap::IsValidGamepadButton(btn);
}

bool IsValidGamepadAxis(SDL_GamepadAxis axis) noexcept {
    return InputActionMap::IsValidGamepadAxis(axis);
}

glm::vec2 NormalizeXZOrDefault(glm::vec2 vec, glm::vec2 defaultDir = { 0.0f, -1.0f }) noexcept {
    if (!std::isfinite(vec.x) || !std::isfinite(vec.y)) {
        return defaultDir;
    }
    const float lenSq = vec.x * vec.x + vec.y * vec.y;
    if (lenSq <= 1e-6f) {
        return defaultDir;
    }
    return vec / std::sqrt(lenSq);
}

glm::vec2 ProjectStickToCameraXZ(const PerspectiveCamera& camera, glm::vec2 stick2D) noexcept {
    const glm::vec3& rightXZ = camera.GetRightXZ();
    const glm::vec3& forwardXZ = camera.GetForwardXZ();
    return {
        rightXZ.x * stick2D.x + forwardXZ.x * stick2D.y,
        rightXZ.z * stick2D.x + forwardXZ.z * stick2D.y
    };
}

bool EvaluateBinding(const ActionBinding& binding, bool usePrevious) noexcept {
    const auto& keys = usePrevious ? s_State.PrevKeys : s_State.CurrKeys;
    const auto& mouse = usePrevious ? s_State.PrevMouseButtons : s_State.CurrMouseButtons;
    const auto& padBtns = usePrevious ? s_State.PrevPadButtons : s_State.CurrPadButtons;

    if (IsValidScancode(binding.PrimaryKey) && keys[static_cast<size_t>(binding.PrimaryKey)]) {
        return true;
    }
    if (IsValidScancode(binding.SecondaryKey) && keys[static_cast<size_t>(binding.SecondaryKey)]) {
        return true;
    }
    if (IsValidMouseButton(binding.MouseButton)) {
        const size_t btnIdx = static_cast<size_t>(binding.MouseButton);
        if (mouse[btnIdx] && (usePrevious || !s_State.ConsumedMouseButtons[btnIdx])) {
            return true;
        }
    }
    if (IsValidGamepadButton(binding.PadButton) && padBtns[static_cast<size_t>(binding.PadButton)]) {
        return true;
    }
    if (IsValidGamepadButton(binding.SecondaryPadButton) && padBtns[static_cast<size_t>(binding.SecondaryPadButton)]) {
        return true;
    }
    const auto& trigLatched = usePrevious ? s_State.PrevTriggerLatched : s_State.CurrTriggerLatched;
    if (IsValidGamepadAxis(binding.PadTriggerAxis) &&
        trigLatched[static_cast<size_t>(binding.PadTriggerAxis)]) {
        return true;
    }
    return false;
}

} // namespace

SDL_Gamepad* Input::s_Gamepad{nullptr};

void Input::Init() {
    ENGINE_CORE_TRACE_FUNC();
    ENGINE_CORE_INFO("Initializing Input system...");
    s_State.ResetBuffers();
    s_State.Actions.Clear();
    s_State.Actions.RegisterDefaults();

    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        ENGINE_CORE_ERROR("Failed to initialize Gamepad subsystem: {}", SDL_GetError());
    }
    ConnectFirstGamepad();
    ENGINE_CORE_INFO("Input system initialized");
}

void Input::Shutdown() {
    ENGINE_CORE_TRACE_FUNC();
    ENGINE_CORE_INFO("Shutting down Input system...");
    if (s_Gamepad) {
        SDL_CloseGamepad(s_Gamepad);
        s_Gamepad = nullptr;
    }
    s_State.ResetBuffers();
    s_State.Actions.Clear();
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    ENGINE_CORE_INFO("Input system shut down");
}

void Input::BeginFrame() {
    s_State.PrevKeys = s_State.CurrKeys;
    s_State.PrevMouseButtons = s_State.CurrMouseButtons;
    s_State.PrevPadButtons = s_State.CurrPadButtons;
    s_State.PrevPadAxes = s_State.CurrPadAxes;
    s_State.PrevTriggerLatched = s_State.CurrTriggerLatched;
    s_State.ScrollDeltaX = 0.0f;
    s_State.ScrollDeltaY = 0.0f;
    s_State.LatchedKeysDown.fill(false);
    s_State.LatchedMouseButtonsDown.fill(false);
    s_State.ConsumedMouseButtons.fill(false);
    s_State.LatchedPadButtonsDown.fill(false);
    s_State.WindowFocusLostThisFrame = false;
    ++s_State.InputFrameCount;
}

uint64_t Input::GetInputFrameCount() noexcept {
    return s_State.InputFrameCount;
}

void Input::Update() {
    int numKeys = 0;
    const bool* keyState = SDL_GetKeyboardState(&numKeys);
    if (keyState && numKeys > 0) {
        const size_t count = std::min(static_cast<size_t>(numKeys), s_State.CurrKeys.size());
        std::copy_n(keyState, count, s_State.CurrKeys.begin());
        if (count < s_State.CurrKeys.size()) {
            std::fill(s_State.CurrKeys.begin() + static_cast<ptrdiff_t>(count), s_State.CurrKeys.end(), false);
        }
    }

    float mx = 0.0f;
    float my = 0.0f;
    const SDL_MouseButtonFlags mouseMask = SDL_GetMouseState(&mx, &my);
    s_State.MousePosition = { mx, my };
    for (size_t b = 1; b < kMaxMouseButtons; ++b) {
        s_State.CurrMouseButtons[b] = (mouseMask & SDL_BUTTON_MASK(static_cast<int>(b))) != 0;
    }

    if (s_Gamepad) {
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b) {
            s_State.CurrPadButtons[static_cast<size_t>(b)] =
                SDL_GetGamepadButton(s_Gamepad, static_cast<SDL_GamepadButton>(b));
        }
        for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; ++a) {
            const Sint16 raw = SDL_GetGamepadAxis(s_Gamepad, static_cast<SDL_GamepadAxis>(a));
            const float val = NormalizeGamepadAxis(raw);
            s_State.CurrPadAxes[static_cast<size_t>(a)] = val;
            if (val > kTriggerPressThreshold) {
                s_State.CurrTriggerLatched[static_cast<size_t>(a)] = true;
            } else if (val < kTriggerReleaseThreshold) {
                s_State.CurrTriggerLatched[static_cast<size_t>(a)] = false;
            }
        }
    } else if (!s_State.GamepadConnectedForTesting) {
        s_State.CurrPadButtons.fill(false);
        s_State.CurrPadAxes.fill(0.0f);
        s_State.CurrTriggerLatched.fill(false);
    }

    // Merge latched edge transitions to prevent dropping sub-frame taps
    for (size_t k = 0; k < s_State.CurrKeys.size(); ++k) {
        if (s_State.LatchedKeysDown[k]) {
            s_State.CurrKeys[k] = true;
        }
        if (s_State.CurrKeys[k]) {
            if (!s_State.PrevKeys[k] && s_State.KeyPressOrder[k] == 0) {
                s_State.KeyPressOrder[k] = s_State.NextKeyPressSeq++;
            }
        } else {
            s_State.KeyPressOrder[k] = 0;
        }
    }
    for (size_t b = 1; b < kMaxMouseButtons; ++b) {
        if (s_State.LatchedMouseButtonsDown[b]) {
            s_State.CurrMouseButtons[b] = true;
        }
    }
    for (size_t b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b) {
        if (s_State.LatchedPadButtonsDown[b]) {
            s_State.CurrPadButtons[b] = true;
        }
    }
}

void Input::OnMouseWheel(float wheelX, float wheelY) {
    s_State.ScrollDeltaX += wheelX;
    s_State.ScrollDeltaY += wheelY;
    if (wheelX != 0.0f || wheelY != 0.0f) {
#ifndef NDEBUG
        const InputDeviceMode prevMode = s_State.ActiveDeviceMode;
#endif
        s_State.ActiveDeviceMode = InputDeviceMode::KeyboardMouse;
#ifndef NDEBUG
        if (prevMode != s_State.ActiveDeviceMode) {
            ENGINE_CORE_DEBUG("Input: ActiveDeviceMode switched {} -> {} (mouse wheel)",
                              static_cast<int>(prevMode), static_cast<int>(s_State.ActiveDeviceMode));
        }
#endif
    }
}

void Input::OnKeyEvent(bool pressed) {
    if (pressed) {
        s_State.KeyboardActivityThisFrame = true;
        if (s_State.SchemePreference == ControlSchemePreference::Auto &&
            s_State.ActiveDeviceMode == InputDeviceMode::Gamepad) {
#ifndef NDEBUG
            const InputDeviceMode prevMode = s_State.ActiveDeviceMode;
#endif
            s_State.ActiveDeviceMode = (s_State.MouseIdleTimer >= kMouseIdleToKeyboardOnlySec)
                ? InputDeviceMode::KeyboardOnly
                : InputDeviceMode::KeyboardMouse;
#ifndef NDEBUG
            ENGINE_CORE_DEBUG("Input: ActiveDeviceMode switched {} -> {} (keyboard activity)",
                              static_cast<int>(prevMode), static_cast<int>(s_State.ActiveDeviceMode));
#endif
        }
    }
}

void Input::OnKeyEvent(SDL_Scancode key, bool pressed) {
    if (!IsValidScancode(key)) {
        return;
    }
    const size_t idx = static_cast<size_t>(key);
    if (pressed) {
        s_State.KeyboardActivityThisFrame = true;
        if (s_State.SchemePreference == ControlSchemePreference::Auto &&
            s_State.ActiveDeviceMode == InputDeviceMode::Gamepad) {
#ifndef NDEBUG
            const InputDeviceMode prevMode = s_State.ActiveDeviceMode;
#endif
            s_State.ActiveDeviceMode = (s_State.MouseIdleTimer >= kMouseIdleToKeyboardOnlySec)
                ? InputDeviceMode::KeyboardOnly
                : InputDeviceMode::KeyboardMouse;
#ifndef NDEBUG
            ENGINE_CORE_DEBUG("Input: ActiveDeviceMode switched {} -> {} (key scancode={})",
                              static_cast<int>(prevMode), static_cast<int>(s_State.ActiveDeviceMode),
                              static_cast<int>(key));
#endif
        }
        s_State.LatchedKeysDown[idx] = true;
        if (!s_State.CurrKeys[idx] && s_State.KeyPressOrder[idx] == 0) {
            s_State.KeyPressOrder[idx] = s_State.NextKeyPressSeq++;
        }
    } else {
        s_State.KeyPressOrder[idx] = 0;
    }
}

void Input::OnMouseButtonEvent(bool pressed) {
    if (pressed) {
        s_State.MouseIdleTimer = 0.0f;
        s_State.AccumulatedMouseTravelPx = 0.0f;
        if (s_State.SchemePreference == ControlSchemePreference::Auto) {
#ifndef NDEBUG
            const InputDeviceMode prevMode = s_State.ActiveDeviceMode;
#endif
            s_State.ActiveDeviceMode = InputDeviceMode::KeyboardMouse;
#ifndef NDEBUG
            if (prevMode != s_State.ActiveDeviceMode) {
                ENGINE_CORE_DEBUG("Input: ActiveDeviceMode switched {} -> {} (mouse button)",
                                  static_cast<int>(prevMode), static_cast<int>(s_State.ActiveDeviceMode));
            }
#endif
        }
    }
}

void Input::OnMouseButtonEvent(int button, bool pressed) {
    if (pressed) {
        s_State.MouseIdleTimer = 0.0f;
        s_State.AccumulatedMouseTravelPx = 0.0f;
        if (s_State.SchemePreference == ControlSchemePreference::Auto) {
#ifndef NDEBUG
            const InputDeviceMode prevMode = s_State.ActiveDeviceMode;
#endif
            s_State.ActiveDeviceMode = InputDeviceMode::KeyboardMouse;
#ifndef NDEBUG
            if (prevMode != s_State.ActiveDeviceMode) {
                ENGINE_CORE_DEBUG("Input: ActiveDeviceMode switched {} -> {} (mouse button {})",
                                  static_cast<int>(prevMode), static_cast<int>(s_State.ActiveDeviceMode), button);
            }
#endif
        }
        if (button >= 1 && static_cast<size_t>(button) < kMaxMouseButtons) {
            s_State.LatchedMouseButtonsDown[static_cast<size_t>(button)] = true;
        }
    }
}

void Input::OnMouseMotionEvent(float relX, float relY) {
    const float motion = std::abs(relX) + std::abs(relY);
    if (motion > 0.0f) {
        s_State.AccumulatedMouseTravelPx += motion;
        s_State.MouseTravelWindowTimer = kMouseTravelWindowSec;
        if (s_State.AccumulatedMouseTravelPx > kDeviceSwitchMouseMotionThreshold) {
            s_State.MouseIdleTimer = 0.0f;
            s_State.AccumulatedMouseTravelPx = 0.0f;
            s_State.MouseTravelWindowTimer = 0.0f;
            if (s_State.SchemePreference == ControlSchemePreference::Auto) {
#ifndef NDEBUG
                const InputDeviceMode prevMode = s_State.ActiveDeviceMode;
#endif
                s_State.ActiveDeviceMode = InputDeviceMode::KeyboardMouse;
#ifndef NDEBUG
                if (prevMode != s_State.ActiveDeviceMode) {
                    ENGINE_CORE_DEBUG("Input: ActiveDeviceMode switched {} -> {} (mouse motion)",
                                      static_cast<int>(prevMode), static_cast<int>(s_State.ActiveDeviceMode));
                }
#endif
            }
        }
    }
}

void Input::OnGamepadButtonEvent(bool pressed) {
    if (pressed) {
#ifndef NDEBUG
        const InputDeviceMode prevMode = s_State.ActiveDeviceMode;
#endif
        s_State.ActiveDeviceMode = InputDeviceMode::Gamepad;
#ifndef NDEBUG
        if (prevMode != s_State.ActiveDeviceMode) {
            ENGINE_CORE_DEBUG("Input: ActiveDeviceMode switched {} -> {} (gamepad button)",
                              static_cast<int>(prevMode), static_cast<int>(s_State.ActiveDeviceMode));
        }
#endif
    }
}

void Input::OnGamepadButtonEvent(SDL_GamepadButton button, bool pressed) {
    if (pressed) {
#ifndef NDEBUG
        const InputDeviceMode prevMode = s_State.ActiveDeviceMode;
#endif
        s_State.ActiveDeviceMode = InputDeviceMode::Gamepad;
#ifndef NDEBUG
        if (prevMode != s_State.ActiveDeviceMode) {
            ENGINE_CORE_DEBUG("Input: ActiveDeviceMode switched {} -> {} (gamepad button {})",
                              static_cast<int>(prevMode), static_cast<int>(s_State.ActiveDeviceMode),
                              static_cast<int>(button));
        }
#endif
        if (IsValidGamepadButton(button)) {
            s_State.LatchedPadButtonsDown[static_cast<size_t>(button)] = true;
        }
    }
}

void Input::OnGamepadAxisEvent(SDL_GamepadAxis axis, float normalizedValue) {
    if (!IsValidGamepadAxis(axis)) {
        return;
    }
    const bool activeAxis = (axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)
        ? (normalizedValue > kDeviceSwitchAxisThreshold)
        : (std::abs(normalizedValue) > kDeviceSwitchAxisThreshold);
    if (activeAxis) {
#ifndef NDEBUG
        const InputDeviceMode prevMode = s_State.ActiveDeviceMode;
#endif
        s_State.ActiveDeviceMode = InputDeviceMode::Gamepad;
#ifndef NDEBUG
        if (prevMode != s_State.ActiveDeviceMode) {
            ENGINE_CORE_DEBUG("Input: ActiveDeviceMode switched {} -> {} (gamepad axis {})",
                              static_cast<int>(prevMode), static_cast<int>(s_State.ActiveDeviceMode),
                              static_cast<int>(axis));
        }
#endif
    }
}

void Input::OnGamepadAdded(SDL_JoystickID which) {
    ENGINE_CORE_TRACE_FUNC();
    if (!s_Gamepad) {
        s_Gamepad = SDL_OpenGamepad(which);
        if (s_Gamepad) {
            const char* name = SDL_GetGamepadName(s_Gamepad);
            ENGINE_CORE_INFO("Connected gamepad: {}", name ? name : "Unknown Gamepad");
        } else {
            ENGINE_CORE_WARN("Input::OnGamepadAdded: Failed to open gamepad {}: {}", which, SDL_GetError());
        }
    }
}

bool Input::IsActiveGamepad(SDL_JoystickID which) noexcept {
    if (s_State.GamepadConnectedForTesting) {
        return true;
    }
    if (s_Gamepad) {
        return SDL_GetGamepadID(s_Gamepad) == which;
    }
    return false;
}

void Input::OnGamepadRemoved(SDL_JoystickID which) {
    ENGINE_CORE_TRACE_FUNC();
    if (s_Gamepad && SDL_GetGamepadID(s_Gamepad) == which) {
        const char* name = SDL_GetGamepadName(s_Gamepad);
        ENGINE_CORE_INFO("Disconnected gamepad: {}", name ? name : "Unknown Gamepad");
        SDL_CloseGamepad(s_Gamepad);
        s_Gamepad = nullptr;
        s_State.CurrPadButtons.fill(false);
        s_State.CurrPadAxes.fill(0.0f);
        s_State.LatchedPadButtonsDown.fill(false);
        ConnectFirstGamepad();
        if (!s_Gamepad && !s_State.GamepadConnectedForTesting) {
            s_State.ActiveDeviceMode = InputDeviceMode::KeyboardMouse;
        }
    } else if (s_State.GamepadConnectedForTesting) {
        s_State.CurrPadButtons.fill(false);
        s_State.CurrPadAxes.fill(0.0f);
        s_State.LatchedPadButtonsDown.fill(false);
        s_State.GamepadConnectedForTesting = false;
        s_State.ActiveDeviceMode = InputDeviceMode::KeyboardMouse;
    }
}

void Input::ConnectFirstGamepad() {
    ENGINE_CORE_TRACE_FUNC();
    int count = 0;
    SDL_JoystickID* joysticks = SDL_GetGamepads(&count);
    if (joysticks && count > 0) {
        s_Gamepad = SDL_OpenGamepad(joysticks[0]);
        if (s_Gamepad) {
            const char* name = SDL_GetGamepadName(s_Gamepad);
            ENGINE_CORE_INFO("Connected gamepad: {}", name ? name : "Unknown Gamepad");
        } else {
            ENGINE_CORE_WARN("Input::ConnectFirstGamepad: Failed to open gamepad {}: {}", joysticks[0], SDL_GetError());
        }
    }
    SDL_free(joysticks);
}

bool Input::IsKeyPressed(SDL_Scancode keycode) {
    if (!IsValidScancode(keycode)) {
        return false;
    }
    return s_State.CurrKeys[static_cast<size_t>(keycode)];
}

bool Input::IsKeyJustPressed(SDL_Scancode key) {
    if (!IsValidScancode(key)) {
        return false;
    }
    const size_t idx = static_cast<size_t>(key);
    return !s_State.PrevKeys[idx] && s_State.CurrKeys[idx];
}

bool Input::IsKeyJustReleased(SDL_Scancode key) {
    if (!IsValidScancode(key)) {
        return false;
    }
    const size_t idx = static_cast<size_t>(key);
    return s_State.PrevKeys[idx] && !s_State.CurrKeys[idx];
}

bool Input::IsMouseButtonPressed(int button) {
    if (!IsValidMouseButton(button)) {
        return false;
    }
    return s_State.CurrMouseButtons[static_cast<size_t>(button)];
}

bool Input::IsMouseButtonJustPressed(int button) {
    if (!IsValidMouseButton(button)) {
        return false;
    }
    const size_t idx = static_cast<size_t>(button);
    return !s_State.PrevMouseButtons[idx] && s_State.CurrMouseButtons[idx];
}

bool Input::IsMouseButtonJustReleased(int button) {
    if (!IsValidMouseButton(button)) {
        return false;
    }
    const size_t idx = static_cast<size_t>(button);
    return s_State.PrevMouseButtons[idx] && !s_State.CurrMouseButtons[idx];
}

glm::vec2 Input::GetMousePosition() {
    return s_State.MousePosition;
}

float Input::GetMouseScrollDeltaX() noexcept {
    return s_State.ScrollDeltaX;
}

float Input::GetMouseScrollDeltaY() noexcept {
    return s_State.ScrollDeltaY;
}

InputDeviceMode Input::GetActiveDeviceMode() noexcept {
    return s_State.ActiveDeviceMode;
}

void Input::SetControlSchemePreference(ControlSchemePreference pref) noexcept {
    ENGINE_CORE_TRACE_FUNC();
    s_State.SchemePreference = pref;
    switch (pref) {
    case ControlSchemePreference::KeyboardMouse:
        s_State.ActiveDeviceMode = InputDeviceMode::KeyboardMouse;
        break;
    case ControlSchemePreference::KeyboardOnly:
        s_State.ActiveDeviceMode = InputDeviceMode::KeyboardOnly;
        break;
    case ControlSchemePreference::Gamepad:
        s_State.ActiveDeviceMode = InputDeviceMode::Gamepad;
        break;
    case ControlSchemePreference::Auto:
    default:
        break;
    }
    ENGINE_CORE_DEBUG("Input: Control scheme preference set to {} (activeMode={})",
                      static_cast<int>(pref), static_cast<int>(s_State.ActiveDeviceMode));
}

ControlSchemePreference Input::GetControlSchemePreference() noexcept {
    return s_State.SchemePreference;
}

void Input::NotifyWindowFocusLost() noexcept {
    if (!s_State.WindowFocusLostThisFrame) {
        ENGINE_CORE_DEBUG("Input: Window focus lost notification recorded");
    }
    s_State.WindowFocusLostThisFrame = true;
}

bool Input::WasWindowFocusLostThisFrame() noexcept {
    return s_State.WindowFocusLostThisFrame;
}

void Input::SetPauseOnFocusLossEnabled(bool enabled) noexcept {
    if (s_State.PauseOnFocusLossEnabled != enabled) {
        ENGINE_CORE_DEBUG("Input: PauseOnFocusLoss set to {}", enabled);
    }
    s_State.PauseOnFocusLossEnabled = enabled;
}

bool Input::IsPauseOnFocusLossEnabled() noexcept {
    return s_State.PauseOnFocusLossEnabled;
}

void Input::AdvanceDeviceIdleTimers(float deltaTime) noexcept {
    if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
        s_State.RightStickAimHoldTimer = std::max(0.0f, s_State.RightStickAimHoldTimer - deltaTime);
        if (s_State.MouseTravelWindowTimer > 0.0f) {
            s_State.MouseTravelWindowTimer = std::max(0.0f, s_State.MouseTravelWindowTimer - deltaTime);
            if (s_State.MouseTravelWindowTimer <= 0.0f) {
                s_State.AccumulatedMouseTravelPx = 0.0f;
            }
        }
    }
    if (s_State.SchemePreference != ControlSchemePreference::Auto) {
        SetControlSchemePreference(s_State.SchemePreference);
        s_State.KeyboardActivityThisFrame = false;
        return;
    }
    if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
        s_State.MouseIdleTimer += deltaTime;
        if (s_State.ActiveDeviceMode == InputDeviceMode::KeyboardMouse &&
            s_State.KeyboardActivityThisFrame &&
            s_State.MouseIdleTimer >= kMouseIdleToKeyboardOnlySec) {
            s_State.ActiveDeviceMode = InputDeviceMode::KeyboardOnly;
            ENGINE_CORE_DEBUG("Input: ActiveDeviceMode switched to KeyboardOnly after {:.2f}s mouse idle",
                              s_State.MouseIdleTimer);
        }
    }
    s_State.KeyboardActivityThisFrame = false;
}

void Input::ApplyKeyboardLayoutPreset(KeyboardLayoutPreset preset) {
    ENGINE_CORE_TRACE_FUNC();
    ENGINE_CORE_INFO("Input: Applying keyboard layout preset {}", static_cast<int>(preset));
    if (preset == KeyboardLayoutPreset::TwinStick) {
        BindAction("MoveUp",    { .PrimaryKey = SDL_SCANCODE_W });
        BindAction("MoveDown",  { .PrimaryKey = SDL_SCANCODE_S });
        BindAction("MoveLeft",  { .PrimaryKey = SDL_SCANCODE_A });
        BindAction("MoveRight", { .PrimaryKey = SDL_SCANCODE_D });
        BindAction("AimUp",     { .PrimaryKey = SDL_SCANCODE_UP });
        BindAction("AimDown",   { .PrimaryKey = SDL_SCANCODE_DOWN });
        BindAction("AimLeft",   { .PrimaryKey = SDL_SCANCODE_LEFT });
        BindAction("AimRight",  { .PrimaryKey = SDL_SCANCODE_RIGHT });
        BindAction("Attack",    { .PrimaryKey = SDL_SCANCODE_J, .SecondaryKey = SDL_SCANCODE_RETURN, .MouseButton = SDL_BUTTON_LEFT, .PadButton = SDL_GAMEPAD_BUTTON_WEST });
        BindAction("CastRune",  { .PrimaryKey = SDL_SCANCODE_K, .SecondaryKey = SDL_SCANCODE_Q, .MouseButton = SDL_BUTTON_RIGHT, .PadTriggerAxis = SDL_GAMEPAD_AXIS_LEFT_TRIGGER });
        BindAction("Interact",  { .PrimaryKey = SDL_SCANCODE_E, .PadButton = SDL_GAMEPAD_BUTTON_EAST });
        BindAction("StokeTorch",{ .PrimaryKey = SDL_SCANCODE_F, .PadButton = SDL_GAMEPAD_BUTTON_NORTH });
        BindAction("Dodge",     { .PrimaryKey = SDL_SCANCODE_SPACE, .SecondaryKey = SDL_SCANCODE_LSHIFT, .PadButton = SDL_GAMEPAD_BUTTON_SOUTH });
    } else {
        BindAction("MoveUp",    { .PrimaryKey = SDL_SCANCODE_W, .SecondaryKey = SDL_SCANCODE_UP });
        BindAction("MoveDown",  { .PrimaryKey = SDL_SCANCODE_S, .SecondaryKey = SDL_SCANCODE_DOWN });
        BindAction("MoveLeft",  { .PrimaryKey = SDL_SCANCODE_A, .SecondaryKey = SDL_SCANCODE_LEFT });
        BindAction("MoveRight", { .PrimaryKey = SDL_SCANCODE_D, .SecondaryKey = SDL_SCANCODE_RIGHT });
        BindAction("AimUp",     {});
        BindAction("AimDown",   {});
        BindAction("AimLeft",   {});
        BindAction("AimRight",  {});
        BindAction("Attack",    { .PrimaryKey = SDL_SCANCODE_J, .MouseButton = SDL_BUTTON_LEFT, .PadButton = SDL_GAMEPAD_BUTTON_WEST });
        BindAction("CastRune",  { .PrimaryKey = SDL_SCANCODE_K, .MouseButton = SDL_BUTTON_RIGHT, .PadTriggerAxis = SDL_GAMEPAD_AXIS_LEFT_TRIGGER });
        BindAction("Interact",  { .PrimaryKey = SDL_SCANCODE_L, .PadButton = SDL_GAMEPAD_BUTTON_EAST });
        BindAction("StokeTorch",{ .PrimaryKey = SDL_SCANCODE_O, .SecondaryKey = SDL_SCANCODE_F, .PadButton = SDL_GAMEPAD_BUTTON_NORTH });
        BindAction("Dodge",     { .PrimaryKey = SDL_SCANCODE_SPACE, .PadButton = SDL_GAMEPAD_BUTTON_SOUTH });
    }
}

bool Input::IsGamepadConnected() {
    return s_Gamepad != nullptr || s_State.GamepadConnectedForTesting;
}

bool Input::IsGamepadButtonPressed(SDL_GamepadButton button) {
    if (!IsGamepadConnected() || !IsValidGamepadButton(button)) {
        return false;
    }
    return s_State.CurrPadButtons[static_cast<size_t>(button)];
}

bool Input::IsGamepadButtonJustPressed(SDL_GamepadButton btn) {
    if (!IsGamepadConnected() || !IsValidGamepadButton(btn)) {
        return false;
    }
    const size_t idx = static_cast<size_t>(btn);
    return !s_State.PrevPadButtons[idx] && s_State.CurrPadButtons[idx];
}

bool Input::IsGamepadButtonJustReleased(SDL_GamepadButton btn) {
    if (!IsValidGamepadButton(btn)) {
        return false;
    }
    const size_t idx = static_cast<size_t>(btn);
    return s_State.PrevPadButtons[idx] && !s_State.CurrPadButtons[idx];
}

float Input::GetGamepadAxis(SDL_GamepadAxis axis) {
    if (!IsGamepadConnected() || !IsValidGamepadAxis(axis)) {
        return 0.0f;
    }
    const float value = s_State.CurrPadAxes[static_cast<size_t>(axis)];
    if (std::abs(value) < kLegacySingleAxisDeadzone) {
        return 0.0f;
    }
    return value;
}

void Input::BindAction(std::string_view actionName, const ActionBinding& binding) {
    ENGINE_CORE_TRACE_FUNC();
    s_State.Actions.BindAction(actionName, binding);
}

void Input::BindActionIfUnbound(std::string_view actionName, const ActionBinding& binding) {
    ENGINE_CORE_TRACE_FUNC();
    if (!s_State.Actions.GetBinding(actionName)) {
        s_State.Actions.BindAction(actionName, binding);
    }
}

void Input::SetGameplayInputBlocked(bool blocked) noexcept {
    if (s_State.GameplayInputBlocked != blocked) {
        ENGINE_CORE_DEBUG("Input: Gameplay input {}", blocked ? "blocked" : "unblocked");
    }
    s_State.GameplayInputBlocked = blocked;
}

bool Input::IsGameplayInputBlocked() noexcept {
    return s_State.GameplayInputBlocked;
}

void Input::ConsumeMouseButton(int button) noexcept {
    if (IsValidMouseButton(button)) {
        const size_t idx = static_cast<size_t>(button);
        if (!s_State.ConsumedMouseButtons[idx]) {
            ENGINE_CORE_TRACE("Input: Consumed mouse button {}", button);
            s_State.ConsumedMouseButtons[idx] = true;
        }
    } else {
        ENGINE_CORE_WARN("Input::ConsumeMouseButton ignored invalid mouse button {}", button);
    }
}

bool Input::IsMouseButtonConsumed(int button) noexcept {
    if (!IsValidMouseButton(button)) {
        return false;
    }
    return s_State.ConsumedMouseButtons[static_cast<size_t>(button)];
}

void Input::ConsumePendingActionTriggersThisFrame() noexcept {
    ENGINE_CORE_DEBUG("Input: Consumed all pending action triggers for current frame");
    s_State.PrevKeys = s_State.CurrKeys;
    s_State.PrevMouseButtons = s_State.CurrMouseButtons;
    s_State.PrevPadButtons = s_State.CurrPadButtons;
    s_State.PrevTriggerLatched = s_State.CurrTriggerLatched;
    s_State.LatchedKeysDown.fill(false);
    s_State.LatchedMouseButtonsDown.fill(false);
    s_State.LatchedPadButtonsDown.fill(false);
    s_State.ConsumedMouseButtons.fill(true);
}

void Input::UnbindAction(std::string_view actionName) {
    ENGINE_CORE_TRACE_FUNC();
    s_State.Actions.UnbindAction(actionName);
}

void Input::ClearActions() {
    ENGINE_CORE_TRACE_FUNC();
    s_State.Actions.Clear();
}

void Input::ResetDefaultBindings() {
    ENGINE_CORE_TRACE_FUNC();
    s_State.Actions.Clear();
    s_State.Actions.RegisterDefaults();
}

const ActionBinding* Input::GetActionBinding(std::string_view actionName) {
    return s_State.Actions.GetBinding(actionName);
}

bool Input::IsActionPressed(std::string_view actionName) {
    const ActionBinding* binding = s_State.Actions.GetBinding(actionName);
    return binding ? EvaluateBinding(*binding, false) : false;
}

bool Input::IsActionJustPressed(std::string_view actionName) {
    const ActionBinding* binding = s_State.Actions.GetBinding(actionName);
    return binding ? (!EvaluateBinding(*binding, true) && EvaluateBinding(*binding, false)) : false;
}

bool Input::IsActionJustReleased(std::string_view actionName) {
    const ActionBinding* binding = s_State.Actions.GetBinding(actionName);
    return binding ? (EvaluateBinding(*binding, true) && !EvaluateBinding(*binding, false)) : false;
}

glm::vec2 Input::ApplyRadialDeadzone(glm::vec2 rawStick,
                                     float innerDeadzone,
                                     float outerDeadzone,
                                     float responseExponent) noexcept {
    if (!std::isfinite(rawStick.x) || !std::isfinite(rawStick.y) ||
        !std::isfinite(innerDeadzone) || !std::isfinite(outerDeadzone) || !std::isfinite(responseExponent)) {
        ENGINE_CORE_WARN("Input::ApplyRadialDeadzone received non-finite parameters");
        return glm::vec2(0.0f);
    }
    if (innerDeadzone >= 1.0f) {
        return glm::vec2(0.0f);
    }

    const float d = std::max(0.0f, innerDeadzone);
    const float outer = std::clamp(outerDeadzone, d + 1e-4f, 1.0f);
    const float exp = std::max(0.1f, responseExponent);
    const float m = std::sqrt(rawStick.x * rawStick.x + rawStick.y * rawStick.y);
    if (m < d || m <= 1e-6f) {
        return glm::vec2(0.0f);
    }

    const float linear = std::clamp((m - d) / (outer - d), 0.0f, 1.0f);
    const float curved = std::pow(linear, exp);
    return (rawStick / m) * curved;
}

glm::vec2 Input::GetGamepadStick(bool rightStick,
                                 float innerDeadzone,
                                 float outerDeadzone,
                                 float responseExponent) noexcept {
    if (!IsGamepadConnected()) {
        return glm::vec2(0.0f);
    }
    const float rawX = s_State.CurrPadAxes[rightStick ? SDL_GAMEPAD_AXIS_RIGHTX : SDL_GAMEPAD_AXIS_LEFTX];
    const float rawY = -s_State.CurrPadAxes[rightStick ? SDL_GAMEPAD_AXIS_RIGHTY : SDL_GAMEPAD_AXIS_LEFTY];
    return ApplyRadialDeadzone({ rawX, rawY }, innerDeadzone, outerDeadzone, responseExponent);
}

static uint64_t MaxHeldActionKeySeq(std::string_view actionName, SDL_Scancode fallbackKey) noexcept {
    const ActionBinding* b = Input::GetActionBinding(actionName);
    uint64_t bestSeq = 0;
    if (b) {
        if (IsValidScancode(b->PrimaryKey) && Input::IsKeyPressed(b->PrimaryKey)) {
            bestSeq = std::max<uint64_t>(bestSeq, std::max<uint64_t>(1, s_State.KeyPressOrder[static_cast<size_t>(b->PrimaryKey)]));
        }
        if (IsValidScancode(b->SecondaryKey) && Input::IsKeyPressed(b->SecondaryKey)) {
            bestSeq = std::max<uint64_t>(bestSeq, std::max<uint64_t>(1, s_State.KeyPressOrder[static_cast<size_t>(b->SecondaryKey)]));
        }
        return bestSeq;
    }
    if (IsValidScancode(fallbackKey) && Input::IsKeyPressed(fallbackKey)) {
        return std::max<uint64_t>(1, s_State.KeyPressOrder[static_cast<size_t>(fallbackKey)]);
    }
    return 0;
}

static float ResolveSocdActionAxis(std::string_view negAction, SDL_Scancode negFallback,
                                   std::string_view posAction, SDL_Scancode posFallback) noexcept {
    const uint64_t negSeq = MaxHeldActionKeySeq(negAction, negFallback);
    const uint64_t posSeq = MaxHeldActionKeySeq(posAction, posFallback);
    if (negSeq > 0 && posSeq > 0) {
        return (posSeq >= negSeq) ? 1.0f : -1.0f;
    }
    if (posSeq > 0) return 1.0f;
    if (negSeq > 0) return -1.0f;
    return 0.0f;
}

glm::vec2 Input::GetMoveVector(float deadzone) {
    glm::vec2 keyMove(
        ResolveSocdActionAxis("MoveLeft", SDL_SCANCODE_A, "MoveRight", SDL_SCANCODE_D),
        ResolveSocdActionAxis("MoveDown", SDL_SCANCODE_S, "MoveUp", SDL_SCANCODE_W)
    );

    const float keyLenSq = keyMove.x * keyMove.x + keyMove.y * keyMove.y;
    if (keyLenSq > 1.0f) {
        keyMove /= std::sqrt(keyLenSq);
    }

    glm::vec2 stickMove(0.0f);
    if (IsGamepadConnected()) {
        const float rawX = s_State.CurrPadAxes[SDL_GAMEPAD_AXIS_LEFTX];
        const float rawY = -s_State.CurrPadAxes[SDL_GAMEPAD_AXIS_LEFTY];
        stickMove = ApplyRadialDeadzone({ rawX, rawY }, std::min(deadzone, 0.15f), 0.92f, 1.6f);
    }

    const float stickLenSq = stickMove.x * stickMove.x + stickMove.y * stickMove.y;
    return (stickLenSq >= keyLenSq) ? stickMove : keyMove;
}

void Input::SetViewportRect(const glm::vec2& topLeftPx, const glm::vec2& sizePx) noexcept {
    s_State.ViewportTopLeft = topLeftPx;
    s_State.ViewportSize = { std::max(0.0f, sizePx.x), std::max(0.0f, sizePx.y) };
}

glm::vec2 Input::GetViewportTopLeft() noexcept {
    return s_State.ViewportTopLeft;
}

glm::vec2 Input::GetViewportSize() noexcept {
    return s_State.ViewportSize;
}

bool Input::ScreenToViewportNDC(const glm::vec2& screenPx, glm::vec2& outNDC) noexcept {
    if (!std::isfinite(screenPx.x) || !std::isfinite(screenPx.y)) {
        ENGINE_CORE_WARN("Input::ScreenToViewportNDC received non-finite screen position");
        return false;
    }
    if (s_State.ViewportSize.x <= 0.0f || s_State.ViewportSize.y <= 0.0f) {
        return false;
    }

    const glm::vec2 rel = screenPx - s_State.ViewportTopLeft;
    outNDC.x = (rel.x / s_State.ViewportSize.x) * 2.0f - 1.0f;
    outNDC.y = 1.0f - (rel.y / s_State.ViewportSize.y) * 2.0f; // OpenGL bottom-up NDC [-1, 1]^2
    return true;
}

bool Input::GetMouseGroundHitXZ(const PerspectiveCamera& camera, float planeY, glm::vec2& outWorldXZ) {
    glm::vec2 ndc{ 0.0f };
    if (!ScreenToViewportNDC(s_State.MousePosition, ndc)) {
        return false;
    }

    glm::vec3 hitPoint{ 0.0f };
    if (!camera.RaycastGroundPlane(ndc, planeY, hitPoint)) {
        return false;
    }

    outWorldXZ = { hitPoint.x, hitPoint.z };
    return true;
}

glm::vec2 Input::ResolveAimDirectionXZ(const PerspectiveCamera& camera,
                                       const glm::vec2& characterWorldXZ,
                                       const glm::vec2& fallbackFacingXZ,
                                       float planeY) {
    const glm::vec2 safeFallback = NormalizeXZOrDefault(fallbackFacingXZ);

    if (s_State.ActiveDeviceMode == InputDeviceMode::Gamepad) {
        if (!IsGamepadConnected()) {
            return safeFallback;
        }

        const glm::vec2 rightStick = ApplyRadialDeadzone(
            { s_State.CurrPadAxes[SDL_GAMEPAD_AXIS_RIGHTX], -s_State.CurrPadAxes[SDL_GAMEPAD_AXIS_RIGHTY] },
            kAimStickDeadzone);
        if ((rightStick.x * rightStick.x + rightStick.y * rightStick.y) > 1e-6f) {
            const glm::vec2 rsAim = NormalizeXZOrDefault(ProjectStickToCameraXZ(camera, rightStick), safeFallback);
            s_State.LastRightStickAimXZ = rsAim;
            s_State.RightStickAimHoldTimer = kRightStickAimHoldSec;
            return rsAim;
        }

        if (s_State.RightStickAimHoldTimer > 0.0f &&
            (s_State.LastRightStickAimXZ.x * s_State.LastRightStickAimXZ.x +
             s_State.LastRightStickAimXZ.y * s_State.LastRightStickAimXZ.y) > 1e-6f) {
            return s_State.LastRightStickAimXZ;
        }

        const glm::vec2 leftStick = ApplyRadialDeadzone(
            { s_State.CurrPadAxes[SDL_GAMEPAD_AXIS_LEFTX], -s_State.CurrPadAxes[SDL_GAMEPAD_AXIS_LEFTY] },
            kAimStickDeadzone);
        if ((leftStick.x * leftStick.x + leftStick.y * leftStick.y) > 1e-6f) {
            return NormalizeXZOrDefault(ProjectStickToCameraXZ(camera, leftStick), safeFallback);
        }

        return safeFallback;
    }

    if (s_State.ActiveDeviceMode == InputDeviceMode::KeyboardOnly) {
        const glm::vec2 aimKeys(
            ResolveSocdActionAxis("AimLeft", SDL_SCANCODE_LEFT, "AimRight", SDL_SCANCODE_RIGHT),
            ResolveSocdActionAxis("AimDown", SDL_SCANCODE_DOWN, "AimUp", SDL_SCANCODE_UP)
        );
        if ((aimKeys.x * aimKeys.x + aimKeys.y * aimKeys.y) > 1e-6f) {
            return NormalizeXZOrDefault(ProjectStickToCameraXZ(camera, aimKeys), safeFallback);
        }
        return safeFallback;
    }

    glm::vec2 hitXZ{ 0.0f };
    if (!GetMouseGroundHitXZ(camera, planeY, hitXZ) ||
        !std::isfinite(characterWorldXZ.x) || !std::isfinite(characterWorldXZ.y)) {
        return safeFallback;
    }

    const glm::vec2 delta = hitXZ - characterWorldXZ;
    if ((delta.x * delta.x + delta.y * delta.y) < (kCursorFootDeadzone * kCursorFootDeadzone)) {
        return safeFallback;
    }

    return NormalizeXZOrDefault(delta, safeFallback);
}

void Input::TriggerGamepadRumble(float lowFreq01, float highFreq01, uint32_t durationMs) {
    ENGINE_CORE_TRACE_FUNC();
    if (!IsGamepadConnected()) {
        ENGINE_CORE_TRACE("Input::TriggerGamepadRumble ignored: no gamepad connected");
        return;
    }

    const float clampedLow = std::isfinite(lowFreq01) ? std::clamp(lowFreq01, 0.0f, 1.0f) : 0.0f;
    const float clampedHigh = std::isfinite(highFreq01) ? std::clamp(highFreq01, 0.0f, 1.0f) : 0.0f;

    s_State.LastRumbleLow01 = clampedLow;
    s_State.LastRumbleHigh01 = clampedHigh;
    s_State.LastRumbleDurationMs = durationMs;
    ++s_State.RumbleCallCount;
    ENGINE_CORE_DEBUG("Input: Triggering gamepad rumble (low={:.2f}, high={:.2f}, durationMs={})",
                      clampedLow, clampedHigh, durationMs);

    if (s_Gamepad) {
        const Uint16 lowU16 = static_cast<Uint16>(std::lround(clampedLow * 65535.0f));
        const Uint16 highU16 = static_cast<Uint16>(std::lround(clampedHigh * 65535.0f));
        if (!SDL_RumbleGamepad(s_Gamepad, lowU16, highU16, durationMs)) {
            ENGINE_CORE_TRACE("Input::TriggerGamepadRumble ignored or unsupported: {}", SDL_GetError());
        }
    }
}

std::string Input::SerializeBindingsToString() {
    ENGINE_CORE_TRACE_FUNC();
    return s_State.Actions.SerializeToString();
}

bool Input::DeserializeBindingsFromString(std::string_view jsonStr) {
    ENGINE_CORE_TRACE_FUNC();
    return s_State.Actions.DeserializeFromString(jsonStr);
}

bool Input::SaveBindingsToFile(const std::string& filepath) {
    ENGINE_CORE_TRACE_FUNC();
    return s_State.Actions.SaveToFile(filepath);
}

bool Input::LoadBindingsFromFile(const std::string& filepath) {
    ENGINE_CORE_TRACE_FUNC();
    return s_State.Actions.LoadFromFile(filepath);
}

void Input::SetKeyStateForTesting(SDL_Scancode key, bool down) {
    if (!IsValidScancode(key)) {
        return;
    }
    const size_t idx = static_cast<size_t>(key);
    const bool wasDown = s_State.CurrKeys[idx];
    s_State.CurrKeys[idx] = down;
    if (down) {
        s_State.KeyboardActivityThisFrame = true;
        if (s_State.SchemePreference == ControlSchemePreference::Auto &&
            s_State.ActiveDeviceMode == InputDeviceMode::Gamepad) {
            s_State.ActiveDeviceMode = (s_State.MouseIdleTimer >= kMouseIdleToKeyboardOnlySec)
                ? InputDeviceMode::KeyboardOnly
                : InputDeviceMode::KeyboardMouse;
        }
        if (!wasDown) {
            s_State.KeyPressOrder[idx] = s_State.NextKeyPressSeq++;
        }
    } else {
        s_State.KeyPressOrder[idx] = 0;
    }
}

void Input::SetMouseButtonStateForTesting(int button, bool down) {
    if (!IsValidMouseButton(button)) {
        return;
    }
    s_State.CurrMouseButtons[static_cast<size_t>(button)] = down;
    if (down) {
        s_State.ActiveDeviceMode = InputDeviceMode::KeyboardMouse;
    }
}

void Input::SetMousePositionForTesting(const glm::vec2& position) {
    s_State.MousePosition = position;
}

void Input::SetGamepadConnectedForTesting(bool connected) {
    s_State.GamepadConnectedForTesting = connected;
    if (connected) {
        s_State.ActiveDeviceMode = InputDeviceMode::Gamepad;
    } else if (!s_Gamepad) {
        s_State.CurrPadButtons.fill(false);
        s_State.CurrPadAxes.fill(0.0f);
        s_State.LatchedPadButtonsDown.fill(false);
        s_State.ActiveDeviceMode = InputDeviceMode::KeyboardMouse;
    }
}

void Input::SetGamepadButtonStateForTesting(SDL_GamepadButton btn, bool down) {
    if (!IsValidGamepadButton(btn)) {
        return;
    }
    s_State.CurrPadButtons[static_cast<size_t>(btn)] = down;
    if (down) {
        s_State.ActiveDeviceMode = InputDeviceMode::Gamepad;
    }
}

void Input::SetGamepadAxisStateForTesting(SDL_GamepadAxis axis, float normalizedValue) {
    if (!IsValidGamepadAxis(axis)) {
        return;
    }
    const float clamped = std::clamp(normalizedValue, -1.0f, 1.0f);
    s_State.CurrPadAxes[static_cast<size_t>(axis)] = clamped;
    if (clamped > kTriggerPressThreshold) {
        s_State.CurrTriggerLatched[static_cast<size_t>(axis)] = true;
    } else if (clamped < kTriggerReleaseThreshold) {
        s_State.CurrTriggerLatched[static_cast<size_t>(axis)] = false;
    }
    OnGamepadAxisEvent(axis, clamped);
}

void Input::SetActiveDeviceModeForTesting(InputDeviceMode mode) {
    s_State.ActiveDeviceMode = mode;
}

void Input::GetLastRumbleForTesting(float& outLowFreq01,
                                    float& outHighFreq01,
                                    uint32_t& outDurationMs,
                                    uint32_t& outCallCount) noexcept {
    outLowFreq01 = s_State.LastRumbleLow01;
    outHighFreq01 = s_State.LastRumbleHigh01;
    outDurationMs = s_State.LastRumbleDurationMs;
    outCallCount = s_State.RumbleCallCount;
}

} // namespace Engine