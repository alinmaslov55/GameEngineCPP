#include "Scene/Bootstrappers/DemoVillageBootstrapper.h"

#include "Scene/AlphaRunScene.h"

#include <Engine/Scene/Scene.h>
#include <Engine/Utils/Logger.h>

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
    ENGINE_TRACE_FUNC();
    if (!scene) {
        ENGINE_WARN("DemoVillageBootstrapper::BindRuntimeScripts called with null scene");
        return;
    }
    if (m_BindFn) {
        ENGINE_INFO("DemoVillageBootstrapper: Binding runtime scripts to '{}'", scene->GetName());
        m_BindFn(scene);
    } else {
        ENGINE_WARN("DemoVillageBootstrapper: No bind callback registered for scene '{}'", scene->GetName());
    }
}

} // namespace Sandbox
