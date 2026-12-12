#include "Scripts/Deployables/FlarePegBehavior.h"

#include "Scripts/Utils/AudioCueHelper.h"
#include "Scripts/Combat/HealthComponent.h"

#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Physics/PhysicsLayer.h>
#include <Engine/Scene/Components/LightComponents.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>

namespace Sandbox {

void FlarePegBehavior::OnConfigure(Engine::GameObject& go, HealthComponent& /*health*/) {
    ENGINE_TRACE_FUNC();
    go.SetTag(Engine::EntityTag::SafeZoneBrazier);
    if (!go.GetComponent<Engine::BoxCollider2D>()) {
        auto* col = go.AddComponent<Engine::BoxCollider2D>();
        col->size = { 0.45f, 0.45f };
        col->CategoryBits = Engine::PhysicsLayer::Environment;
    }
    auto* light = go.GetComponent<Engine::PointLightComponent>();
    if (!light) {
        light = go.AddComponent<Engine::PointLightComponent>();
    }
    light->Color = { 1.0f, 0.78f, 0.36f };
    light->Intensity = 2.2f;
    light->Radius = LightRadius;
    light->Falloff = 1.6f;
    light->Priority = Engine::LightPriority::High_Tactical;
    light->Semantic = Engine::LightSemantic::SafeLifeline;
    light->CastShadows = true;

    Engine::SoundPlayParams igniteParams;
    igniteParams.Bus = Engine::AudioBus::SFX;
    igniteParams.Volume = 0.80f;
    igniteParams.SpatializedXZ = true;
    igniteParams.WorldPos = go.GetTransform()->GetWorldPosition();
    PlaySfxCue("assets/audio/sfx_fire_ignite.wav", igniteParams);
    ENGINE_INFO("Configured FlarePeg '{}' (lightRadius={:.2f}, lifetime={:.1f}s)",
                go.GetName(), LightRadius, RemainingLifetime);
}

void FlarePegBehavior::OnUpdate(Engine::GameObject& go, float dt) {
    RemainingLifetime -= dt;
    if (RemainingLifetime <= 0.0f) {
        if (auto* scene = go.GetScene()) {
            ENGINE_INFO("FlarePeg '{}' burned out; destroying", go.GetName());
            scene->DestroyGameObject(&go);
        } else {
            ENGINE_ERROR("FlarePeg '{}' expired without Scene", go.GetName());
        }
    }
}

} // namespace Sandbox
