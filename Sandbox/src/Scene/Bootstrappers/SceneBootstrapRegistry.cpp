#include "Scene/Bootstrappers/SceneBootstrapRegistry.h"

#include "Scene/Bootstrappers/AlphaRunBootstrapper.h"
#include "Scene/AlphaRunScene.h"
#include "Scene/Bootstrappers/SanctuaryHubBootstrapper.h"

#include <Engine/Scene/Scene.h>

#include <utility>

namespace Sandbox {

void SceneBootstrapRegistry::RegisterFallbackDemoBinder(DemoVillageBootstrapper::BindCallback bindFn) {
    GetDemoBinder() = std::move(bindFn);
}

std::unique_ptr<ISceneBootstrapper> SceneBootstrapRegistry::Resolve(const Engine::Scene& scene) {
    if (AlphaRunScene::IsSanctuaryHubScene(scene)) {
        return std::make_unique<SanctuaryHubBootstrapper>();
    }
    if (AlphaRunScene::IsAlphaScene(scene)) {
        return std::make_unique<AlphaRunBootstrapper>();
    }
    return std::make_unique<DemoVillageBootstrapper>(GetDemoBinder());
}

void SceneBootstrapRegistry::BindScene(const std::shared_ptr<Engine::Scene>& scene) {
    if (!scene) {
        return;
    }
    auto bootstrapper = Resolve(*scene);
    bootstrapper->BindRuntimeScripts(scene);
}

DemoVillageBootstrapper::BindCallback& SceneBootstrapRegistry::GetDemoBinder() {
    static DemoVillageBootstrapper::BindCallback binder;
    return binder;
}

} // namespace Sandbox
