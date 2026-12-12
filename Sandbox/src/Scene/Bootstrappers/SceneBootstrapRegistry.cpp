#include "Scene/Bootstrappers/SceneBootstrapRegistry.h"

#include "Scene/Bootstrappers/AlphaRunBootstrapper.h"
#include "Scene/AlphaRunScene.h"
#include "Scene/Bootstrappers/SanctuaryHubBootstrapper.h"

#include <Engine/Scene/Scene.h>
#include <Engine/Utils/Logger.h>

#include <utility>

namespace Sandbox {

void SceneBootstrapRegistry::RegisterFallbackDemoBinder(DemoVillageBootstrapper::BindCallback bindFn) {
    GetDemoBinder() = std::move(bindFn);
}

std::unique_ptr<ISceneBootstrapper> SceneBootstrapRegistry::Resolve(const Engine::Scene& scene) {
    ENGINE_TRACE_FUNC();
    if (AlphaRunScene::IsSanctuaryHubScene(scene)) {
        ENGINE_DEBUG("SceneBootstrapRegistry: Resolved '{}' -> SanctuaryHubBootstrapper", scene.GetName());
        return std::make_unique<SanctuaryHubBootstrapper>();
    }
    if (AlphaRunScene::IsAlphaScene(scene)) {
        ENGINE_DEBUG("SceneBootstrapRegistry: Resolved '{}' -> AlphaRunBootstrapper", scene.GetName());
        return std::make_unique<AlphaRunBootstrapper>();
    }
    ENGINE_DEBUG("SceneBootstrapRegistry: Resolved '{}' -> DemoVillageBootstrapper", scene.GetName());
    return std::make_unique<DemoVillageBootstrapper>(GetDemoBinder());
}

void SceneBootstrapRegistry::BindScene(const std::shared_ptr<Engine::Scene>& scene) {
    ENGINE_TRACE_FUNC();
    if (!scene) {
        ENGINE_WARN("SceneBootstrapRegistry::BindScene called with null scene");
        return;
    }
    auto bootstrapper = Resolve(*scene);
    ENGINE_INFO("SceneBootstrapRegistry: Binding scene '{}' via {}", scene->GetName(), bootstrapper->GetName());
    bootstrapper->BindRuntimeScripts(scene);
}

DemoVillageBootstrapper::BindCallback& SceneBootstrapRegistry::GetDemoBinder() {
    static DemoVillageBootstrapper::BindCallback binder;
    return binder;
}

} // namespace Sandbox
