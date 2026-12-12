#include "Engine/Physics/Components/BoxCollider2D.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Utils/Logger.h"
#include "../PhysicsInternalHelpers.h"

#include <algorithm>
#include <cmath>

namespace Engine {

using namespace PhysicsDetail;

BoxCollider2D::BoxCollider2D(const glm::vec2& boxSize, bool isSensor, const glm::vec2& boxOffset,
                             uint64_t categoryBits, uint64_t maskBits, int32_t groupIndex)
    : Collider2D(isSensor, categoryBits, maskBits, groupIndex),
      size(boxSize), offset(boxOffset) {}

void BoxCollider2D::BuildShapeDefAndCreate(BodyHandle body, const Transform& transform, GameObject* go) {
    ENGINE_CORE_TRACE_FUNC();
    b2BodyId bodyId = ToB2(body);
    if (!b2Body_IsValid(bodyId)) {
        ENGINE_CORE_ERROR("BoxCollider2D::BuildShapeDefAndCreate: Invalid Box2D body on '{}'",
                          go ? go->GetName() : "<unowned>");
        return;
    }

    const glm::vec3 worldScale = transform.GetWorldScale();
    if (!std::isfinite(worldScale.x) || !std::isfinite(worldScale.z) ||
        !std::isfinite(offset.x) || !std::isfinite(offset.y) ||
        !std::isfinite(size.x) || !std::isfinite(size.y)) {
        ENGINE_CORE_WARN("BoxCollider2D '{}': Sanitizing non-finite scale/offset/size (scale=({}, {}), offset=({}, {}), size=({}, {}))",
                         go ? go->GetName() : "<unowned>",
                         worldScale.x, worldScale.z, offset.x, offset.y, size.x, size.y);
    }
    const float scaleX = std::isfinite(worldScale.x) ? std::abs(worldScale.x) : 1.0f;
    const float scaleZ = std::isfinite(worldScale.z) ? std::abs(worldScale.z) : 1.0f;
    const float safeOffX = std::isfinite(offset.x) ? offset.x : 0.0f;
    const float safeOffY = std::isfinite(offset.y) ? offset.y : 0.0f;
    const float safeSizeX = std::isfinite(size.x) ? std::abs(size.x) : 1.0f;
    const float safeSizeY = std::isfinite(size.y) ? std::abs(size.y) : 1.0f;
    b2Vec2 center = { safeOffX * scaleX, safeOffY * scaleZ };
    b2Rot rot = b2MakeRot(0.0f);
    float halfW = std::clamp(safeSizeX * scaleX * 0.5f, 0.001f, 1000.0f);
    float halfD = std::clamp(safeSizeY * scaleZ * 0.5f, 0.001f, 1000.0f);
    b2Polygon box = b2MakeOffsetBox(halfW, halfD, center, rot);

    if (!RuntimeShape.IsValid()) {
        b2ShapeDef shapeDef = BuildDefaultColliderShapeDef(this, go);
        b2ShapeId shapeId = b2CreatePolygonShape(bodyId, &shapeDef, &box);
        if (!b2Shape_IsValid(shapeId)) {
            ENGINE_CORE_ERROR("BoxCollider2D '{}': b2CreatePolygonShape returned invalid shape",
                              go ? go->GetName() : "<unowned>");
            RuntimeShape.Reset();
            return;
        }
        RuntimeShape = ToHandle(shapeId);
        ENGINE_CORE_DEBUG("BoxCollider2D '{}': Created polygon shape (halfW={:.3f}, halfD={:.3f}, sensor={}, cat=0x{:x})",
                          go ? go->GetName() : "<unowned>", halfW, halfD, IsSensor, CategoryBits);
    } else {
        b2ShapeId shapeId = ToB2(RuntimeShape);
        if (!b2Shape_IsValid(shapeId)) {
            ENGINE_CORE_ERROR("BoxCollider2D '{}': Existing RuntimeShape handle is invalid in Box2D",
                              go ? go->GetName() : "<unowned>");
            RuntimeShape.Reset();
            return;
        }
        b2Polygon cur = b2Shape_GetPolygon(shapeId);
        if (cur.count != box.count ||
            std::abs(cur.vertices[0].x - box.vertices[0].x) > 1e-4f ||
            std::abs(cur.vertices[0].y - box.vertices[0].y) > 1e-4f ||
            std::abs(cur.vertices[2].x - box.vertices[2].x) > 1e-4f ||
            std::abs(cur.vertices[2].y - box.vertices[2].y) > 1e-4f) {
            b2Shape_SetPolygon(shapeId, &box);
            ENGINE_CORE_TRACE("BoxCollider2D '{}': Updated polygon shape (halfW={:.3f}, halfD={:.3f})",
                              go ? go->GetName() : "<unowned>", halfW, halfD);
        }
    }
}

} // namespace Engine
