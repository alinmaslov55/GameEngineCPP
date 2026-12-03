#include "Scene/Bootstrappers/DemoVillageBootstrapper.h"

#include "Scene/AlphaRunScene.h"

#include <Engine/Scene/Scene.h>

#include <utility>

namespace Sandbox {

DemoVillageBootstrapper::DemoVillageBootstrapper(BindCallback bindFn)
    : m_BindFn(std::move(bindFn)) {}

const char* DemoVillageBootstrapper::GetName() const noexcept {
    return "DemoVillageBootstrapper";
}

bool DemoVillageBootstrapper::Matches(const Engine::Scene& scene) const {
    return !AlphaRunScene::IsSanctuaryHubScene(scene) && !AlphaRunScene::IsAlphaScene(scene);
}

void DemoVillageBootstrapper::BindRuntimeScripts(const std::shared_ptr<Engine::Scene>& scene) const {
    if (m_BindFn) {
        m_BindFn(scene);
    }
}

} // namespace Sandbox
