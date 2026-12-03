#include "Engine/Physics/Components/CircleCollider2D.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Utils/Logger.h"
#include "../PhysicsInternalHelpers.h"

#include <algorithm>
#include <cmath>

namespace Engine {

using namespace PhysicsDetail;

CircleCollider2D::CircleCollider2D() {
    Restitution = 0.15f;
}

CircleCollider2D::CircleCollider2D(float radius, bool isSensor, const glm::vec2& offsetXZ,
                                   uint64_t categoryBits, uint64_t maskBits, int32_t groupIndex)
    : Collider2D(isSensor, categoryBits, maskBits, groupIndex),
      Radius(radius), OffsetXZ(offsetXZ) {
    Restitution = 0.15f;
}

void CircleCollider2D::BuildShapeDefAndCreate(BodyHandle body, const Transform& transform, GameObject* go) {
    b2BodyId bodyId = ToB2(body);
    const glm::vec3 worldScale = transform.GetWorldScale();
    const float scaleX = std::isfinite(worldScale.x) ? std::abs(worldScale.x) : 1.0f;
    const float scaleZ = std::isfinite(worldScale.z) ? std::abs(worldScale.z) : 1.0f;
    const float scaleFactor = std::max(scaleX, scaleZ);
    const float safeRadius = std::isfinite(Radius) ? std::abs(Radius) : 0.5f;
    const float safeOffX = std::isfinite(OffsetXZ.x) ? OffsetXZ.x : 0.0f;
    const float safeOffY = std::isfinite(OffsetXZ.y) ? OffsetXZ.y : 0.0f;
    float effectiveRadius = std::clamp(safeRadius * scaleFactor, 0.001f, 1000.0f);
    b2Circle circle;
    circle.center = b2Vec2{ safeOffX * scaleX, safeOffY * scaleZ };
    circle.radius = effectiveRadius;

    if (!RuntimeShape.IsValid()) {
        b2ShapeDef shapeDef = BuildDefaultColliderShapeDef(this, go);
        b2ShapeId shapeId = b2CreateCircleShape(bodyId, &shapeDef, &circle);
        RuntimeShape = ToHandle(shapeId);
        ENGINE_CORE_DEBUG("CircleCollider2D '{}': Created circle shape (r={:.3f}, sensor={}, cat=0x{:x})",
                          go ? go->GetName() : "<unowned>", effectiveRadius, IsSensor, CategoryBits);
    } else {
        b2ShapeId shapeId = ToB2(RuntimeShape);
        b2Circle cur = b2Shape_GetCircle(shapeId);
        if (std::abs(cur.radius - effectiveRadius) > 1e-4f ||
            std::abs(cur.center.x - circle.center.x) > 1e-4f ||
            std::abs(cur.center.y - circle.center.y) > 1e-4f) {
            b2Shape_SetCircle(shapeId, &circle);
        }
    }
}

} // namespace Engine
