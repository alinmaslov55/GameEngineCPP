#ifndef SANDBOX_RUN_TRANSITION_SERVICE_H
#define SANDBOX_RUN_TRANSITION_SERVICE_H

#include <cstdint>
#include <functional>
#include <memory>

namespace Engine {
class Scene;
} // namespace Engine

namespace Sandbox {

/// @brief Decoupled scene-transition service so gameplay scripts never include Scene/AlphaRunScene.h.
class RunTransitionService {
public:
    using RunSceneFactory = std::function<std::shared_ptr<Engine::Scene>(uint64_t seed)>;
    using HubSceneFactory = std::function<std::shared_ptr<Engine::Scene>()>;
    using StartMenuFactory = std::function<std::shared_ptr<Engine::Scene>()>;

    static void RegisterFactories(RunSceneFactory runFactory, HubSceneFactory hubFactory);
    static void RegisterStartMenuFactory(StartMenuFactory startMenuFactory);
    [[nodiscard]] static bool HasFactories() noexcept;
    [[nodiscard]] static bool HasStartMenuFactory() noexcept;
    static bool StartNewRun(float fadeSeconds = 0.45f);
    static bool StartRunWithSeed(uint64_t seed, float fadeSeconds = 0.45f);
    static bool ResumeActiveRun(uint64_t seed, float fadeSeconds = 0.45f);
    static bool ReturnToSanctuary(float fadeSeconds = 0.45f);
    static bool ReturnToStartMenu(float fadeSeconds = 0.35f);

private:
    static RunSceneFactory& GetRunFactory();
    static HubSceneFactory& GetHubFactory();
    static StartMenuFactory& GetStartMenuFactory();
};

} // namespace Sandbox

#endif // SANDBOX_RUN_TRANSITION_SERVICE_H
