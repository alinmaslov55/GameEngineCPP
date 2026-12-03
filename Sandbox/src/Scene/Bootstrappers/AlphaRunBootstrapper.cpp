#include "Scene/Bootstrappers/AlphaRunBootstrapper.h"

#include "Scene/AlphaRunScene.h"

#include <Engine/Scene/Scene.h>

namespace Sandbox {

const char* AlphaRunBootstrapper::GetName() const noexcept {
    return "AlphaRunBootstrapper";
}

bool AlphaRunBootstrapper::Matches(const Engine::Scene& scene) const {
    return AlphaRunScene::IsAlphaScene(scene);
}

void AlphaRunBootstrapper::BindRuntimeScripts(const std::shared_ptr<Engine::Scene>& scene) const {
    AlphaRunScene::BindRuntimeGameplayScripts(scene);
}

} // namespace Sandbox
