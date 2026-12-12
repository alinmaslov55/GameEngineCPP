#include "Engine/Scene/Components/PointLightComponent.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Utils/Logger.h"

#include <algorithm>
#include <cmath>

namespace Engine {

void PointLightComponent::OnEnable() {
    ENGINE_CORE_TRACE_FUNC();
    if (auto* go = GetGameObject(); go && go->IsActiveInHierarchy()) {
        go->RegisterPointLight();
        ENGINE_CORE_DEBUG("PointLightComponent::OnEnable: Registered point light on '{}' (UUID={})",
                          go->GetName(), go->GetUUID());
    }
}

void PointLightComponent::OnDisable() {
    ENGINE_CORE_TRACE_FUNC();
    auto* go = GetGameObject();
    if (!go) {
        return;
    }
    if (!go->IsActiveInHierarchy()) {
        go->UnregisterPointLight();
        ENGINE_CORE_DEBUG("PointLightComponent::OnDisable: Unregistered point light on inactive '{}' (UUID={})",
                          go->GetName(), go->GetUUID());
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
        ENGINE_CORE_DEBUG("PointLightComponent::OnDisable: Unregistered last active point light on '{}' (UUID={})",
                          go->GetName(), go->GetUUID());
    }
}

float PointLightComponent::EvaluateSmoothstepAttenuation(float distance, float radius, float falloff) noexcept {
    if (!std::isfinite(distance) || !std::isfinite(radius) || !std::isfinite(falloff) || radius <= 0.0f) {
        return 0.0f;
    }
    const float safeRadius = std::max(0.05f, radius);
    if (distance >= safeRadius) {
        return 0.0f;
    }
    const float safeDist = std::max(0.0f, distance);
    const float x = std::clamp(1.0f - (safeDist / safeRadius), 0.0f, 1.0f);
    const float smooth = x * x * (3.0f - 2.0f * x);
    const float safeFalloff = std::max(0.25f, falloff);
    return std::pow(smooth, safeFalloff);
}

float PointLightComponent::EvaluateAttenuationXZ(glm::vec2 lightXZ,
                                                 glm::vec2 queryXZ,
                                                 float radius,
                                                 float falloff) noexcept {
    const glm::vec2 delta = queryXZ - lightXZ;
    return EvaluateSmoothstepAttenuation(std::sqrt(glm::dot(delta, delta)), radius, falloff);
}

float PointLightComponent::EvaluateEffectiveIntensity(float timeSeconds, uint32_t phaseSeed) const {
    const float base = std::max(0.0f, Intensity);
    if (!Flicker || FlickerAmount <= 0.0f) {
        return base;
    }
    const float phase = static_cast<float>(phaseSeed % 997u) * 0.173f;
    const float t = timeSeconds * std::max(0.1f, FlickerSpeed) + phase;
    const float wave = 0.62f * std::sin(t) + 0.38f * std::sin(t * 2.37f + 1.3f);
    const float factor = std::clamp(1.0f + wave * std::clamp(FlickerAmount, 0.0f, 0.75f), 0.1f, 2.0f);
    return base * factor;
}

} // namespace Engine
