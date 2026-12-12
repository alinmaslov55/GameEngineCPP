#include "Scripts/UI/Overlays/MenuOverlayStack.h"
#include "Scripts/UI/Overlays/SimulationPauseStack.h"
#include "Scripts/Utils/AudioCueHelper.h"

#include <Engine/Core/Input/Input.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneManager.h>
#include <Engine/UI/Widgets/UIButtonComponent.h>

#include <algorithm>
#include <unordered_set>

namespace Sandbox::UI {

namespace {

std::vector<MenuOverlayStack*>& ActiveOverlayStacks() {
    static std::vector<MenuOverlayStack*> stacks;
    return stacks;
}

bool& UnloadHookRegisteredFlag() noexcept {
    static bool registered = false;
    return registered;
}

} // namespace

void MenuOverlayStack::EnsureUnloadHookRegistered() {
    if (UnloadHookRegisteredFlag()) {
        return;
    }
    UnloadHookRegisteredFlag() = true;
    Engine::SceneManager::RegisterSceneUnloadHook([](Engine::Scene* unloadedScene) {
        MenuOverlayStack::ClearAllForScene(unloadedScene);
    });
}

MenuOverlayStack::MenuOverlayStack() {
    EnsureUnloadHookRegistered();
    ActiveOverlayStacks().push_back(this);
}

MenuOverlayStack::~MenuOverlayStack() {
    auto& stacks = ActiveOverlayStacks();
    stacks.erase(std::remove(stacks.begin(), stacks.end(), this), stacks.end());
}

void MenuOverlayStack::ClearAllForScene(Engine::Scene* unloadedScene) {
    const auto snapshot = ActiveOverlayStacks();
    for (MenuOverlayStack* stack : snapshot) {
        if (!stack) {
            continue;
        }
        if (unloadedScene == nullptr || stack->m_BoundScene == unloadedScene) {
            stack->Clear(stack->m_BoundScene ? stack->m_BoundScene : unloadedScene);
        }
    }
    SimulationPauseStack::Reset();
}

bool MenuOverlayStack::Push(IUIOverlay* overlay, Engine::Scene& scene, bool cancellable) {
    if (!overlay || Contains(overlay)) {
        return false;
    }
    EnsureUnloadHookRegistered();
    m_BoundScene = &scene;

    Entry entry;
    entry.Overlay = overlay;
    entry.Cancellable = cancellable && overlay->IsCancellable();

    if (auto* focused = Engine::UIButtonComponent::GetFocusedButton();
        focused && focused->GetGameObject()) {
        entry.PreviousFocusedUUID = focused->GetGameObject()->GetUUID();
    }

    std::unordered_set<uint64_t> disabledSet;
    const auto& gameObjects = scene.GetGameObjects();
    disabledSet.reserve(gameObjects.size());
    for (const auto& go : gameObjects) {
        if (!go || go->IsPendingDestroy() || !go->IsActiveInHierarchy()) {
            continue;
        }
        if (auto* btn = go->GetComponent<Engine::UIButtonComponent>(); btn && btn->Interactable) {
            const uint64_t uuid = go->GetUUID();
            entry.DisabledButtonUUIDs.push_back(uuid);
            disabledSet.insert(uuid);
            btn->Interactable = false;
            btn->SetState(Engine::ButtonState::Disabled);
        }
    }

    Engine::UIButtonComponent::ClearFocus();
    overlay->Open(scene);
    m_Stack.push_back(std::move(entry));

    Engine::UIButtonComponent* initialFocusBtn = nullptr;
    if (auto* preferredGo = overlay->GetInitialFocusButton(scene);
        preferredGo && !preferredGo->IsPendingDestroy()) {
        if (auto* preferredBtn = preferredGo->GetComponent<Engine::UIButtonComponent>();
            preferredBtn && preferredBtn->CanInteract()) {
            initialFocusBtn = preferredBtn;
        }
    }

    if (!initialFocusBtn) {
        for (const auto& go : scene.GetGameObjects()) {
            if (!go || go->IsPendingDestroy() || !go->IsActiveInHierarchy()) {
                continue;
            }
            if (disabledSet.find(go->GetUUID()) != disabledSet.end()) {
                continue;
            }
            if (auto* btn = go->GetComponent<Engine::UIButtonComponent>(); btn && btn->CanInteract()) {
                initialFocusBtn = btn;
                break;
            }
        }
    }

    if (initialFocusBtn) {
        Engine::UIButtonComponent::SetFocusedButton(initialFocusBtn);
    }

    return true;
}

bool MenuOverlayStack::Pop(Engine::Scene& scene) {
    if (m_Stack.empty()) {
        return false;
    }

    Entry top = std::move(m_Stack.back());
    m_Stack.pop_back();

    Engine::UIButtonComponent::ClearFocus();
    if (top.Overlay) {
        top.Overlay->Close(&scene);
    }

    for (const uint64_t uuid : top.DisabledButtonUUIDs) {
        if (auto* go = scene.FindGameObjectByUUID(uuid)) {
            if (!go->IsPendingDestroy()) {
                if (auto* btn = go->GetComponent<Engine::UIButtonComponent>()) {
                    btn->Interactable = true;
                    btn->SetState(Engine::ButtonState::Normal);
                }
            }
        }
    }

    if (!m_Stack.empty() && m_Stack.back().Overlay) {
        m_Stack.back().Overlay->OnResume(scene);
    }

    Engine::UIButtonComponent* restoredFocus = nullptr;
    if (top.PreviousFocusedUUID != 0) {
        if (auto* prevGo = scene.FindGameObjectByUUID(top.PreviousFocusedUUID);
            prevGo && !prevGo->IsPendingDestroy()) {
            if (auto* prevBtn = prevGo->GetComponent<Engine::UIButtonComponent>();
                prevBtn && prevBtn->CanInteract()) {
                restoredFocus = prevBtn;
            }
        }
    }

    if (!restoredFocus && !m_Stack.empty() && m_Stack.back().Overlay) {
        if (auto* fallbackGo = m_Stack.back().Overlay->GetInitialFocusButton(scene);
            fallbackGo && !fallbackGo->IsPendingDestroy()) {
            if (auto* fallbackBtn = fallbackGo->GetComponent<Engine::UIButtonComponent>();
                fallbackBtn && fallbackBtn->CanInteract()) {
                restoredFocus = fallbackBtn;
            }
        }
    }

    if (restoredFocus) {
        Engine::UIButtonComponent::SetFocusedButton(restoredFocus);
    }

    return true;
}

bool MenuOverlayStack::HandleCancel(Engine::Scene& scene) {
    if (m_Stack.empty()) {
        return false;
    }
    const Entry& top = m_Stack.back();
    if (!top.Cancellable || (top.Overlay && !top.Overlay->IsCancellable())) {
        PlayUICue(UIFoleyCue::Blocked);
        return false;
    }
    const bool popped = Pop(scene);
    if (popped) {
        PlayUICue(UIFoleyCue::Cancel);
    }
    return popped;
}

bool MenuOverlayStack::Update(Engine::Scene& scene) {
    if (Engine::Input::IsActionJustPressed("UICancel")) {
        return HandleCancel(scene);
    }
    return false;
}

void MenuOverlayStack::Clear(Engine::Scene* scene) {
    Engine::UIButtonComponent::ClearFocus();
    while (!m_Stack.empty()) {
        Entry entry = std::move(m_Stack.back());
        m_Stack.pop_back();
        if (entry.Overlay) {
            entry.Overlay->Close(scene);
        }
        if (scene) {
            for (const uint64_t uuid : entry.DisabledButtonUUIDs) {
                if (auto* go = scene->FindGameObjectByUUID(uuid)) {
                    if (!go->IsPendingDestroy()) {
                        if (auto* btn = go->GetComponent<Engine::UIButtonComponent>()) {
                            btn->Interactable = true;
                            btn->SetState(Engine::ButtonState::Normal);
                        }
                    }
                }
            }
        }
    }
    Engine::UIButtonComponent::ClearFocus();
    m_BoundScene = nullptr;
}

bool MenuOverlayStack::IsEmpty() const noexcept {
    return m_Stack.empty();
}

size_t MenuOverlayStack::Size() const noexcept {
    return m_Stack.size();
}

IUIOverlay* MenuOverlayStack::Top() const noexcept {
    return m_Stack.empty() ? nullptr : m_Stack.back().Overlay;
}

bool MenuOverlayStack::Contains(const IUIOverlay* overlay) const noexcept {
    if (!overlay) {
        return false;
    }
    for (const auto& entry : m_Stack) {
        if (entry.Overlay == overlay) {
            return true;
        }
    }
    return false;
}

} // namespace Sandbox::UI
