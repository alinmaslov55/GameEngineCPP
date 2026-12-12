#include "Scripts/UI/Overlays/ToastNotificationOverlay.h"

#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Core/Time.h>
#include <Engine/Scene/ECS/Component.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/UI/Widgets/UILabel.h>
#include <Engine/UI/Widgets/UIPanel.h>
#include <Engine/Utils/Logger.h>

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace Sandbox::UI {

struct ToastNotificationOverlay::SharedState {
    bool Open = false;
    Engine::Scene* ScenePtr = nullptr;
    uint64_t RootUUID = 0;
    float RemainingSec = 0.0f;
    float FadeOutSec = 0.6f;
    float Alpha = 1.0f;
    glm::vec4 BasePanelColor{ 0.10f, 0.16f, 0.18f, 0.94f };
    glm::vec4 BaseLabelColor{ 0.96f, 0.96f, 0.92f, 1.0f };

    void ApplyAlpha() noexcept {
        if (!ScenePtr || RootUUID == 0) {
            return;
        }
        auto* root = ScenePtr->FindGameObjectByUUID(RootUUID);
        if (!root || root->IsPendingDestroy()) {
            return;
        }
        if (auto* panel = root->GetComponent<Engine::UIPanel>()) {
            panel->color = { BasePanelColor.r, BasePanelColor.g, BasePanelColor.b, BasePanelColor.a * Alpha };
        }
        if (auto* label = root->GetComponent<Engine::UILabel>()) {
            label->color = { BaseLabelColor.r, BaseLabelColor.g, BaseLabelColor.b, BaseLabelColor.a * Alpha };
        }
    }

    void Dismiss(Engine::Scene* overrideScene = nullptr) {
        if (Open) {
            ENGINE_DEBUG("ToastNotificationOverlay: Dismissed");
        }
        Open = false;
        RemainingSec = 0.0f;
        Alpha = 0.0f;
        Engine::Scene* target = ScenePtr ? ScenePtr : overrideScene;
        if (target && RootUUID != 0 && (!overrideScene || overrideScene == ScenePtr)) {
            if (auto* root = target->FindGameObjectByUUID(RootUUID)) {
                if (!root->IsPendingDestroy()) {
                    target->DestroyGameObject(root);
                }
            }
        }
        RootUUID = 0;
        ScenePtr = nullptr;
    }

    void Step(float unscaledDt) {
        if (!Open) {
            return;
        }
        const float dt = (std::isfinite(unscaledDt) && unscaledDt > 0.0f) ? unscaledDt : 0.0f;
        RemainingSec = std::max(0.0f, RemainingSec - dt);
        if (RemainingSec <= 1e-4f) {
            Dismiss();
            return;
        }
        const float fadeWindow = std::max(0.05f, FadeOutSec);
        Alpha = std::clamp(RemainingSec / fadeWindow, 0.0f, 1.0f);
        ApplyAlpha();
    }
};

namespace {

class ToastBannerComponent final : public Engine::Component {
public:
    std::shared_ptr<ToastNotificationOverlay::SharedState> State;

    void Update(float deltaTime) override {
        if (!State || !State->Open) {
            return;
        }
        const float unscaled = Engine::Time::GetUnscaledDeltaTime();
        const float dt = (unscaled > 0.0f) ? unscaled : std::max(0.0f, deltaTime);
        State->Step(dt);
    }

    void OnDestroy() override {
        if (State) {
            State->Open = false;
            State->RootUUID = 0;
            State->ScenePtr = nullptr;
        }
    }
};

std::unordered_map<const Engine::Scene*, ToastNotificationOverlay>& TransientToasts() {
    static std::unordered_map<const Engine::Scene*, ToastNotificationOverlay> s_Map;
    return s_Map;
}

} // namespace

void ToastNotificationOverlay::Show(Engine::Scene& scene,
                                    const std::string& message,
                                    bool isError,
                                    float durationSec) {
    ENGINE_TRACE_FUNC();
    Message = message;
    IsError = isError;
    DurationSeconds = std::max(0.25f, durationSec);
    Open(scene);
}

void ToastNotificationOverlay::ShowTransient(Engine::Scene& scene,
                                             const std::string& message,
                                             bool isError,
                                             float durationSec) {
    ENGINE_TRACE_FUNC();
    auto& toasts = TransientToasts();
    for (auto it = toasts.begin(); it != toasts.end();) {
        if (!it->second.IsOpen() && it->first != &scene) {
            it = toasts.erase(it);
        } else {
            ++it;
        }
    }
    ENGINE_DEBUG("ToastNotificationOverlay: Queuing transient toast (isError={}, duration={:.2f}s)", isError, durationSec);
    toasts[&scene].Show(scene, message, isError, durationSec);
}

void ToastNotificationOverlay::Open(Engine::Scene& scene) {
    ENGINE_TRACE_FUNC();
    Close(&scene);

    auto state = std::make_shared<SharedState>();
    state->Open = true;
    state->ScenePtr = &scene;
    state->RemainingSec = std::max(0.25f, DurationSeconds);
    state->FadeOutSec = std::clamp(FadeOutSeconds, 0.05f, state->RemainingSec);
    state->Alpha = 1.0f;
    state->BasePanelColor = IsError
        ? glm::vec4(0.45f, 0.12f, 0.14f, 0.94f)
        : glm::vec4(0.10f, 0.16f, 0.20f, 0.94f);
    state->BaseLabelColor = glm::vec4(0.96f, 0.96f, 0.92f, 1.0f);

    auto* root = scene.CreateGameObject("ToastNotificationBanner");
    if (!root) {
        ENGINE_ERROR("ToastNotificationOverlay::Open failed to create ToastNotificationBanner");
        return;
    }
    state->RootUUID = root->GetUUID();
    WidgetBuilder::MakePanel(*root, Engine::UIAnchor::TopRight, { -24.0f, -24.0f }, { 400.0f, 52.0f }, 270,
                             state->BasePanelColor);
    if (auto* lbl = WidgetBuilder::MakeLabel(*root, Message, 0.78f, Engine::TextAlignH::Center, Engine::TextAlignV::Middle)) {
        lbl->color = state->BaseLabelColor;
    }

    auto* ticker = root->AddComponent<ToastBannerComponent>();
    ticker->State = state;
    ENGINE_INFO("ToastNotificationOverlay: Opened (isError={}, duration={:.2f}s): '{}'",
                IsError, state->RemainingSec, Message);
    m_State = std::move(state);
}

void ToastNotificationOverlay::Close(Engine::Scene* scene) {
    ENGINE_TRACE_FUNC();
    if (m_State) {
        m_State->Dismiss(scene);
        m_State.reset();
    }
}

bool ToastNotificationOverlay::IsOpen() const noexcept {
    return m_State && m_State->Open;
}

void ToastNotificationOverlay::AdvanceUnscaled(float unscaledDt) {
    if (m_State) {
        m_State->Step(unscaledDt);
    }
}

float ToastNotificationOverlay::GetRemainingSeconds() const noexcept {
    return m_State ? m_State->RemainingSec : 0.0f;
}

float ToastNotificationOverlay::GetAlpha() const noexcept {
    return m_State ? m_State->Alpha : 0.0f;
}

} // namespace Sandbox::UI
