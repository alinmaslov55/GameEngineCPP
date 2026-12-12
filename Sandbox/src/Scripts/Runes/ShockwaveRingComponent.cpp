#include "Scripts/Runes/ShockwaveRingComponent.h"

#include <Engine/Renderer/SpriteRenderer.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>

#include <algorithm>
#include <cmath>

namespace Sandbox {

void ShockwaveRingComponent::OnPoolAcquire() {
    ENGINE_TRACE_FUNC();
    m_Elapsed = 0.0f;
    ENGINE_DEBUG("ShockwaveRing: Acquired from pool (maxRadius={:.2f}, duration={:.2f}s)", MaxRadius, DurationSec);
}

void ShockwaveRingComponent::OnPoolRelease() {
    ENGINE_TRACE_FUNC();
    m_Elapsed = 0.0f;
    ENGINE_DEBUG("ShockwaveRing: Released to pool");
}

void ShockwaveRingComponent::Update(float deltaTime) {
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
        return;
    }
    m_Elapsed += deltaTime;
    const float dur = std::max(0.05f, DurationSec);
    const float t = std::clamp(m_Elapsed / dur, 0.0f, 1.0f);

    auto* go = GetGameObject();
    if (!go) {
        return;
    }
    const float radius = 0.5f + (MaxRadius - 0.5f) * t;
    go->GetTransform()->scale = { radius * 2.0f, radius * 2.0f, 1.0f };
    if (auto* sr = go->GetComponent<Engine::SpriteRenderer>()) {
        sr->SetColor({ 1.0f, 0.72f, 0.32f, 0.85f * (1.0f - t) });
    }
    if (t >= 1.0f) {
        if (auto* scene = go->GetScene()) {
            ENGINE_DEBUG("ShockwaveRing: Expansion finished; releasing to pool");
            scene->ReleaseToPool(go);
        }
    }
}

} // namespace Sandbox
