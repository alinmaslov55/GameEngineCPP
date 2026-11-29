#ifndef SANDBOX_ENEMY_ARCHETYPES_H
#define SANDBOX_ENEMY_ARCHETYPES_H

#include "Scripts/CombatDamageHelper.h"
#include "Scripts/PickupComponent.h"
#include "Scripts/TorchComponent.h"

#include <Engine/AI/Ballistics.h>
#include <Engine/Core/Time.h>
#include <Engine/Data/GameplayDefinitions.h>
#include <Engine/Physics/PhysicsComponents.h>
#include <Engine/Renderer/SpriteRenderer.h>
#include <Engine/Scene/EntityTag.h>
#include <Engine/Scene/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/Transform.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Sandbox {

struct EnemyWindupSpec {
    float DurationSec = 0.25f;
    Engine::SpriteRenderer::FlashMode Flash = Engine::SpriteRenderer::FlashMode::PureWhite;
};

struct EnemyAttackCallbacks {
    void* UserData = nullptr;
    void (*ApplyHit)(void* userData, Engine::GameObject* target, bool siphonFuel, bool checkMeleeRange) = nullptr;
    void (*SpawnLanding)(void* userData, const glm::vec2& spotXZ) = nullptr;
    void (*TransitionToChase)(void* userData) = nullptr;
};

struct CombatFrameCache {
    static constexpr float kCellSize = 2.0f;

    Engine::GameObject* Player = nullptr;
    std::vector<std::pair<Engine::GameObject*, glm::vec2>> Structures;
    std::vector<std::pair<Engine::GameObject*, glm::vec2>> Enemies;
    std::unordered_map<uint64_t, std::vector<uint32_t>> EnemyGrid;

    static CombatFrameCache& Get(const Engine::Scene& scene) {
        thread_local CombatFrameCache s_Cache;
        s_Cache.RefreshIfNeeded(scene);
        return s_Cache;
    }

    void QueryNearbyEnemies(const Engine::GameObject* self,
                            const glm::vec2& selfXZ,
                            float radius,
                            std::vector<glm::vec2>& outNeighbors) const {
        const float rSq = radius * radius;
        const int32_t minCX = static_cast<int32_t>(std::floor((selfXZ.x - radius) / kCellSize));
        const int32_t maxCX = static_cast<int32_t>(std::floor((selfXZ.x + radius) / kCellSize));
        const int32_t minCZ = static_cast<int32_t>(std::floor((selfXZ.y - radius) / kCellSize));
        const int32_t maxCZ = static_cast<int32_t>(std::floor((selfXZ.y + radius) / kCellSize));

        for (int32_t cz = minCZ; cz <= maxCZ; ++cz) {
            for (int32_t cx = minCX; cx <= maxCX; ++cx) {
                const auto it = EnemyGrid.find(Engine::Scene::GetCellKey(cx, cz));
                if (it == EnemyGrid.end()) {
                    continue;
                }
                for (uint32_t idx : it->second) {
                    const auto& [go, posXZ] = Enemies[idx];
                    if (go == self) {
                        continue;
                    }
                    const glm::vec2 d = posXZ - selfXZ;
                    if (glm::dot(d, d) <= rSq) {
                        outNeighbors.push_back(posXZ);
                    }
                }
            }
        }
    }

private:
    const Engine::Scene* m_LastScene = nullptr;
    uint64_t m_LastFrameTick = ~0ULL;
    uint64_t m_LastTimeFrame = ~0ULL;
    size_t m_LastEntityCount = ~size_t(0);

