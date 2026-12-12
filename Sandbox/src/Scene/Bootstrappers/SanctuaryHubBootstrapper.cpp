#include "Scene/Bootstrappers/SanctuaryHubBootstrapper.h"

#include "Scene/AlphaRunScene.h"

#include <Engine/Scene/Scene.h>
#include <Engine/Utils/Logger.h>

namespace Sandbox {

const char* SanctuaryHubBootstrapper::GetName() const noexcept {
    return "SanctuaryHubBootstrapper";
}

bool SanctuaryHubBootstrapper::Matches(const Engine::Scene& scene) const {
    return AlphaRunScene::IsSanctuaryHubScene(scene);
}

void SanctuaryHubBootstrapper::BindRuntimeScripts(const std::shared_ptr<Engine::Scene>& scene) const {
    ENGINE_TRACE_FUNC();
    if (!scene) {
        ENGINE_WARN("SanctuaryHubBootstrapper::BindRuntimeScripts called with null scene");
        return;
    }
    ENGINE_INFO("SanctuaryHubBootstrapper: Binding Sanctuary Hub scripts to '{}'", scene->GetName());
    AlphaRunScene::BindSanctuaryHubScripts(scene);
}

} // namespace Sandbox
