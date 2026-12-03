#include "Scripts/Combat/CombatMath.h"

#include <glm/glm.hpp>

#include <cmath>

namespace Sandbox::CombatMath {

glm::vec2 SafeNormalizeXZ(const glm::vec2& v, const glm::vec2& fallback) noexcept {
    const float lenSq = glm::dot(v, v);
    if (!std::isfinite(lenSq) || lenSq <= 1e-8f) {
        return fallback;
    }
    return v / std::sqrt(lenSq);
}

glm::vec2 SafeNormalizeXZ(const glm::vec2& v,
                          float& outLength,
                          const glm::vec2& fallback) noexcept {
    const float lenSq = glm::dot(v, v);
    if (!std::isfinite(lenSq) || lenSq <= 1e-8f) {
        outLength = 0.0f;
        return fallback;
    }
    outLength = std::sqrt(lenSq);
    return v / outLength;
}

} // namespace Sandbox::CombatMath
