#include "Engine/UI/Widgets/UIButtonComponent.h"
#include "Engine/UI/Widgets/UIPanel.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Core/Input/Input.h"
#include "Engine/Core/Time.h"
#include "Engine/Utils/Logger.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Engine {

namespace {

constexpr float kStickNavInnerDeadzone = 0.40f;
constexpr float kStickInitialRepeatDelaySec = 0.22f;
constexpr float kStickRepeatIntervalSec = 0.14f;

} // namespace

UIButtonComponent::~UIButtonComponent() {
    ClearFocusIfSelf();
}

void UIButtonComponent::ClearFocusIfSelf() noexcept {
    if (s_FocusedButton == this) {
        ENGINE_CORE_DEBUG("UIButtonComponent: Clearing focus from button '{}'",
                          GetGameObject() ? GetGameObject()->GetName().c_str() : "<unowned>");
        s_FocusedButton = nullptr;
        m_IsFocused = false;
    }
    if (s_TopmostHoveredButton == this) {
        s_TopmostHoveredButton = nullptr;
    }
}

bool UIButtonComponent::CanInteract() const noexcept {
    if (!Interactable || !IsEnabled()) return false;
    const auto* go = GetGameObject();
    return go && go->IsActiveInHierarchy() && !go->IsPendingDestroy();
}

void UIButtonComponent::SetNeighbors(uint64_t up, uint64_t down, uint64_t left, uint64_t right) noexcept {
    UpNeighborUUID = up;
    DownNeighborUUID = down;
    LeftNeighborUUID = left;
    RightNeighborUUID = right;
}

ButtonState UIButtonComponent::GetState() const noexcept {
    return m_State;
}

void UIButtonComponent::SetState(ButtonState state) noexcept {
    if (m_State != state) {
        ENGINE_CORE_TRACE("UIButtonComponent '{}': State {} -> {}",
                          GetGameObject() ? GetGameObject()->GetName() : "<unowned>",
                          static_cast<int>(m_State), static_cast<int>(state));
        m_State = state;
    }
    UpdateVisualTint();
}

bool UIButtonComponent::IsFocused() const noexcept {
    return m_IsFocused;
}

void UIButtonComponent::SetFocused(bool focused) noexcept {
    if (m_IsFocused != focused) {
        m_IsFocused = focused;
        UpdateVisualTint();
    }
}

UIButtonComponent* UIButtonComponent::GetFocusedButton() noexcept {
    return s_FocusedButton;
}

void UIButtonComponent::SetSoundHooks(SoundHooks hooks) {
    ENGINE_CORE_TRACE_FUNC();
    s_SoundHooks = std::move(hooks);
    ENGINE_CORE_DEBUG("UIButtonComponent::SetSoundHooks: focus={}, confirm={}, blocked={}",
                      static_cast<bool>(s_SoundHooks.OnFocusChanged),
                      static_cast<bool>(s_SoundHooks.OnConfirm),
                      static_cast<bool>(s_SoundHooks.OnBlocked));
}

void UIButtonComponent::SetFocusedButton(UIButtonComponent* button) noexcept {
    ENGINE_CORE_TRACE_FUNC();
    if (button && !button->CanInteract()) {
        ENGINE_CORE_WARN("UIButtonComponent::SetFocusedButton ignored non-interactable button '{}'",
                         button->GetGameObject() ? button->GetGameObject()->GetName() : "<unowned>");
        return;
    }
    if (s_FocusedButton == button) return;
    UIButtonComponent* previousFocus = s_FocusedButton;
    if (s_FocusedButton) {
        s_FocusedButton->SetFocused(false);
    }
    s_FocusedButton = button;
    if (s_FocusedButton) {
        s_FocusedButton->SetFocused(true);
        if (previousFocus != nullptr && previousFocus != button && s_SoundHooks.OnFocusChanged) {
            s_SoundHooks.OnFocusChanged();
        }
    }
    ENGINE_CORE_DEBUG("UIButtonComponent::SetFocusedButton: '{}' -> '{}'",
                      (previousFocus && previousFocus->GetGameObject()) ? previousFocus->GetGameObject()->GetName().c_str() : "<none>",
                      (s_FocusedButton && s_FocusedButton->GetGameObject()) ? s_FocusedButton->GetGameObject()->GetName().c_str() : "<none>");
}

