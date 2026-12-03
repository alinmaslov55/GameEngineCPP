#include "Scene/Bootstrappers/SanctuaryHubBootstrapper.h"

#include "Scene/AlphaRunScene.h"

#include <Engine/Scene/Scene.h>

namespace Sandbox {

const char* SanctuaryHubBootstrapper::GetName() const noexcept {
    return "SanctuaryHubBootstrapper";
}

bool SanctuaryHubBootstrapper::Matches(const Engine::Scene& scene) const {
    return AlphaRunScene::IsSanctuaryHubScene(scene);
}

void SanctuaryHubBootstrapper::BindRuntimeScripts(const std::shared_ptr<Engine::Scene>& scene) const {
    AlphaRunScene::BindSanctuaryHubScripts(scene);
}

} // namespace Sandbox
