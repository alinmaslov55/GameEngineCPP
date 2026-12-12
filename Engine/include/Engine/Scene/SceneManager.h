#ifndef SCENE_SCENE_MANAGER_H
#define SCENE_SCENE_MANAGER_H

#include "Engine/Scene/Scene.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Engine {

enum class SceneTransitionState : uint8_t {
    None = 0,
    FadeOut,
    FadeIn
};

using SceneFactoryFn = std::function<std::shared_ptr<Scene>()>;
using SceneUnloadHookFn = std::function<void(Scene*)>;

class SceneManager {
public:
    static void LoadScene(std::shared_ptr<Scene> scene);
    static void Shutdown();
    static uint64_t RegisterSceneUnloadHook(SceneUnloadHookFn hook);
    static void UnregisterSceneUnloadHook(uint64_t hookId) noexcept;
    static void ClearSceneUnloadHooks() noexcept;
    static std::shared_ptr<Scene> GetActiveScene();
    [[nodiscard]] static Scene* GetActiveSceneRaw() noexcept;

    static void Update(float deltaTime);
    static void UpdateRuntime(float deltaTime);
    static void OnRuntimeStart();
    static void OnRuntimeStop();
    static void Render(const PerspectiveCamera* overrideCamera = nullptr);

    // Async Fade Transition API
    static void TransitionToScene(SceneFactoryFn nextSceneFactory, float fadeDurationSec = 0.45f);
    static void UpdateTransition(float deltaTime);
    [[nodiscard]] static bool IsTransitioning() noexcept;
    [[nodiscard]] static float GetFadeAlpha() noexcept;
    [[nodiscard]] static SceneTransitionState GetTransitionState() noexcept;
    static void CancelTransition() noexcept;

private:
    static void NotifySceneUnloadHooks(Scene* unloadedScene);

    struct UnloadHookEntry {
        uint64_t Id = 0;
        SceneUnloadHookFn Callback;
    };

    static std::shared_ptr<Scene> s_ActiveScene;
    static std::vector<UnloadHookEntry> s_UnloadHooks;
    static uint64_t s_NextUnloadHookId;

    static SceneTransitionState s_TransitionState;
    static SceneFactoryFn s_PendingSceneFactory;
    static float s_FadeDuration;
    static float s_HalfDuration;
    static float s_FadeTimer;
    static float s_FadeAlpha;
};

} // namespace Engine

#endif // SCENE_SCENE_MANAGER_H
