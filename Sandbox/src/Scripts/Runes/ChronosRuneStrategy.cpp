#include "Scripts/Runes/ChronosRuneStrategy.h"

#include "Scripts/Combat/KineticBowlingComponent.h"
#include "Scripts/Combat/StatusEffectsComponent.h"

#include <Engine/Data/GameplayDefinitions.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>

namespace Sandbox {

void ChronosRuneStrategy::Cast(const RuneCastContext& ctx) const {
    ENGINE_TRACE_FUNC();
    const float r = ctx.Rune.Radius;
    const float rSq = r * r;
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

        auto* status = enemy->GetComponent<StatusEffectsComponent>();
        if (!status) {
            status = enemy->AddComponent<StatusEffectsComponent>();
        }
        if (!status->OnStasisBurst) {
            status->OnStasisBurst = [](Engine::GameObject& target, const glm::vec2&) {
                if (auto* bowling = target.GetComponent<KineticBowlingComponent>()) {
                    bowling->Launch(0.6f);
                }
            };
        }
        status->ApplyStasis(ctx.Rune.DurationSec);
#ifndef NDEBUG
        ++affectedCount;
#endif
    }
    ENGINE_DEBUG("ChronosRune: Applied {:.2f}s stasis to {} enemies (radius={:.2f}) at ({:.2f}, {:.2f})",
        ctx.Rune.DurationSec, affectedCount, r, ctx.Origin.x, ctx.Origin.z);
}

} // namespace Sandbox
