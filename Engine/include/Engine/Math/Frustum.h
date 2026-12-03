#ifndef MATH_FRUSTUM_H
#define MATH_FRUSTUM_H

#include <array>
#include <glm/glm.hpp>

namespace Engine {

struct Frustum {
    // 6 inward-facing planes (Left, Right, Bottom, Top, Near, Far): (nx, ny, nz, d)
    std::array<glm::vec4, 6> Planes{};

    [[nodiscard]] static Frustum FromViewProjection(const glm::mat4& vp) noexcept;

    [[nodiscard]] bool IntersectsSphere(const glm::vec3& center, float radius) const noexcept;

    [[nodiscard]] bool IntersectsAABB(const glm::vec3& minBounds, const glm::vec3& maxBounds) const noexcept;

private:
    [[nodiscard]] static glm::vec4 NormalizePlane(const glm::vec4& plane) noexcept;
};

} // namespace Engine

#endif // MATH_FRUSTUM_H
