#include "Engine/Physics/Components/CapsuleCollider2D.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Utils/Logger.h"
#include "../PhysicsInternalHelpers.h"

#include <algorithm>
#include <cmath>

namespace Engine {

using namespace PhysicsDetail;

CapsuleCollider2D::CapsuleCollider2D() {
    Restitution = 0.15f;
}

CapsuleCollider2D::CapsuleCollider2D(float radius, const glm::vec2& c1, const glm::vec2& c2, bool isSensor,
                                     uint64_t categoryBits, uint64_t maskBits, int32_t groupIndex)
    : Collider2D(isSensor, categoryBits, maskBits, groupIndex),
      Center1(c1), Center2(c2), Radius(radius) {
    Restitution = 0.15f;
}

void CapsuleCollider2D::BuildShapeDefAndCreate(BodyHandle body, const Transform& transform, GameObject* go) {
    ENGINE_CORE_TRACE_FUNC();
    b2BodyId bodyId = ToB2(body);
    if (!b2Body_IsValid(bodyId)) {
        ENGINE_CORE_ERROR("CapsuleCollider2D::BuildShapeDefAndCreate: Invalid Box2D body on '{}'",
                          go ? go->GetName() : "<unowned>");
        return;
    }

    const glm::vec3 worldScale = transform.GetWorldScale();
    if (!std::isfinite(worldScale.x) || !std::isfinite(worldScale.z) ||
        !std::isfinite(Center1.x) || !std::isfinite(Center1.y) ||
        !std::isfinite(Center2.x) || !std::isfinite(Center2.y) ||
        !std::isfinite(Radius)) {
        ENGINE_CORE_WARN("CapsuleCollider2D '{}': Sanitizing non-finite geometry parameters",
                         go ? go->GetName() : "<unowned>");
    }
    const float scaleX = std::isfinite(worldScale.x) ? std::abs(worldScale.x) : 1.0f;
    const float scaleZ = std::isfinite(worldScale.z) ? std::abs(worldScale.z) : 1.0f;
    const float scaleFactor = std::max(scaleX, scaleZ);
    const float safeC1X = std::isfinite(Center1.x) ? Center1.x : 0.0f;
    const float safeC1Y = std::isfinite(Center1.y) ? Center1.y : 0.0f;
    const float safeC2X = std::isfinite(Center2.x) ? Center2.x : 0.0f;
    const float safeC2Y = std::isfinite(Center2.y) ? Center2.y : 0.0f;
    const float safeRadius = std::isfinite(Radius) ? std::abs(Radius) : 0.5f;
    b2Capsule capsule;
    capsule.center1 = b2Vec2{ safeC1X * scaleX, safeC1Y * scaleZ };
    capsule.center2 = b2Vec2{ safeC2X * scaleX, safeC2Y * scaleZ };
    capsule.radius = std::clamp(safeRadius * scaleFactor, 0.001f, 1000.0f);

    const float dx = capsule.center2.x - capsule.center1.x;
    const float dy = capsule.center2.y - capsule.center1.y;
    const float halfLength = 0.5f * std::sqrt(dx * dx + dy * dy);
    const bool isDegenerate = !std::isfinite(halfLength) || halfLength <= 1e-5f;

    b2Circle fallbackCircle;
    fallbackCircle.center = b2Vec2{ 0.5f * (capsule.center1.x + capsule.center2.x),
                                    0.5f * (capsule.center1.y + capsule.center2.y) };
    fallbackCircle.radius = capsule.radius;

    if (RuntimeShape.IsValid()) {
        b2ShapeId shapeId = ToB2(RuntimeShape);
        if (!b2Shape_IsValid(shapeId)) {
            ENGINE_CORE_WARN("CapsuleCollider2D '{}': Existing RuntimeShape invalid; resetting for recreation",
                             go ? go->GetName() : "<unowned>");
            RuntimeShape.Reset();
        } else {
            const b2ShapeType existingType = b2Shape_GetType(shapeId);
            if ((isDegenerate && existingType != b2_circleShape) ||
                (!isDegenerate && halfLength > 1e-3f && existingType == b2_circleShape)) {
                ENGINE_CORE_DEBUG("CapsuleCollider2D '{}': Recreating shape (degenerate={}, oldType={})",
                                  go ? go->GetName() : "<unowned>", isDegenerate, static_cast<int>(existingType));
                b2DestroyShape(shapeId, true);
                RuntimeShape.Reset();
            }
        }
    }

    if (!RuntimeShape.IsValid()) {
        if (isDegenerate) {
            ENGINE_CORE_WARN("CapsuleCollider2D '{}': Degenerate segment (halfLen={:.5f}); creating circle fallback",
                             go ? go->GetName() : "<unowned>", halfLength);
        }
        b2ShapeDef shapeDef = BuildDefaultColliderShapeDef(this, go);
        b2ShapeId shapeId = isDegenerate
            ? b2CreateCircleShape(bodyId, &shapeDef, &fallbackCircle)
            : b2CreateCapsuleShape(bodyId, &shapeDef, &capsule);
        if (!b2Shape_IsValid(shapeId)) {
            ENGINE_CORE_ERROR("CapsuleCollider2D '{}': Failed to create Box2D {} shape",
                              go ? go->GetName() : "<unowned>", isDegenerate ? "circle-fallback" : "capsule");
            RuntimeShape.Reset();
            return;
        }
        RuntimeShape = ToHandle(shapeId);
        ENGINE_CORE_DEBUG("CapsuleCollider2D '{}': Created {} shape (r={:.3f}, sensor={}, cat=0x{:x})",
                          go ? go->GetName() : "<unowned>",
                          (b2Shape_GetType(shapeId) == b2_circleShape) ? "circle-fallback" : "capsule",
                          capsule.radius, IsSensor, CategoryBits);
    } else {
        b2ShapeId shapeId = ToB2(RuntimeShape);
        const b2ShapeType existingType = b2Shape_GetType(shapeId);
        if (existingType == b2_circleShape) {
            b2Circle cur = b2Shape_GetCircle(shapeId);
            if (std::abs(cur.radius - fallbackCircle.radius) > 1e-4f ||
                std::abs(cur.center.x - fallbackCircle.center.x) > 1e-4f ||
                std::abs(cur.center.y - fallbackCircle.center.y) > 1e-4f) {
                b2Shape_SetCircle(shapeId, &fallbackCircle);
                ENGINE_CORE_TRACE("CapsuleCollider2D '{}': Updated fallback circle shape (r={:.3f})",
                                  go ? go->GetName() : "<unowned>", fallbackCircle.radius);
            }
        } else {
            b2Capsule cur = b2Shape_GetCapsule(shapeId);
            if (std::abs(cur.radius - capsule.radius) > 1e-4f ||
                std::abs(cur.center1.x - capsule.center1.x) > 1e-4f ||
                std::abs(cur.center1.y - capsule.center1.y) > 1e-4f ||
                std::abs(cur.center2.x - capsule.center2.x) > 1e-4f ||
                std::abs(cur.center2.y - capsule.center2.y) > 1e-4f) {
                b2Shape_SetCapsule(shapeId, &capsule);
                ENGINE_CORE_TRACE("CapsuleCollider2D '{}': Updated capsule shape (r={:.3f})",
                                  go ? go->GetName() : "<unowned>", capsule.radius);
            }
        }
    }
}

} // namespace Engine