    void RefreshIfNeeded(const Engine::Scene& scene) {
        const uint64_t tick = scene.GetFrameTick();
        const uint64_t timeFrame = Engine::Time::GetFrameCount();
        const size_t entityCount = scene.GetGameObjects().size();
        if (m_LastScene == &scene &&
            m_LastFrameTick == tick &&
            m_LastTimeFrame == timeFrame &&
            m_LastEntityCount == entityCount) {
            return;
        }
        m_LastScene = &scene;
        m_LastFrameTick = tick;
        m_LastTimeFrame = timeFrame;
        m_LastEntityCount = entityCount;

        const auto players = scene.GetActiveEntitiesWithTag(Engine::EntityTag::Player);
        Player = players.empty() ? nullptr : players.front();

        Structures.clear();
        auto appendTag = [&](Engine::EntityTag tag) {
            for (Engine::GameObject* go : scene.GetActiveEntitiesWithTag(tag)) {
                if (go && !go->IsPendingDestroy() && go->GetTransform()) {
                    const glm::vec3 p = go->GetTransform()->GetWorldPosition();
                    Structures.emplace_back(go, glm::vec2(p.x, p.z));
                }
            }
        };
        appendTag(Engine::EntityTag::TacticalStructure);
        appendTag(Engine::EntityTag::SafeZoneBrazier);

        Enemies.clear();
        for (auto& [key, bucket] : EnemyGrid) {
            (void)key;
            bucket.clear();
        }
        for (Engine::GameObject* go : scene.GetActiveEntitiesWithTag(Engine::EntityTag::Enemy)) {
            if (!go || go->IsPendingDestroy() || !go->GetTransform()) {
                continue;
            }
            const glm::vec3 p = go->GetTransform()->GetWorldPosition();
            const glm::vec2 posXZ(p.x, p.z);
            const uint32_t idx = static_cast<uint32_t>(Enemies.size());
            Enemies.emplace_back(go, posXZ);
            const int32_t cx = static_cast<int32_t>(std::floor(posXZ.x / kCellSize));
            const int32_t cz = static_cast<int32_t>(std::floor(posXZ.y / kCellSize));
            EnemyGrid[Engine::Scene::GetCellKey(cx, cz)].push_back(idx);
        }
    }
};

struct EnemyAttackContext {
    Engine::GameObject& Self;
    Engine::Scene& Scene;
    Engine::Rigidbody2D* Rb = nullptr;
    const Engine::EnemyDefinition& Stats;

    float AttackRange = 1.45f;
    float HopRange = 5.5f;
    float LungeRange = 5.0f;
    float HopCooldown = 2.8f;
    float LungeCooldown = 3.5f;
    float WispDartCooldown = 3.2f;

    float& StateTimer;
    float& AttackCooldown;
    float& SpecialCooldown;
    bool& IsAirborneHop;
    glm::vec2& LandingSpotXZ;

    EnemyAttackCallbacks Callbacks{};

    void ApplyHit(Engine::GameObject* target, bool siphonFuel, bool checkMeleeRange) const {
        if (Callbacks.ApplyHit) Callbacks.ApplyHit(Callbacks.UserData, target, siphonFuel, checkMeleeRange);
    }
    void SpawnLanding(const glm::vec2& spotXZ) const {
        if (Callbacks.SpawnLanding) Callbacks.SpawnLanding(Callbacks.UserData, spotXZ);
    }
    void TransitionToChase() const {
        if (Callbacks.TransitionToChase) Callbacks.TransitionToChase(Callbacks.UserData);
    }
};

/// @brief Non-Component strategy interface encapsulating per-archetype enemy behaviors (0 ComponentMask128 bits).
class IEnemyArchetype {
public:
    virtual ~IEnemyArchetype() = default;

    [[nodiscard]] virtual const char* GetTexturePath() const noexcept = 0;
    [[nodiscard]] virtual EnemyWindupSpec GetWindupSpec() const noexcept { return {}; }

    [[nodiscard]] virtual Engine::GameObject* SelectTarget(Engine::Scene& scene,
                                                           const glm::vec3& /*selfPos*/) const {
        return CombatFrameCache::Get(scene).Player;
    }

    [[nodiscard]] virtual float GetOrbitRadius() const noexcept { return 0.0f; }
    [[nodiscard]] virtual bool ShouldStartSpecial(float /*dist*/, float /*specialCooldown*/) const noexcept {
        return false;
    }

    [[nodiscard]] virtual glm::vec2 ModifyChaseTarget(Engine::Scene& /*scene*/,
                                                      const glm::vec2& /*selfXZ*/,
                                                      const glm::vec2& targetXZ,
                                                      float /*dist*/) const {
        return targetXZ;
    }

    virtual void OnEnterAttack(EnemyAttackContext& ctx,
                               Engine::GameObject* target,
                               const glm::vec2& /*selfXZ*/,
                               const glm::vec2& /*targetXZ*/) const {
        ctx.StateTimer = 0.20f;
        ctx.AttackCooldown = 1.0f;
        ctx.ApplyHit(target, false, true);
    }

    virtual void OnUpdateAttack(EnemyAttackContext& ctx, float /*dt*/) const {
        if (ctx.StateTimer <= 0.0f) {
            ctx.TransitionToChase();
        }
    }

    virtual void OnKilled(Engine::Scene& scene, const glm::vec3& origin) const {
        PickupComponent::SpawnPickup(scene, PickupKind::AshEmber, origin, { 0.8f, 0.5f }, 4.8f);
    }
};

class GhoulArchetype final : public IEnemyArchetype {
public:
    [[nodiscard]] const char* GetTexturePath() const noexcept override {
        return "assets/diorama/ghoul.png";
    }
};

