#include "Scripts/World/HarvestableComponent.h"

#include "Scripts/Utils/AudioCueHelper.h"
#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/World/PickupComponent.h"
#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/Utils/SplitMixRng.h"

#include <Engine/Particles/ParticleSystem.h>
#include <Engine/Physics/Components/Collider2D.h>
#include <Engine/Scene/Components/FoliageWindComponents.h>
#include <Engine/Scene/EntityPoolManager.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Sandbox {

void HarvestableComponent::Awake() {
    ENGINE_TRACE_FUNC();
    BindCombatTarget();
}

void HarvestableComponent::Start() {
    ENGINE_TRACE_FUNC();
    BindCombatTarget();
}

void HarvestableComponent::OnPoolAcquire() {
    ENGINE_TRACE_FUNC();
    m_Felled = false;
    m_DissolveTimer = 0.0f;
    m_Bound = false;
    if (auto* go = GetGameObject()) {
        if (auto* col = go->GetComponent<Engine::Collider2D>()) {
            col->SetEnabled(true);
        }
        if (auto* health = go->GetComponent<HealthComponent>()) {
            const float hp = (go->GetTag() == Engine::EntityTag::HarvestableTree)
                ? DefaultTreeHealth
                : DefaultPropHealth;
            health->ResetHealth(hp);
        }
        ENGINE_DEBUG("HarvestableComponent: Acquired '{}' from pool", go->GetName());
    }
    BindCombatTarget();
}

void HarvestableComponent::OnPoolRelease() {
    ENGINE_TRACE_FUNC();
    m_Felled = false;
    m_DissolveTimer = 0.0f;
    SetEnabled(false);
    ENGINE_DEBUG("HarvestableComponent: Released '{}' to pool",
                 GetGameObject() ? GetGameObject()->GetName() : "<null>");
}

void HarvestableComponent::Update(float deltaTime) {
    if (!m_Felled || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
        return;
    }
    m_DissolveTimer += deltaTime;
    const float t = std::clamp(m_DissolveTimer / std::max(0.05f, DissolveDuration), 0.0f, 1.0f);

    if (auto* go = GetGameObject()) {
        if (auto* tf = go->GetTransform()) {
            tf->scale = m_InitialScale * (1.0f - 0.85f * t);
        }
        if (t >= 1.0f) {
            if (auto* scene = go->GetScene()) {
                ENGINE_DEBUG("HarvestableComponent: '{}' dissolve finished ({})",
                             go->GetName(), go->IsPooled() ? "releasing to pool" : "destroying");
                if (go->IsPooled()) {
                    scene->GetPoolManager().ReleaseToPool(go);
                } else {
                    scene->DestroyGameObject(go);
                }
            }
        }
    }
}

bool HarvestableComponent::IsFelled() const noexcept {
    return m_Felled;
}

void HarvestableComponent::BindCombatTarget() {
    if (m_Bound) {
        return;
    }
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    if (!go) {
        ENGINE_WARN("HarvestableComponent::BindCombatTarget skipped: no GameObject");
        return;
    }

    auto* health = go->GetComponent<HealthComponent>();
    if (!health) {
        health = go->AddComponent<HealthComponent>();
        const float hp = (go->GetTag() == Engine::EntityTag::HarvestableTree)
            ? DefaultTreeHealth
            : DefaultPropHealth;
        health->ResetHealth(hp);
    }
    health->DestroyOnDeath = false;

    health->OnDamaged = [this](const DamageEvent& /*evt*/, float /*amount*/) {
        HandleDamagedFeedback();
    };
    health->OnKilled = [this](const DamageEvent& /*evt*/) {
        HandleFelled();
    };
    m_Bound = true;
    if (!m_Felled) {
        SetEnabled(false);
    }
    ENGINE_DEBUG("HarvestableComponent: Bound combat health target for '{}' (maxHP={:.1f})", go->GetName(), health->MaxHP);
}

