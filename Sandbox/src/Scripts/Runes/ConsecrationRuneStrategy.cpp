#include "Scripts/Runes/ConsecrationRuneStrategy.h"

#include "Scripts/Runes/ConsecrationZoneComponent.h"

#include <Engine/Data/GameplayDefinitions.h>
#include <Engine/Renderer/SpriteRenderer.h>
#include <Engine/Scene/Components/LightComponents.h>
#include <Engine/Scene/EntityPoolManager.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Prefab.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>
#include <nlohmann/json.hpp>

namespace Sandbox {

void ConsecrationRuneStrategy::Cast(const RuneCastContext& ctx) const {
    ENGINE_TRACE_FUNC();
    constexpr const char* kZonePool = "pool_consecration_zone";
    static Engine::Prefab s_ZonePrefab([]() {
        nlohmann::json entityJson = {
            { "Name", "ConsecrationZone" },
            { "Components", {
                { "SpriteRenderer", nlohmann::json::object() }
            } }
        };
        return Engine::Prefab(std::move(entityJson));
    }());
    auto& poolMgr = ctx.Scene.GetPoolManager();
    if (poolMgr.GetPoolTotalCount(kZonePool) == 0u) {
        poolMgr.PrewarmPool(kZonePool, s_ZonePrefab, 2u);
        ENGINE_DEBUG("ConsecrationRune: Prewarmed '{}' pool (count=2)", kZonePool);
    }
    auto* zoneGo = poolMgr.AcquirePooled(kZonePool, s_ZonePrefab, { ctx.Origin.x, 0.02f, ctx.Origin.z });
    if (!zoneGo) {
        ENGINE_WARN("ConsecrationRune: Pool '{}' exhausted; falling back to CreateGameObject", kZonePool);
        zoneGo = ctx.Scene.CreateGameObject("ConsecrationZone");
        zoneGo->GetTransform()->position = { ctx.Origin.x, 0.02f, ctx.Origin.z };
    }
    zoneGo->SetTag(Engine::EntityTag::SafeZoneBrazier);
    zoneGo->GetTransform()->scale = { ctx.Rune.Radius * 2.0f, ctx.Rune.Radius * 2.0f, 1.0f };
    auto* sr = zoneGo->GetComponent<Engine::SpriteRenderer>();
    if (!sr) {
        sr = zoneGo->AddComponent<Engine::SpriteRenderer>();
    }
    sr->SetBillboardMode(Engine::SpriteRenderer::BillboardMode::FlatGround);
    sr->SetColor({ 1.0f, 0.86f, 0.38f, 0.32f });
    sr->SetEmissive(0.75f);
    auto* light = zoneGo->GetComponent<Engine::PointLightComponent>();
    if (!light) {
        light = zoneGo->AddComponent<Engine::PointLightComponent>();
    }
    light->Color = { 1.0f, 0.84f, 0.36f };
    light->Intensity = 2.1f;
    light->Radius = ctx.Rune.Radius;
    light->Falloff = 1.6f;
    light->Priority = Engine::LightPriority::High_Tactical;
    light->Semantic = Engine::LightSemantic::SafeLifeline;
    auto* zone = zoneGo->GetComponent<ConsecrationZoneComponent>();
    if (!zone) {
        zone = zoneGo->AddComponent<ConsecrationZoneComponent>();
    }
    zone->Radius = ctx.Rune.Radius;
    zone->DurationSec = ctx.Rune.DurationSec;
    ENGINE_DEBUG("ConsecrationRune: Spawned zone at ({:.2f}, {:.2f}), radius={:.2f}, duration={:.2f}s",
        ctx.Origin.x, ctx.Origin.z, ctx.Rune.Radius, ctx.Rune.DurationSec);
}

} // namespace Sandbox