class ThrallArchetype final : public IEnemyArchetype {
public:
    [[nodiscard]] const char* GetTexturePath() const noexcept override {
        return "assets/diorama/thrall.png";
    }

    [[nodiscard]] Engine::GameObject* SelectTarget(Engine::Scene& scene,
                                                   const glm::vec3& selfPos) const override {
        const auto& cache = CombatFrameCache::Get(scene);
        Engine::GameObject* closestStruct = nullptr;
        float bestDistSq = 4.5f * 4.5f;
        for (const auto& [go, posXZ] : cache.Structures) {
            if (!go || go->IsPendingDestroy()) {
                continue;
            }
            const float dx = posXZ.x - selfPos.x;
            const float dz = posXZ.y - selfPos.z;
            const float dSq = dx * dx + dz * dz;
            if (dSq < bestDistSq) {
                bestDistSq = dSq;
                closestStruct = go;
            }
        }
        return closestStruct ? closestStruct : cache.Player;
    }
};

class JiangshiArchetype final : public IEnemyArchetype {
public:
    [[nodiscard]] const char* GetTexturePath() const noexcept override {
        return "assets/diorama/jiangshi.png";
    }

    [[nodiscard]] EnemyWindupSpec GetWindupSpec() const noexcept override {
        return { 0.35f, Engine::SpriteRenderer::FlashMode::PureWhite };
    }

    [[nodiscard]] bool ShouldStartSpecial(float dist, float specialCooldown) const noexcept override {
        return specialCooldown <= 0.0f && dist <= 5.5f && dist >= 1.8f;
    }

    void OnEnterAttack(EnemyAttackContext& ctx,
                       Engine::GameObject* target,
                       const glm::vec2& selfXZ,
                       const glm::vec2& targetXZ) const override {
        glm::vec2 targetVel{ 0.0f };
        if (target) {
            if (auto* tRb = target->GetComponent<Engine::Rigidbody2D>()) {
                targetVel = tRb->GetVelocityXZ();
            }
        }
        const float flightDur = 0.65f;
        const float gravityY = ctx.Rb ? ctx.Rb->GravityY : -22.0f;
        const auto sol = Engine::Ballistics::SolveInterceptHopArc(
            selfXZ, targetXZ, targetVel, ctx.HopRange, flightDur, gravityY, 0.75f);

        ctx.LandingSpotXZ = sol.LandingSpotXZ;
        ctx.IsAirborneHop = true;
        ctx.StateTimer = flightDur;
        ctx.SpecialCooldown = ctx.HopCooldown;
        if (ctx.Rb) {
            ctx.Rb->LaunchVertical(sol.InitialVelocityY);
            ctx.Rb->SetVelocityXZ(sol.VelocityXZ);
        }
        ctx.SpawnLanding(sol.LandingSpotXZ);
    }

    void OnUpdateAttack(EnemyAttackContext& ctx, float /*dt*/) const override {
        if (ctx.IsAirborneHop) {
            if (ctx.StateTimer <= 0.0f ||
                (ctx.Rb && ctx.Rb->IsGrounded(ctx.Self.GetTransform()->position.y) && ctx.StateTimer < 0.50f)) {
                const glm::vec3 center = ctx.Self.GetTransform()->GetWorldPosition();
                constexpr float kSlamRadiusSq = 1.8f * 1.8f;
                if (auto* player = CombatFrameCache::Get(ctx.Scene).Player) {
                    const glm::vec3 pPos = player->GetTransform()->GetWorldPosition();
                    const float dx = pPos.x - center.x;
                    const float dz = pPos.z - center.z;
                    if ((dx * dx + dz * dz) <= kSlamRadiusSq) {
                        Sandbox::ApplyPlayerOrTargetDamage(player, &ctx.Self, ctx.Stats.Damage);
                    }
                }
                ctx.TransitionToChase();
            }
            return;
        }
        if (ctx.StateTimer <= 0.0f) {
            ctx.TransitionToChase();
        }
    }
};

class WispArchetype final : public IEnemyArchetype {
public:
    [[nodiscard]] const char* GetTexturePath() const noexcept override {
        return "assets/diorama/blight_wisp.png";
    }

    [[nodiscard]] EnemyWindupSpec GetWindupSpec() const noexcept override {
        return { 0.22f, Engine::SpriteRenderer::FlashMode::PureWhite };
    }

    [[nodiscard]] float GetOrbitRadius() const noexcept override { return 5.5f; }

    [[nodiscard]] bool ShouldStartSpecial(float dist, float specialCooldown) const noexcept override {
        return specialCooldown <= 0.0f && dist <= 7.0f;
    }

