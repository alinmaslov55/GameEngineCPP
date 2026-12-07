#ifndef PHYSICS_INTERNAL_HELPERS_H
#define PHYSICS_INTERNAL_HELPERS_H

#include "Engine/Physics/Handles/BodyHandle.h"
#include "Engine/Physics/Handles/ShapeHandle.h"

#include <box2d/box2d.h>
#include <cstdint>

namespace Engine {
class Collider2D;
class Component;
class GameObject;
} // namespace Engine

namespace Engine::PhysicsDetail {

b2BodyId ToB2(BodyHandle h);
BodyHandle ToHandle(b2BodyId id);
b2ShapeId ToB2(ShapeHandle h);
ShapeHandle ToHandle(b2ShapeId id);

struct ColliderEventFlags {
    bool EnableSensorEvents = true;
    bool EnableHitEvents = false;
    bool EnableContactEvents = false;
};

void AssertPhysicsOwnerThread(const Component* comp, const char* operation) noexcept;
uint64_t ResolveEffectiveMaskBits(GameObject* go, uint64_t baseMaskBits) noexcept;
[[nodiscard]] ColliderEventFlags ResolveColliderEventFlags(const Collider2D* col, const GameObject* go) noexcept;
b2ShapeDef BuildDefaultColliderShapeDef(Collider2D* col, GameObject* go);

} // namespace Engine::PhysicsDetail

#endif // PHYSICS_INTERNAL_HELPERS_H