void UIButtonComponent::ClearFocus() noexcept {
    ENGINE_CORE_TRACE_FUNC();
    if (s_FocusedButton) {
        ENGINE_CORE_DEBUG("UIButtonComponent::ClearFocus: Cleared focus from '{}'",
                          s_FocusedButton->GetGameObject() ? s_FocusedButton->GetGameObject()->GetName() : "<unowned>");
        s_FocusedButton->SetFocused(false);
        s_FocusedButton = nullptr;
    }
    s_LastStickDir = -1;
    s_StickRepeatTimer = 0.0f;
    s_PendingStickStepDir = -1;
}

bool UIButtonComponent::EnsureDefaultFocus(const Scene& scene, UIButtonComponent* preferred) {
    ENGINE_CORE_TRACE_FUNC();
    if (preferred && preferred->CanInteract()) {
        SetFocusedButton(preferred);
        ENGINE_CORE_DEBUG("UIButtonComponent::EnsureDefaultFocus: Focused preferred button '{}'",
                          preferred->GetGameObject() ? preferred->GetGameObject()->GetName() : "<unowned>");
        return true;
    }
    for (const auto& go : scene.GetGameObjects()) {
        if (!go || go->IsPendingDestroy() || !go->IsActiveInHierarchy()) {
            continue;
        }
        if (auto* btn = go->GetComponent<UIButtonComponent>(); btn && btn->CanInteract()) {
            SetFocusedButton(btn);
            ENGINE_CORE_DEBUG("UIButtonComponent::EnsureDefaultFocus: Focused fallback button '{}'", go->GetName());
            return true;
        }
    }
    ENGINE_CORE_WARN("UIButtonComponent::EnsureDefaultFocus: No interactable button found in scene");
    return false;
}

bool UIButtonComponent::EnsureDefaultFocusInNonPointerMode(const Scene& scene, UIButtonComponent* preferred) {
    ENGINE_CORE_TRACE_FUNC();
    if (Input::GetActiveDeviceMode() == InputDeviceMode::KeyboardMouse) {
        return false;
    }
    return EnsureDefaultFocus(scene, preferred);
}

void UIButtonComponent::ResetNavigationStateForTesting() noexcept {
    ENGINE_CORE_TRACE_FUNC();
    s_LastFocusStepFrame = std::numeric_limits<uint64_t>::max();
    s_LastSubmitFrame = std::numeric_limits<uint64_t>::max();
    s_LastStickEvalFrame = std::numeric_limits<uint64_t>::max();
    s_LastStickDir = -1;
    s_StickRepeatTimer = 0.0f;
    s_PendingStickStepDir = -1;
}

void UIButtonComponent::Click() {
    ENGINE_CORE_TRACE_FUNC();
    if (!CanInteract()) {
        ENGINE_CORE_WARN("UIButtonComponent::Click blocked on non-interactable button '{}'",
                         GetGameObject() ? GetGameObject()->GetName() : "<unowned>");
        if (s_SoundHooks.OnBlocked) {
            s_SoundHooks.OnBlocked();
        }
        return;
    }
    ENGINE_CORE_DEBUG("UIButtonComponent::Click triggered on '{}' (hasCallback={})",
                      GetGameObject() ? GetGameObject()->GetName() : "<unowned>",
                      static_cast<bool>(OnClick));
    if (s_SoundHooks.OnConfirm) {
        s_SoundHooks.OnConfirm();
    }
    if (OnClick) {
        OnClick();
    }
}

bool UIButtonComponent::SubmitActiveFocus() {
    ENGINE_CORE_TRACE_FUNC();
    const uint64_t currentFrame = Time::GetFrameCount();
    if (s_FocusedButton && s_FocusedButton->CanInteract() && s_LastSubmitFrame != currentFrame) {
        s_LastSubmitFrame = currentFrame;
        ENGINE_CORE_DEBUG("UIButtonComponent::SubmitActiveFocus submitting '{}'",
                          s_FocusedButton->GetGameObject() ? s_FocusedButton->GetGameObject()->GetName() : "<unowned>");
        s_FocusedButton->Click();
        return true;
    }
    ENGINE_CORE_TRACE("UIButtonComponent::SubmitActiveFocus ignored (hasFocus={}, frame={})",
                      static_cast<bool>(s_FocusedButton), currentFrame);
    return false;
}