void HarvestableComponent::HandleDamagedFeedback() {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    if (!go) {
        return;
    }
    if (auto* ss = go->GetComponent<Engine::SquashStretchComponent>()) {
        ss->TriggerImpulse(-2.6f, 10.0f);
    } else {
        auto* added = go->AddComponent<Engine::SquashStretchComponent>();
        added->TriggerImpulse(-2.6f, 10.0f);
    }

    auto* ps = go->GetComponent<Engine::ParticleSystem>();
    if (!ps) {
        ps = go->AddComponent<Engine::ParticleSystem>(64);
    }
    Engine::ParticleProps chipProps;
    chipProps.position = go->GetTransform()->GetWorldPosition() + glm::vec3(0.0f, 0.7f, 0.0f);
    chipProps.colorBegin = { 0.62f, 0.42f, 0.24f, 0.95f };
    chipProps.colorEnd = { 0.42f, 0.28f, 0.16f, 0.0f };
    chipProps.sizeBegin = 0.14f;
    chipProps.sizeEnd = 0.06f;
    chipProps.lifeTime = 0.40f;
    chipProps.velocity = { 0.0f, 2.2f, 0.0f };
    chipProps.velocityVariation = { 2.8f, 1.5f, 2.8f };
    for (int i = 0; i < 8; ++i) {
        ps->Emit(chipProps);
    }
    Engine::SoundPlayParams chopParams;
    chopParams.Bus = Engine::AudioBus::SFX;
    chopParams.Volume = 0.85f;
    chopParams.SpatializedXZ = true;
    chopParams.WorldPos = go->GetTransform()->GetWorldPosition();
    Sandbox::PlaySfxCue("assets/audio/sfx_wood_chop.wav", chopParams);
    ENGINE_DEBUG("HarvestableComponent: Chop feedback triggered for '{}'", go->GetName());
}

void HarvestableComponent::HandleFelled() {
    ENGINE_TRACE_FUNC();
    if (m_Felled) {
        return;
    }
    m_Felled = true;
    m_DissolveTimer = 0.0f;
    SetEnabled(true);

    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!go || !scene) {
        ENGINE_WARN("HarvestableComponent::HandleFelled missing GameObject or Scene");
        return;
    }

    m_InitialScale = go->GetTransform()->scale;
    if (auto* col = go->GetComponent<Engine::Collider2D>()) {
        col->SetEnabled(false);
    }

    const glm::vec3 origin = go->GetTransform()->GetWorldPosition();
    const int clampedMin = std::max(1, MinDrops);
    const int clampedMax = std::max(clampedMin, MaxDrops);
    Sandbox::SplitMixRng rng(RunSessionManager::Get().ActiveRunSeed ^ go->GetUUID());
    const int dropCount = clampedMin + static_cast<int>(rng.NextFloat01() * static_cast<float>(clampedMax - clampedMin + 1));
    const int safeDropCount = std::clamp(dropCount, clampedMin, clampedMax);

    const Engine::EntityTag tag = go->GetTag();
    ENGINE_INFO("HarvestableComponent: '{}' felled at ({:.2f}, {:.2f}, {:.2f}), spawning {} drop(s)",
                go->GetName(), origin.x, origin.y, origin.z, safeDropCount);
    for (int i = 0; i < safeDropCount; ++i) {
        const float angle = (6.2831853f * static_cast<float>(i)) / static_cast<float>(safeDropCount)
                          + (rng.NextFloat01() - 0.5f) * 0.65f;
        const float speedXZ = 1.6f + rng.NextFloat01() * 2.2f;
        const glm::vec2 scatterVel{ std::cos(angle) * speedXZ, std::sin(angle) * speedXZ };
        const float launchY = 4.5f + rng.NextFloat01() * 2.0f; // [4.5f, 6.5f]

        PickupKind kind = PickupKind::WoodLog;
        if (tag == Engine::EntityTag::Foliage) {
            kind = (i == 0) ? PickupKind::CrimsonBerry : PickupKind::WoodLog;
        } else if (tag == Engine::EntityTag::DestructibleProp) {
            kind = (i % 2 == 0) ? PickupKind::WoodLog : PickupKind::AshEmber;
        } else if (i == safeDropCount - 1 && rng.NextFloat01() > 0.55f) {
            kind = PickupKind::AshEmber;
        }

        PickupComponent::SpawnPickup(*scene, kind, origin, scatterVel, launchY);
    }
}

} // namespace Sandbox