    void OnEnterAttack(EnemyAttackContext& ctx,
                       Engine::GameObject* target,
                       const glm::vec2& selfXZ,
                       const glm::vec2& targetXZ) const override {
        const glm::vec2 dir = Sandbox::SafeNormalizeXZ(targetXZ - selfXZ);
        ctx.StateTimer = 0.35f;
        ctx.SpecialCooldown = ctx.WispDartCooldown;
        if (ctx.Rb) {
            ctx.Rb->SetVelocityXZ(dir * (ctx.Stats.MoveSpeed * 1.85f));
        }
        ctx.ApplyHit(target, true, false);
    }
};

class WendigoArchetype final : public IEnemyArchetype {
public:
    [[nodiscard]] const char* GetTexturePath() const noexcept override {
        return "assets/diorama/wendigo.png";
    }

    [[nodiscard]] EnemyWindupSpec GetWindupSpec() const noexcept override {
        return { 0.45f, Engine::SpriteRenderer::FlashMode::CrimsonImpact };
    }

    [[nodiscard]] bool ShouldStartSpecial(float dist, float specialCooldown) const noexcept override {
        return specialCooldown <= 0.0f && dist <= 5.0f && dist >= 1.6f;
    }

    [[nodiscard]] glm::vec2 ModifyChaseTarget(Engine::Scene& scene,
                                              const glm::vec2& selfXZ,
                                              const glm::vec2& targetXZ,
                                              float dist) const override {
        if (dist <= 2.2f) {
            return targetXZ;
        }
        const auto illum = scene.EvaluateIlluminationAtXZ(selfXZ);
        if (!illum.IsInSafeLight(0.15f)) {
            return targetXZ;
        }
        const glm::vec2 toTarget = Sandbox::SafeNormalizeXZ(targetXZ - selfXZ);
        const glm::vec2 perp{ -toTarget.y, toTarget.x };
        const glm::vec2 probeA = selfXZ + perp * 3.0f;
        const glm::vec2 probeB = selfXZ - perp * 3.0f;
        const float lumA = scene.EvaluateIlluminationAtXZ(probeA).SafeIntensity;
        const float lumB = scene.EvaluateIlluminationAtXZ(probeB).SafeIntensity;
        return (lumA <= lumB) ? probeA : probeB;
    }

    void OnEnterAttack(EnemyAttackContext& ctx,
                       Engine::GameObject* target,
                       const glm::vec2& selfXZ,
                       const glm::vec2& targetXZ) const override {
        const glm::vec2 dir = Sandbox::SafeNormalizeXZ(targetXZ - selfXZ);
        ctx.StateTimer = 0.30f;
        ctx.SpecialCooldown = ctx.LungeCooldown;
        if (ctx.Rb) {
            ctx.Rb->SetVelocityXZ(dir * 14.0f);
        }
        ctx.ApplyHit(target, false, false);
    }

    void OnKilled(Engine::Scene& scene, const glm::vec3& origin) const override {
        for (int i = 0; i < 5; ++i) {
            const float angle = 1.256637f * static_cast<float>(i);
            PickupComponent::SpawnPickup(
                scene, PickupKind::AshEmber, origin, { std::cos(angle) * 2.4f, std::sin(angle) * 2.4f }, 5.5f);
        }
        PickupComponent::SpawnPickup(scene, PickupKind::CrimsonBerry, origin, { 0.0f, 1.8f }, 6.0f);
    }
};

class EnemyArchetypeRegistry {
public:
    [[nodiscard]] static const IEnemyArchetype& Resolve(std::string_view enemyId,
                                                        std::string_view archetypeTag = {}) {
        static const GhoulArchetype s_Ghoul;
        static const ThrallArchetype s_Thrall;
        static const JiangshiArchetype s_Jiangshi;
        static const WispArchetype s_Wisp;
        static const WendigoArchetype s_Wendigo;

        static const std::unordered_map<std::string_view, const IEnemyArchetype*> kById = {
            { "enemy_ghoul", &s_Ghoul },
            { "enemy_thrall", &s_Thrall },
            { "enemy_jiangshi", &s_Jiangshi },
            { "enemy_wisp", &s_Wisp },
            { "enemy_wendigo", &s_Wendigo },
        };
        if (const auto it = kById.find(enemyId); it != kById.end()) {
            return *it->second;
        }
        if (archetypeTag == "Jumper") return s_Jiangshi;
        if (archetypeTag == "EliteStalker") return s_Wendigo;
        return s_Ghoul;
    }
};

} // namespace Sandbox

#endif // SANDBOX_ENEMY_ARCHETYPES_H