bool UIButtonComponent::NavigateFocus(UIFocusDirection direction, const Scene& scene) {
    ENGINE_CORE_TRACE_FUNC();
    if (!s_FocusedButton) {
        for (const auto& go : scene.GetGameObjects()) {
            if (!go || !go->IsActiveInHierarchy()) continue;
            if (auto* btn = go->GetComponent<UIButtonComponent>()) {
                if (btn->CanInteract()) {
                    SetFocusedButton(btn);
                    ENGINE_CORE_DEBUG("UIButtonComponent::NavigateFocus: Acquired initial focus on '{}'", go->GetName());
                    return true;
                }
            }
        }
        ENGINE_CORE_TRACE("UIButtonComponent::NavigateFocus: No interactable button available to focus");
        return false;
    }

    uint64_t targetUUID = 0;
    switch (direction) {
        case UIFocusDirection::Up:    targetUUID = s_FocusedButton->UpNeighborUUID; break;
        case UIFocusDirection::Down:  targetUUID = s_FocusedButton->DownNeighborUUID; break;
        case UIFocusDirection::Left:  targetUUID = s_FocusedButton->LeftNeighborUUID; break;
        case UIFocusDirection::Right: targetUUID = s_FocusedButton->RightNeighborUUID; break;
    }

    if (targetUUID == 0) {
        ENGINE_CORE_TRACE("UIButtonComponent::NavigateFocus: No neighbor configured for dir={}",
                          static_cast<int>(direction));
        return false;
    }

    GameObject* targetObj = scene.FindGameObjectByUUID(targetUUID);
    if (!targetObj || !targetObj->IsActiveInHierarchy()) {
        ENGINE_CORE_TRACE("UIButtonComponent::NavigateFocus: Neighbor UUID {} missing or inactive", targetUUID);
        return false;
    }

    auto* targetBtn = targetObj->GetComponent<UIButtonComponent>();
    if (!targetBtn || !targetBtn->CanInteract()) {
        ENGINE_CORE_TRACE("UIButtonComponent::NavigateFocus: Neighbor '{}' not interactable", targetObj->GetName());
        return false;
    }

    SetFocusedButton(targetBtn);
    ENGINE_CORE_DEBUG("UIButtonComponent::NavigateFocus: Moved focus (dir={}) -> '{}'",
                      static_cast<int>(direction), targetObj->GetName());
    return true;
}

bool UIButtonComponent::ContainsScreenPoint(const glm::vec2& screenPt, uint32_t viewportW, uint32_t viewportH) const {
    auto* go = GetGameObject();
    if (!go) return false;
    glm::vec2 pos{ 0.0f }, sz{ 0.0f };
    if (auto* panel = go->GetComponent<UIPanel>()) {
        if (panel->useRectTransform) {
            UICanvas::ResolveScreenRect(panel->rectTransform, viewportW, viewportH, pos, sz);
        } else {
            pos = panel->position;
            sz = panel->size;
        }
    } else {
        return false;
    }
    return screenPt.x >= pos.x && screenPt.x <= (pos.x + sz.x) &&
           screenPt.y >= pos.y && screenPt.y <= (pos.y + sz.y);
}

void UIButtonComponent::UpdateVisualTint() {
    auto* go = GetGameObject();
    if (!AutoTintPanel || !go) return;
    if (auto* panel = go->GetComponent<UIPanel>()) {
        if (!Interactable) {
            panel->color = DisabledTint;
        } else if (m_State == ButtonState::Pressed) {
            panel->color = PressedTint;
        } else if (m_IsFocused) {
            panel->color = FocusedTint;
        } else if (m_State == ButtonState::Hovered) {
            panel->color = HoverTint;
        } else {
            panel->color = NormalTint;
        }
    }
}

