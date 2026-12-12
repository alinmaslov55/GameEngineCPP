#include "PhysicsInternalHelpers.h"

#include "Engine/Physics/Components/Collider2D.h"
#include "Engine/Physics/Components/Rigidbody2D.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Utils/Logger.h"

#include <cmath>

namespace Engine::PhysicsDetail {

b2BodyId ToB2(BodyHandle h) {
    return b2LoadBodyId(h.Value);
}

BodyHandle ToHandle(b2BodyId id) {
    return BodyHandle{ b2StoreBodyId(id) };
}

b2ShapeId ToB2(ShapeHandle h) {
    return b2LoadShapeId(h.Value);
}

ShapeHandle ToHandle(b2ShapeId id) {
    return ShapeHandle{ b2StoreShapeId(id) };
}

void AssertPhysicsOwnerThread([[maybe_unused]] const Component* comp,
                              [[maybe_unused]] const char* operation) noexcept {
#ifndef NDEBUG
    if (comp) {
        if (const auto* go = comp->GetGameObject()) {
            if (const auto* scene = go->GetScene()) {
                scene->AssertMainThreadAffinity(operation);
            }
        }
    }
#endif
}

uint64_t ResolveEffectiveMaskBits(GameObject* go, uint64_t baseMaskBits) noexcept {
    if (go) {
        if (const auto* rb2d = go->GetComponent<Rigidbody2D>(); rb2d && rb2d->IsAirbornePassThroughActive()) {
            return baseMaskBits & ~rb2d->AirbornePassThroughMask;
        }
    }
    return baseMaskBits;
}

ColliderEventFlags ResolveColliderEventFlags(const Collider2D* col, const GameObject* go) noexcept {
    const bool isDynamic = (go && go->HasDynamicRigidbody());
    const bool isSensor = (col && col->IsSensor);
    const bool wantHit = (col && col->EnableHitEvents);
    return ColliderEventFlags{
        .EnableSensorEvents = true,
        .EnableHitEvents = isDynamic && !isSensor && wantHit,
        .EnableContactEvents = isDynamic && !isSensor
    };
}

b2ShapeDef BuildDefaultColliderShapeDef(Collider2D* col, GameObject* go) {
    ENGINE_CORE_TRACE_FUNC();
    b2ShapeDef shapeDef = b2DefaultShapeDef();
    if (!col) {
        ENGINE_CORE_ERROR("BuildDefaultColliderShapeDef: null Collider2D on '{}'",
                          go ? go->GetName() : "<unowned>");
        return shapeDef;
    }
    if (!std::isfinite(col->Density) || col->Density < 0.0f ||
        !std::isfinite(col->Friction) || col->Friction < 0.0f ||
        !std::isfinite(col->Restitution) || col->Restitution < 0.0f) {
        ENGINE_CORE_WARN("BuildDefaultColliderShapeDef '{}': Clamping invalid material (density={}, friction={}, restitution={})",
                         go ? go->GetName() : "<unowned>", col->Density, col->Friction, col->Restitution);
    }
    shapeDef.density = (std::isfinite(col->Density) && col->Density >= 0.0f) ? col->Density : 0.0f;
    shapeDef.material.friction = (std::isfinite(col->Friction) && col->Friction >= 0.0f) ? col->Friction : 0.0f;
    shapeDef.material.restitution = (std::isfinite(col->Restitution) && col->Restitution >= 0.0f) ? col->Restitution : 0.0f;
    const ColliderEventFlags eventFlags = ResolveColliderEventFlags(col, go);
    shapeDef.isSensor = col->IsSensor;
    shapeDef.enableSensorEvents = eventFlags.EnableSensorEvents;
    shapeDef.enableHitEvents = eventFlags.EnableHitEvents;
    shapeDef.enableContactEvents = eventFlags.EnableContactEvents;
    shapeDef.userData = col;
    if (col->CategoryBits == PhysicsLayer::Default && go && go->GetLayer() != EntityLayer::Default) {
        col->CategoryBits = PhysicsLayer::FromEntityLayer(go->GetLayer());
        ENGINE_CORE_DEBUG("BuildDefaultColliderShapeDef '{}': Resolved CategoryBits 0x{:x} from EntityLayer {}",
                          go->GetName(), col->CategoryBits, static_cast<int>(go->GetLayer()));
    }
    shapeDef.filter.categoryBits = col->CategoryBits;
    shapeDef.filter.maskBits = ResolveEffectiveMaskBits(go, col->MaskBits);
    shapeDef.filter.groupIndex = col->GroupIndex;
    return shapeDef;
}

} // namespace Engine::PhysicsDetail
