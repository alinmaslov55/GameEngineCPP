#include "Scripts/Combat/SplinterProjectileComponent.h"

#include "Scripts/Utils/AudioCueHelper.h"
#include "Scripts/Combat/CombatDamageHelper.h"
#include "Scripts/Combat/CombatMath.h"

#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Physics/PhysicsLayer.h>
#include <Engine/Scene/EntityPoolManager.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Prefab.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace Sandbox {

void SplinterProjectileComponent::SpawnBurst(Engine::Scene& scene,
                                             const glm::vec3& origin,
                                             const glm::vec2& impactDir,
                                             int count,
                                             float spreadRad) {
    ENGINE_TRACE_FUNC();
    ENGINE_DEBUG("Spawning splinter burst: count={}, origin=({:.2f}, {:.2f}, {:.2f}), spread={:.2f}rad",
                 count, origin.x, origin.y, origin.z, spreadRad);
    Engine::SoundPlayParams shatterParams;
    shatterParams.Bus = Engine::AudioBus::SFX;
    shatterParams.Volume = 0.95f;
    shatterParams.SpatializedXZ = true;
    shatterParams.WorldPos = origin;
    Sandbox::PlaySfxCue("assets/audio/sfx_barricade_shatter.wav", shatterParams);

    static std::shared_ptr<Engine::Prefab> s_SplinterPrefab;
    if (!s_SplinterPrefab) {
        nlohmann::json entityJson = {
            { "Name", "BarricadeSplinter" },
            { "Components", {
                { "Rigidbody2D", {
                    { "BodyType", static_cast<int>(Engine::Rigidbody2D::BodyType::Kinematic) },
                    { "IsBullet", true }
                } },
                { "CircleCollider2D", {
                    { "Radius", 0.22f },
                    { "IsSensor", true },
                    { "CategoryBits", Engine::PhysicsLayer::Projectile },
                    { "MaskBits", Engine::PhysicsLayer::Enemy }
                } }
            } }
        };
        s_SplinterPrefab = std::make_shared<Engine::Prefab>(std::move(entityJson));
    }

    constexpr const char* kPoolName = "pool_barricade_splinter";
    auto& poolMgr = scene.GetPoolManager();
    if (poolMgr.GetPoolTotalCount(kPoolName) == 0u) {
        ENGINE_DEBUG("Prewarming splinter pool '{}' (16 instances)", kPoolName);
        poolMgr.PrewarmPool(kPoolName, *s_SplinterPrefab, 16u);
    }

    const glm::vec2 baseDir = Sandbox::SafeNormalizeXZ(impactDir);
    const float baseAngle = std::atan2(baseDir.y, baseDir.x);
    const int clampedCount = std::clamp(count, 5, 7);
    for (int i = 0; i < clampedCount; ++i) {
        const float t = (clampedCount > 1)
            ? (static_cast<float>(i) / static_cast<float>(clampedCount - 1))
            : 0.5f;
        const float angle = baseAngle + (t - 0.5f) * 2.0f * spreadRad;
        const glm::vec2 dir{ std::cos(angle), std::sin(angle) };
        const glm::vec3 spawnPos{ origin.x + dir.x * 0.35f, 0.35f, origin.z + dir.y * 0.35f };

        Engine::GameObject* splinter = poolMgr.AcquirePooled(kPoolName, *s_SplinterPrefab, spawnPos);
        if (!splinter) {
            ENGINE_WARN("Splinter pool '{}' exhausted; falling back to CreateGameObject", kPoolName);
            splinter = scene.CreateGameObject("BarricadeSplinter");
            splinter->GetTransform()->position = spawnPos;
            auto* rb = splinter->AddComponent<Engine::Rigidbody2D>();
            rb->Type = Engine::Rigidbody2D::BodyType::Kinematic;
            rb->IsBullet = true;
            auto* col = splinter->AddComponent<Engine::CircleCollider2D>();
            col->Radius = 0.22f;
            col->IsSensor = true;
            col->CategoryBits = Engine::PhysicsLayer::Projectile;
            col->MaskBits = Engine::PhysicsLayer::Enemy;
        }

        splinter->SetTag(Engine::EntityTag::Projectile);
        splinter->SetLayer(Engine::EntityLayer::Projectile);

        auto* proj = splinter->GetComponent<SplinterProjectileComponent>();
        if (!proj) {
            proj = splinter->AddComponent<SplinterProjectileComponent>();
        }
        proj->ResetForSpawn(dir);
    }
}