UIButtonComponent* UIButtonComponent::ResolveTopmostHoveredButton(
    const Scene& scene, const glm::vec2& mousePos, uint32_t vpW, uint32_t vpH) {
    const uint64_t currentFrame = Time::GetFrameCount();
    if (s_TopmostEvalFrame == currentFrame &&
        s_TopmostEvalScene == &scene &&
        s_TopmostEvalVpW == vpW &&
        s_TopmostEvalVpH == vpH &&
        s_TopmostEvalMousePos == mousePos) {
        return s_TopmostHoveredButton;
    }

    s_TopmostEvalFrame = currentFrame;
    s_TopmostEvalScene = &scene;
    s_TopmostEvalMousePos = mousePos;
    s_TopmostEvalVpW = vpW;
    s_TopmostEvalVpH = vpH;
    s_TopmostHoveredButton = nullptr;

    int32_t bestZOrder = std::numeric_limits<int32_t>::min();
    for (const auto& go : scene.GetGameObjects()) {
        if (!go || go->IsPendingDestroy() || !go->IsActiveInHierarchy()) continue;
        auto* btn = go->GetComponent<UIButtonComponent>();
        if (!btn || !btn->CanInteract()) continue;
        if (!btn->ContainsScreenPoint(mousePos, vpW, vpH)) continue;

        int32_t zOrder = 0;
        if (const auto* panel = go->GetComponent<UIPanel>()) {
            zOrder = panel->rectTransform.ZOrder;
        }
        // >= tie-breaks in favor of later draw order (on top)
        if (!s_TopmostHoveredButton || zOrder >= bestZOrder) {
            bestZOrder = zOrder;
            s_TopmostHoveredButton = btn;
        }
    }
    return s_TopmostHoveredButton;
}

