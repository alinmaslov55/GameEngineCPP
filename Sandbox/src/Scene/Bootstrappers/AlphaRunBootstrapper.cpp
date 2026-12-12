#include "Scene/Bootstrappers/AlphaRunBootstrapper.h"

#include "Scene/AlphaRunScene.h"

#include <Engine/Scene/Scene.h>
#include <Engine/Utils/Logger.h>

namespace Sandbox {

const char* AlphaRunBootstrapper::GetName() const noexcept {
    return "AlphaRunBootstrapper";
}

bool AlphaRunBootstrapper::Matches(const Engine::Scene& scene) const {
    return AlphaRunScene::IsAlphaScene(scene);
}

void AlphaRunBootstrapper::BindRuntimeScripts(const std::shared_ptr<Engine::Scene>& scene) const {
    ENGINE_TRACE_FUNC();
    if (!scene) {
        ENGINE_WARN("AlphaRunBootstrapper::BindRuntimeScripts called with null scene");
        return;
    }
    ENGINE_INFO("AlphaRunBootstrapper: Binding runtime gameplay scripts to '{}'", scene->GetName());
    AlphaRunScene::BindRuntimeGameplayScripts(scene);
}

} // namespace Sandbox
