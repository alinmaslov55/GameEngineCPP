#include "Scripts/Runes/ShockwaveRuneStrategy.h"

#include "Scripts/Combat/CombatDamageHelper.h"
#include "Scripts/Combat/CombatMath.h"
#include "Scripts/Combat/KineticBowlingComponent.h"
#include "Scripts/Player/PlayerController.h"
#include "Scripts/Runes/ShockwaveRingComponent.h"

#include <Engine/Data/GameplayDefinitions.h>
#include <Engine/Renderer/SpriteRenderer.h>
#include <Engine/Scene/EntityPoolManager.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Prefab.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

namespace Sandbox {

void ShockwaveRuneStrategy::Cast(const RuneCastContext& ctx) const {
    ENGINE_TRACE_FUNC();
    const float r = ctx.Rune.Radius;
    const float rSq = r * r;
    constexpr float kShockwaveImpulse = 28.0f;
#ifndef NDEBUG
    uint32_t hitCount = 0u;
#endif

    for (Engine::GameObject* enemy : ctx.Scene.GetActiveEntitiesWithTag(Engine::EntityTag::Enemy)) {
        if (!enemy || enemy->IsPendingDestroy()) {
            continue;
        }
        const glm::vec3 ePos = enemy->GetTransform()->GetWorldPosition();
        const glm::vec2 delta{ ePos.x - ctx.Origin.x, ePos.z - ctx.Origin.z };
        const float distSq = glm::dot(delta, delta);
        if (distSq > rSq) {
            continue;
        }

        const glm::vec2 dir = SafeNormalizeXZ(delta);
        DamageEvent evt;
        evt.Amount = 15.0f;
        evt.Source = &ctx.Caster;
        evt.ImpulseXZ = dir * kShockwaveImpulse;
        evt.StunDuration = 0.35f;
        CombatDamage::Apply(enemy, evt);
        if (auto* bowling = enemy->GetComponent<KineticBowlingComponent>()) {
            bowling->Launch(0.6f);
        }
#ifndef NDEBUG
        ++hitCount;
#endif
    }

    constexpr const char* kRingPool = "pool_shockwave_ring";
    static Engine::Prefab s_RingPrefab([]() {
        nlohmann::json entityJson = {
            { "Name", "ShockwaveRing" },
            { "Components", {
                { "SpriteRenderer", nlohmann::json::object() }
            } }
        };
        return Engine::Prefab(std::move(entityJson));
    }());
    auto& poolMgr = ctx.Scene.GetPoolManager();
    if (poolMgr.GetPoolTotalCount(kRingPool) == 0u) {
        poolMgr.PrewarmPool(kRingPool, s_RingPrefab, 4u);
        ENGINE_DEBUG("ShockwaveRune: Prewarmed '{}' pool (count=4)", kRingPool);
    }
    auto* ringGo = poolMgr.AcquirePooled(kRingPool, s_RingPrefab, { ctx.Origin.x, 0.02f, ctx.Origin.z });
    if (!ringGo) {
        ENGINE_WARN("ShockwaveRune: Pool '{}' exhausted; falling back to CreateGameObject", kRingPool);
        ringGo = ctx.Scene.CreateGameObject("ShockwaveRing");
        ringGo->GetTransform()->position = { ctx.Origin.x, 0.02f, ctx.Origin.z };
    }
    auto* sr = ringGo->GetComponent<Engine::SpriteRenderer>();
    if (!sr) {
        sr = ringGo->AddComponent<Engine::SpriteRenderer>();
    }
    sr->SetBillboardMode(Engine::SpriteRenderer::BillboardMode::FlatGround);
    sr->SetColor({ 1.0f, 0.72f, 0.32f, 0.85f });
    sr->SetEmissive(1.2f);
    auto* ring = ringGo->GetComponent<ShockwaveRingComponent>();
    if (!ring) {
        ring = ringGo->AddComponent<ShockwaveRingComponent>();
    }
    ring->MaxRadius = r;
    ring->DurationSec = ctx.Rune.DurationSec;

    if (auto* pc = ctx.Caster.GetComponent<PlayerController>()) {
        pc->TriggerImpactFeedback(0.42f, { 0.0f, -0.25f });
    }
    ENGINE_DEBUG("ShockwaveRune: Cast completed (hits={}, radius={:.2f}) at ({:.2f}, {:.2f})",
        hitCount, r, ctx.Origin.x, ctx.Origin.z);
}

} // namespace Sandbox
