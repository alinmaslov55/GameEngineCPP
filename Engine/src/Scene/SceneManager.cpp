#include "Engine/Scene/SceneManager.h"
#include "Engine/Core/Time.h"
#include "Engine/Renderer/Renderer2D.h"
#include "Engine/Renderer/RHI/Renderer.h"
#include "Engine/Utils/Logger.h"

#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>

namespace Engine {

std::shared_ptr<Scene> SceneManager::s_ActiveScene{nullptr};
std::vector<SceneManager::UnloadHookEntry> SceneManager::s_UnloadHooks;
uint64_t SceneManager::s_NextUnloadHookId = 1;

SceneTransitionState SceneManager::s_TransitionState = SceneTransitionState::None;
SceneFactoryFn SceneManager::s_PendingSceneFactory = nullptr;
float SceneManager::s_FadeDuration = 0.45f;
float SceneManager::s_HalfDuration = 0.225f;
float SceneManager::s_FadeTimer = 0.0f;
float SceneManager::s_FadeAlpha = 0.0f;

uint64_t SceneManager::RegisterSceneUnloadHook(SceneUnloadHookFn hook) {
    ENGINE_CORE_TRACE_FUNC();
    if (!hook) {
        ENGINE_CORE_WARN("SceneManager::RegisterSceneUnloadHook: Ignoring null hook");
        return 0;
    }
    const uint64_t id = s_NextUnloadHookId++;
    s_UnloadHooks.push_back({ id, std::move(hook) });
    ENGINE_CORE_DEBUG("SceneManager: Registered unload hook ID {} (total={})", id, s_UnloadHooks.size());
    return id;
}

void SceneManager::UnregisterSceneUnloadHook(uint64_t hookId) noexcept {
    ENGINE_CORE_TRACE_FUNC();
    if (hookId == 0) {
        return;
    }
#ifndef NDEBUG
    const size_t before = s_UnloadHooks.size();
#endif
    s_UnloadHooks.erase(
        std::remove_if(s_UnloadHooks.begin(), s_UnloadHooks.end(),
                       [hookId](const UnloadHookEntry& e) { return e.Id == hookId; }),
        s_UnloadHooks.end());
#ifndef NDEBUG
    if (s_UnloadHooks.size() != before) {
        ENGINE_CORE_DEBUG("SceneManager: Unregistered unload hook ID {} (remaining={})", hookId, s_UnloadHooks.size());
    }
#endif
}

void SceneManager::ClearSceneUnloadHooks() noexcept {
    ENGINE_CORE_TRACE_FUNC();
#ifndef NDEBUG
    if (!s_UnloadHooks.empty()) {
        ENGINE_CORE_DEBUG("SceneManager: Clearing {} unload hook(s)", s_UnloadHooks.size());
    }
#endif
    s_UnloadHooks.clear();
}

void SceneManager::NotifySceneUnloadHooks(Scene* unloadedScene) {
    ENGINE_CORE_TRACE_FUNC();
    if (!unloadedScene || s_UnloadHooks.empty()) {
        return;
    }
    const auto hooksCopy = s_UnloadHooks;
    ENGINE_CORE_DEBUG("SceneManager: Notifying {} unload hook(s) for scene '{}'",
                      hooksCopy.size(), unloadedScene->GetName());
    for (const auto& entry : hooksCopy) {
        if (entry.Callback) {
            entry.Callback(unloadedScene);
        }
    }
}

void SceneManager::LoadScene(std::shared_ptr<Scene> scene) {
    ENGINE_CORE_TRACE_FUNC();
    Scene* previousScene = (s_ActiveScene && s_ActiveScene != scene) ? s_ActiveScene.get() : nullptr;
    CancelTransition();
    if (previousScene) {
        NotifySceneUnloadHooks(previousScene);
    }
    s_ActiveScene = scene;
    if (s_ActiveScene) {
        ENGINE_CORE_INFO("SceneManager: Loaded scene '{}'", s_ActiveScene->GetName());
    } else {
        ENGINE_CORE_WARN("SceneManager: Loaded null scene");
    }
}

void SceneManager::Shutdown() {
    ENGINE_CORE_TRACE_FUNC();
    CancelTransition();
    if (s_ActiveScene) {
        ENGINE_CORE_INFO("SceneManager: Unloading active scene '{}'", s_ActiveScene->GetName());
        Scene* unloadingScene = s_ActiveScene.get();
        if (s_ActiveScene->IsRuntimeRunning()) {
            s_ActiveScene->OnRuntimeStop();
        }
        NotifySceneUnloadHooks(unloadingScene);
        s_ActiveScene.reset();
    }
}

std::shared_ptr<Scene> SceneManager::GetActiveScene() {
    return s_ActiveScene;
}

Scene* SceneManager::GetActiveSceneRaw() noexcept {
    return s_ActiveScene.get();
}

void SceneManager::TransitionToScene(SceneFactoryFn nextSceneFactory, float fadeDurationSec) {
    ENGINE_CORE_TRACE_FUNC();
    if (!nextSceneFactory) {
        ENGINE_CORE_ERROR("SceneManager::TransitionToScene: Provided null nextSceneFactory");
        return;
    }

    if (s_TransitionState != SceneTransitionState::None) {
        ENGINE_CORE_WARN("SceneManager::TransitionToScene: Transition already in progress, superseding target factory");
    }

    s_PendingSceneFactory = std::move(nextSceneFactory);
    s_FadeDuration = std::max(fadeDurationSec, 0.02f);
    s_HalfDuration = s_FadeDuration * 0.5f;
    s_FadeTimer = 0.0f;
    s_FadeAlpha = 0.0f;
    s_TransitionState = SceneTransitionState::FadeOut;

    ENGINE_CORE_INFO("SceneManager::TransitionToScene: Beginning fade out transition (duration={:.2f}s)", s_FadeDuration);
}

void SceneManager::UpdateTransition(float deltaTime) {
    if (s_TransitionState == SceneTransitionState::None) {
        return;
    }

    s_FadeTimer += deltaTime;

    if (s_TransitionState == SceneTransitionState::FadeOut) {
        s_FadeAlpha = std::clamp(s_FadeTimer / s_HalfDuration, 0.0f, 1.0f);
        if (s_FadeTimer >= s_HalfDuration) {
            ENGINE_CORE_INFO("SceneManager: Peak blackout reached, performing scene swap...");

            bool wasRuntimeRunning = s_ActiveScene && s_ActiveScene->IsRuntimeRunning();
            Scene* outgoingScene = s_ActiveScene.get();
            if (wasRuntimeRunning) {
                s_ActiveScene->OnRuntimeStop();
            }
            if (outgoingScene) {
                NotifySceneUnloadHooks(outgoingScene);
            }

            std::shared_ptr<Scene> newScene = nullptr;
            if (s_PendingSceneFactory) {
                newScene = s_PendingSceneFactory();
            } else {
                ENGINE_CORE_ERROR("SceneManager::UpdateTransition: Pending scene factory is null at swap time");
            }

            s_ActiveScene = newScene;
            if (s_ActiveScene) {
                ENGINE_CORE_INFO("SceneManager: Swapped to new scene '{}'", s_ActiveScene->GetName());
                if (wasRuntimeRunning) {
                    s_ActiveScene->OnRuntimeStart();
                }
            } else {
                ENGINE_CORE_WARN("SceneManager: Swapped to null scene");
            }

            s_PendingSceneFactory = nullptr;
            s_TransitionState = SceneTransitionState::FadeIn;
            s_FadeTimer = 0.0f;
            s_FadeAlpha = 1.0f;
        }
    } else if (s_TransitionState == SceneTransitionState::FadeIn) {
        s_FadeAlpha = std::clamp(1.0f - (s_FadeTimer / s_HalfDuration), 0.0f, 1.0f);
        if (s_FadeTimer >= s_HalfDuration) {
            s_FadeAlpha = 0.0f;
            s_TransitionState = SceneTransitionState::None;
            s_FadeTimer = 0.0f;
            ENGINE_CORE_INFO("SceneManager: Scene transition complete.");
        }
    }
}

bool SceneManager::IsTransitioning() noexcept {
    return s_TransitionState != SceneTransitionState::None;
}

float SceneManager::GetFadeAlpha() noexcept {
    return s_FadeAlpha;
}

SceneTransitionState SceneManager::GetTransitionState() noexcept {
    return s_TransitionState;
}

void SceneManager::CancelTransition() noexcept {
#ifndef NDEBUG
    if (s_TransitionState != SceneTransitionState::None) {
        ENGINE_CORE_DEBUG("SceneManager: Cancelled transition (state={})", static_cast<int>(s_TransitionState));
    }
#endif
    s_TransitionState = SceneTransitionState::None;
    s_PendingSceneFactory = nullptr;
    s_FadeTimer = 0.0f;
    s_FadeAlpha = 0.0f;
}

void SceneManager::Update(float deltaTime) {
    const float unscaledDt = Time::GetUnscaledDeltaTime();
    UpdateTransition(unscaledDt > 0.0f ? unscaledDt : deltaTime);
    if (s_ActiveScene) {
        s_ActiveScene->Update(deltaTime);
    }
}

void SceneManager::UpdateRuntime(float deltaTime) {
    const float unscaledDt = Time::GetUnscaledDeltaTime();
    UpdateTransition(unscaledDt > 0.0f ? unscaledDt : deltaTime);
    if (s_ActiveScene) {
        s_ActiveScene->UpdateRuntime(deltaTime);
    }
}

void SceneManager::OnRuntimeStart() {
    ENGINE_CORE_TRACE_FUNC();
    if (s_ActiveScene) {
        s_ActiveScene->OnRuntimeStart();
    } else {
        ENGINE_CORE_WARN("SceneManager::OnRuntimeStart: No active scene");
    }
}

void SceneManager::OnRuntimeStop() {
    ENGINE_CORE_TRACE_FUNC();
    if (s_ActiveScene) {
        s_ActiveScene->OnRuntimeStop();
    } else {
        ENGINE_CORE_WARN("SceneManager::OnRuntimeStop: No active scene");
    }
}

void SceneManager::Render(const PerspectiveCamera* overrideCamera) {
    if (s_ActiveScene) {
        s_ActiveScene->Render(overrideCamera);
    }

    if (s_FadeAlpha > 0.001f && Renderer2D::IsInitialized()) {
        Renderer2D::BeginScene(glm::mat4(1.0f), false);
        const glm::mat4 transform = glm::scale(glm::mat4(1.0f), glm::vec3(2.0f, 2.0f, 1.0f));
        Renderer2D::DrawQuad(transform, glm::vec4(0.0f, 0.0f, 0.0f, s_FadeAlpha));
        Renderer2D::EndScene();
    }
}

} // namespace Engine