void SplinterProjectileComponent::OnPoolAcquire() {
    ENGINE_TRACE_FUNC();
    ResetForSpawn({ 1.0f, 0.0f });
}

void SplinterProjectileComponent::OnPoolRelease() {
    ENGINE_TRACE_FUNC();
    m_HitCount = 0;
    m_HitUUIDs.fill(0);
}

void SplinterProjectileComponent::OnTriggerEnter2D(Engine::GameObject* other) {
    HandleHit(other);
}

void SplinterProjectileComponent::Update(float deltaTime) {
    if (!std::isfinite(deltaTime)) {
        ENGINE_WARN("SplinterProjectileComponent::Update received non-finite deltaTime");
        return;
    }
    if (deltaTime <= 0.0f) {
        return;
    }
    auto* go = GetGameObject();
    auto* transform = go ? go->GetTransform() : nullptr;
    auto* scene = go ? go->GetScene() : nullptr;
    if (!go || !transform || !scene) {
        ENGINE_WARN("SplinterProjectileComponent::Update missing GameObject, Transform, or Scene");
        return;
    }
    if (go->IsPendingDestroy()) {
        return;
    }

    Lifetime -= deltaTime;
    if (Lifetime <= 0.0f || RemainingPierces <= 0) {
        ENGINE_DEBUG("Splinter '{}' expired (lifetime={:.2f}, remainingPierces={})",
                     go->GetName(), Lifetime, RemainingPierces);
        ReleaseOrDestroy(*scene, *go);
        return;
    }

    const glm::vec2 dir = Sandbox::CombatMath::SafeNormalizeXZ(DirectionXZ);
    transform->position.x += dir.x * Speed * deltaTime;
    transform->position.z += dir.y * Speed * deltaTime;
    transform->SetDirty();

    if (auto* rb = go->GetComponent<Engine::Rigidbody2D>()) {
        if (rb->RuntimeBody.IsValid()) {
            rb->SetVelocityXZ(dir * Speed);
        }
    }
}

void SplinterProjectileComponent::ResetForSpawn(const glm::vec2& dir) noexcept {
    ENGINE_TRACE_FUNC();
    DirectionXZ = dir;
    Speed = 14.0f;
    Damage = 18.0f;
    KnockbackImpulse = 6.0f;
    Lifetime = 0.65f;
    RemainingPierces = 3;
    m_HitCount = 0;
    m_HitUUIDs.fill(0);
}

void SplinterProjectileComponent::ReleaseOrDestroy(Engine::Scene& scene, Engine::GameObject& go) {
    ENGINE_TRACE_FUNC();
    ENGINE_DEBUG("Splinter '{}' -> {}", go.GetName(), go.IsPooled() ? "ReleaseToPool" : "DestroyGameObject");
    if (go.IsPooled()) {
        scene.GetPoolManager().ReleaseToPool(&go);
    } else {
        scene.DestroyGameObject(&go);
    }
}

void SplinterProjectileComponent::HandleHit(Engine::GameObject* other) {
    auto* self = GetGameObject();
    if (!self || !other || other == self || other->IsPendingDestroy() || RemainingPierces <= 0) {
        return;
    }
    if (other->GetTag() != Engine::EntityTag::Enemy) {
        return;
    }
    const uint64_t uuid = other->GetUUID();
    for (uint8_t i = 0; i < m_HitCount; ++i) {
        if (m_HitUUIDs[i] == uuid) {
            return;
        }
    }
    if (m_HitCount < m_HitUUIDs.size()) {
        m_HitUUIDs[m_HitCount++] = uuid;
    } else {
        ENGINE_WARN("Splinter '{}' reached max tracked hit UUIDs ({})", self->GetName(), m_HitUUIDs.size());
        return;
    }

    const glm::vec2 dir = Sandbox::SafeNormalizeXZ(DirectionXZ);
    Sandbox::ApplyImpactDamage(other, self, Damage, 0.15f, dir * KnockbackImpulse, false);

    --RemainingPierces;
    ENGINE_DEBUG("Splinter '{}' hit enemy '{}' (dmg={:.1f}, remainingPierces={})",
                 self->GetName(), other->GetName(), Damage, RemainingPierces);
    if (RemainingPierces <= 0) {
        if (auto* scene = self->GetScene()) {
            ReleaseOrDestroy(*scene, *self);
        }
    }
}

} // namespace Sandbox
