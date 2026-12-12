#include "Engine/Math/Frustum.h"
#include "Engine/Utils/Logger.h"

#include <cmath>

namespace Engine {

Frustum Frustum::FromViewProjection(const glm::mat4& vp) noexcept {
    Frustum frustum;
    const glm::vec4 row0(vp[0][0], vp[1][0], vp[2][0], vp[3][0]);
    const glm::vec4 row1(vp[0][1], vp[1][1], vp[2][1], vp[3][1]);
    const glm::vec4 row2(vp[0][2], vp[1][2], vp[2][2], vp[3][2]);
    const glm::vec4 row3(vp[0][3], vp[1][3], vp[2][3], vp[3][3]);

    frustum.Planes[0] = NormalizePlane(row3 + row0); // Left
    frustum.Planes[1] = NormalizePlane(row3 - row0); // Right
    frustum.Planes[2] = NormalizePlane(row3 + row1); // Bottom
    frustum.Planes[3] = NormalizePlane(row3 - row1); // Top
    frustum.Planes[4] = NormalizePlane(row3 + row2); // Near
    frustum.Planes[5] = NormalizePlane(row3 - row2); // Far
    return frustum;
}

bool Frustum::IntersectsSphere(const glm::vec3& center, float radius) const noexcept {
    if (!std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z) ||
        !std::isfinite(radius)) {
        ENGINE_CORE_WARN("Frustum::IntersectsSphere: Non-finite input (center=({}, {}, {}), radius={})",
                         center.x, center.y, center.z, radius);
    }
    for (const auto& plane : Planes) {
        const float dist = plane.x * center.x + plane.y * center.y + plane.z * center.z + plane.w;
        if (dist < -radius) {
            return false;
        }
    }
    return true;
}

bool Frustum::IntersectsAABB(const glm::vec3& minBounds, const glm::vec3& maxBounds) const noexcept {
    if (!std::isfinite(minBounds.x) || !std::isfinite(minBounds.y) || !std::isfinite(minBounds.z) ||
        !std::isfinite(maxBounds.x) || !std::isfinite(maxBounds.y) || !std::isfinite(maxBounds.z)) {
        ENGINE_CORE_WARN("Frustum::IntersectsAABB: Non-finite bounds (min=({}, {}, {}), max=({}, {}, {}))",
                         minBounds.x, minBounds.y, minBounds.z, maxBounds.x, maxBounds.y, maxBounds.z);
    }
    for (const auto& plane : Planes) {
        const glm::vec3 pVertex{
            (plane.x >= 0.0f) ? maxBounds.x : minBounds.x,
            (plane.y >= 0.0f) ? maxBounds.y : minBounds.y,
            (plane.z >= 0.0f) ? maxBounds.z : minBounds.z
        };
        if (plane.x * pVertex.x + plane.y * pVertex.y + plane.z * pVertex.z + plane.w < 0.0f) {
            return false;
        }
    }
    return true;
}

glm::vec4 Frustum::NormalizePlane(const glm::vec4& plane) noexcept {
    const float len = std::sqrt(plane.x * plane.x + plane.y * plane.y + plane.z * plane.z);
    if (!std::isfinite(len)) {
        ENGINE_CORE_WARN("Frustum::NormalizePlane: Non-finite plane normal ({}, {}, {}, {})",
                         plane.x, plane.y, plane.z, plane.w);
    }
    return (len > 1e-6f) ? (plane / len) : plane;
}

} // namespace Engine
