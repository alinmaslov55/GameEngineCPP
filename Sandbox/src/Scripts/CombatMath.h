#ifndef SANDBOX_COMBAT_MATH_H
#define SANDBOX_COMBAT_MATH_H

#include <glm/glm.hpp>

#include <cmath>

namespace Sandbox::CombatMath {

/// @brief Safely normalizes an XZ direction vector, returning fallback if near-zero or non-finite.
[[nodiscard]] inline glm::vec2 SafeNormalizeXZ(const glm::vec2& v,
                                               const glm::vec2& fallback = { 1.0f, 0.0f }) noexcept {
    const float lenSq = glm::dot(v, v);
    if (!std::isfinite(lenSq) || lenSq <= 1e-8f) {
        return fallback;
    }
    return v / std::sqrt(lenSq);
}

/// @brief Safely normalizes an XZ direction vector and outputs its length (0 if fallback used).
[[nodiscard]] inline glm::vec2 SafeNormalizeXZ(const glm::vec2& v,
                                               float& outLength,
                                               const glm::vec2& fallback = { 1.0f, 0.0f }) noexcept {
    const float lenSq = glm::dot(v, v);
    if (!std::isfinite(lenSq) || lenSq <= 1e-8f) {
        outLength = 0.0f;
        return fallback;
    }
    outLength = std::sqrt(lenSq);
    return v / outLength;
}

} // namespace Sandbox::CombatMath

namespace Sandbox {
using CombatMath::SafeNormalizeXZ;
} // namespace Sandbox

#endif // SANDBOX_COMBAT_MATH_H
