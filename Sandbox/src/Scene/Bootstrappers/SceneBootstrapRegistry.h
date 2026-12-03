#ifndef SANDBOX_SCENEBOOTSTRAPREGISTRY_H
#define SANDBOX_SCENEBOOTSTRAPREGISTRY_H

#include "Scene/Bootstrappers/DemoVillageBootstrapper.h"
#include "Scene/Bootstrappers/ISceneBootstrapper.h"

#include <memory>

namespace Engine {
class Scene;
}

namespace Sandbox {

/// @brief Resolves the matching ISceneBootstrapper without if/else scene-type ladders in Editor/Runtime layers.
class SceneBootstrapRegistry {
public:
    static void RegisterFallbackDemoBinder(DemoVillageBootstrapper::BindCallback bindFn);

    [[nodiscard]] static std::unique_ptr<ISceneBootstrapper> Resolve(const Engine::Scene& scene);

    static void BindScene(const std::shared_ptr<Engine::Scene>& scene);

private:
    static DemoVillageBootstrapper::BindCallback& GetDemoBinder();
};

} // namespace Sandbox

#endif // SANDBOX_SCENEBOOTSTRAPREGISTRY_H
