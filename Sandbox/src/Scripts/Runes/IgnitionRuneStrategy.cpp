#include "Scripts/Runes/IgnitionRuneStrategy.h"

#include "Scripts/Combat/CombatDamageHelper.h"

#include <Engine/Data/GameplayDefinitions.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>

namespace Sandbox {

void IgnitionRuneStrategy::Cast(const RuneCastContext& ctx) const {
    ENGINE_TRACE_FUNC();
    const float r = ctx.Rune.Radius;
    const float rSq = r * r;
    ctx.Scene.IgniteAtXZ({ ctx.Origin.x, ctx.Origin.z }, r);
#ifndef NDEBUG
    uint32_t affectedCount = 0u;
#endif

    for (Engine::GameObject* enemy : ctx.Scene.GetActiveEntitiesWithTag(Engine::EntityTag::Enemy)) {
        if (!enemy || enemy->IsPendingDestroy()) {
            continue;
        }
        const glm::vec3 ePos = enemy->GetTransform()->GetWorldPosition();
        const float dx = ePos.x - ctx.Origin.x;
        const float dz = ePos.z - ctx.Origin.z;
        if ((dx * dx + dz * dz) > rSq) {
            continue;
        }

        DamageEvent evt;
        evt.Amount = 10.0f;
        evt.Source = &ctx.Caster;
        evt.IsFire = true;
        StatusApplication status;
        status.BurnDurationSec = ctx.Rune.DurationSec;
        status.BurnDPS = 12.0f;
        CombatDamage::Apply(enemy, evt, status);
#ifndef NDEBUG
        ++affectedCount;
#endif
    }
    ENGINE_DEBUG("IgnitionRune: Ignited ground & burned {} enemies (radius={:.2f}, duration={:.2f}s) at ({:.2f}, {:.2f})",
        affectedCount, r, ctx.Rune.DurationSec, ctx.Origin.x, ctx.Origin.z);
}

} // namespace Sandbox
