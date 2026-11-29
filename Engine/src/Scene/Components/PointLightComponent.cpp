#include "Engine/Scene/Components/PointLightComponent.h"
#include "Engine/Scene/GameObject.h"

namespace Engine {

void PointLightComponent::OnEnable() {
    if (auto* go = GetGameObject(); go && go->IsActiveInHierarchy()) {
        go->RegisterPointLight();
    }
}

void PointLightComponent::OnDisable() {
    auto* go = GetGameObject();
    if (!go) {
        return;
    }
    if (!go->IsActiveInHierarchy()) {
        go->UnregisterPointLight();
        return;
    }
    bool anyEnabled = false;
    go->ForEachComponent<PointLightComponent>([&](const PointLightComponent* pl) {
        if (pl && pl != this && pl->IsEnabled()) {
            anyEnabled = true;
        }
    });
    if (!anyEnabled) {
        go->UnregisterPointLight();
    }
}

} // namespace Engine
