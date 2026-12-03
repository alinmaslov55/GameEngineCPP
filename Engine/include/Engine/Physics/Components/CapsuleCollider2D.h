#ifndef PHYSICS_CAPSULECOLLIDER2D_H
#define PHYSICS_CAPSULECOLLIDER2D_H

#include "Engine/Physics/Components/Collider2D.h"
#include <glm/glm.hpp>

namespace Engine {

class CapsuleCollider2D final : public Collider2D {
public:
    CapsuleCollider2D();
    CapsuleCollider2D(float radius, const glm::vec2& c1 = { 0.0f, -0.25f }, const glm::vec2& c2 = { 0.0f, 0.25f }, bool isSensor = false,
                      uint64_t categoryBits = PhysicsLayer::Default, uint64_t maskBits = PhysicsLayer::All, int32_t groupIndex = 0);

    glm::vec2 Center1{ 0.0f, -0.25f };
    glm::vec2 Center2{ 0.0f, 0.25f };
    float Radius = 0.35f;

    void BuildShapeDefAndCreate(BodyHandle body, const Transform& transform, GameObject* go) override;
};

} // namespace Engine

#endif // PHYSICS_CAPSULECOLLIDER2D_H