void UIButtonComponent::Update(float deltaTime) {
    if (!CanInteract()) {
        ClearFocusIfSelf();
        SetState(ButtonState::Disabled);
        return;
    }

    auto* go = GetGameObject();
    const uint64_t currentFrame = Time::GetFrameCount();

    // Update Left Stick cardinal debounce once per frame (uses unscaled time so paused menus repeat cleanly)
    if (s_LastStickEvalFrame != currentFrame) {
        s_LastStickEvalFrame = currentFrame;
        s_PendingStickStepDir = -1;

        const glm::vec2 stick = Input::GetGamepadStick(false, kStickNavInnerDeadzone, 0.92f, 1.0f);
        int stickDir = -1;
        if (stick.x != 0.0f || stick.y != 0.0f) {
            if (std::abs(stick.y) >= std::abs(stick.x)) {
                stickDir = (stick.y > 0.0f) ? static_cast<int>(UIFocusDirection::Up)
                                            : static_cast<int>(UIFocusDirection::Down);
            } else {
                stickDir = (stick.x > 0.0f) ? static_cast<int>(UIFocusDirection::Right)
                                            : static_cast<int>(UIFocusDirection::Left);
            }
        }

        if (stickDir < 0) {
            s_LastStickDir = -1;
            s_StickRepeatTimer = 0.0f;
        } else if (stickDir != s_LastStickDir) {
            s_LastStickDir = stickDir;
            s_StickRepeatTimer = kStickInitialRepeatDelaySec;
            s_PendingStickStepDir = stickDir;
        } else {
            const float dt = (Time::GetUnscaledDeltaTime() > 0.0f)
                ? Time::GetUnscaledDeltaTime()
                : std::max(0.0f, deltaTime);
            s_StickRepeatTimer -= dt;
            if (s_StickRepeatTimer <= 0.0f) {
                s_PendingStickStepDir = stickDir;
                s_StickRepeatTimer = kStickRepeatIntervalSec;
            }
        }
    }

    // Directional navigation processing (at most one focus step per frame to prevent cascading)
    const bool isActiveHandler = (s_FocusedButton == this) || (s_FocusedButton == nullptr);
    if (isActiveHandler && s_LastFocusStepFrame != currentFrame && go && go->GetScene()) {
        const Scene& scene = *go->GetScene();
        bool navigated = false;
        if (Input::IsKeyJustPressed(SDL_SCANCODE_W) || Input::IsKeyJustPressed(SDL_SCANCODE_UP) ||
            Input::IsGamepadButtonJustPressed(SDL_GAMEPAD_BUTTON_DPAD_UP) ||
            s_PendingStickStepDir == static_cast<int>(UIFocusDirection::Up)) {
            s_PendingStickStepDir = -1;
            navigated = NavigateFocus(UIFocusDirection::Up, scene);
        } else if (Input::IsKeyJustPressed(SDL_SCANCODE_S) || Input::IsKeyJustPressed(SDL_SCANCODE_DOWN) ||
                   Input::IsGamepadButtonJustPressed(SDL_GAMEPAD_BUTTON_DPAD_DOWN) ||
                   s_PendingStickStepDir == static_cast<int>(UIFocusDirection::Down)) {
            s_PendingStickStepDir = -1;
            navigated = NavigateFocus(UIFocusDirection::Down, scene);
        } else if (Input::IsKeyJustPressed(SDL_SCANCODE_A) || Input::IsKeyJustPressed(SDL_SCANCODE_LEFT) ||
                   Input::IsGamepadButtonJustPressed(SDL_GAMEPAD_BUTTON_DPAD_LEFT) ||
                   s_PendingStickStepDir == static_cast<int>(UIFocusDirection::Left)) {
            s_PendingStickStepDir = -1;
            navigated = NavigateFocus(UIFocusDirection::Left, scene);
        } else if (Input::IsKeyJustPressed(SDL_SCANCODE_D) || Input::IsKeyJustPressed(SDL_SCANCODE_RIGHT) ||
                   Input::IsGamepadButtonJustPressed(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) ||
                   s_PendingStickStepDir == static_cast<int>(UIFocusDirection::Right)) {
            s_PendingStickStepDir = -1;
            navigated = NavigateFocus(UIFocusDirection::Right, scene);
        }

        if (navigated) {
            s_LastFocusStepFrame = currentFrame;
        } else if (s_FocusedButton == this && s_LastSubmitFrame != currentFrame &&
                   (Input::IsKeyJustPressed(SDL_SCANCODE_RETURN) || Input::IsKeyJustPressed(SDL_SCANCODE_SPACE) ||
                    Input::IsGamepadButtonJustPressed(SDL_GAMEPAD_BUTTON_SOUTH))) {
            s_LastSubmitFrame = currentFrame;
            Click();
        }
    }

    // Mouse point testing & interaction (arbitrated by ZOrder so occluded buttons do not fire)
    glm::vec2 mousePos = Input::GetMousePosition() - Input::GetViewportTopLeft();
    glm::vec2 vpSize = Input::GetViewportSize();
    if (vpSize.x <= 0.0f) vpSize.x = 1920.0f;
    if (vpSize.y <= 0.0f) vpSize.y = 1080.0f;
    mousePos.y = vpSize.y - mousePos.y; // Convert top-left mouse to bottom-up screen coordinates

    const uint32_t vpW = static_cast<uint32_t>(vpSize.x);
    const uint32_t vpH = static_cast<uint32_t>(vpSize.y);
    const bool inside = (go && go->GetScene())
        ? (ResolveTopmostHoveredButton(*go->GetScene(), mousePos, vpW, vpH) == this)
        : ContainsScreenPoint(mousePos, vpW, vpH);
    if (inside) {
        if (Input::IsMouseButtonJustPressed(SDL_BUTTON_LEFT)) {
            Input::ConsumeMouseButton(SDL_BUTTON_LEFT);
            SetFocusedButton(this);
            SetState(ButtonState::Pressed);
        } else if (Input::IsMouseButtonJustReleased(SDL_BUTTON_LEFT)) {
            if (m_State == ButtonState::Pressed) {
                Click();
            }
            SetState(ButtonState::Hovered);
        } else if (m_State != ButtonState::Pressed) {
            SetState(ButtonState::Hovered);
        }
    } else {
        if (m_State == ButtonState::Pressed && Input::IsMouseButtonJustReleased(SDL_BUTTON_LEFT)) {
            SetState(ButtonState::Normal);
        } else if (m_State == ButtonState::Hovered) {
            SetState(ButtonState::Normal);
        }
    }

    UpdateVisualTint();
}

void UIButtonComponent::OnDisable() {
    ENGINE_CORE_TRACE_FUNC();
    ClearFocusIfSelf();
}

void UIButtonComponent::OnPoolRelease() {
    ENGINE_CORE_TRACE_FUNC();
    ClearFocusIfSelf();
    m_State = ButtonState::Normal;
}

void UIButtonComponent::OnDestroy() {
    ENGINE_CORE_TRACE_FUNC();
    ClearFocusIfSelf();
}

} // namespace Engine
