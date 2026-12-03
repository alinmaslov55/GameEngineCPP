#ifndef SANDBOX_COMBAT_MATH_H
#define SANDBOX_COMBAT_MATH_H

#include <glm/vec2.hpp>

namespace Sandbox::CombatMath {

/// @brief Safely normalizes an XZ direction vector, returning fallback if near-zero or non-finite.
[[nodiscard]] glm::vec2 SafeNormalizeXZ(const glm::vec2& v,
                                        const glm::vec2& fallback = { 1.0f, 0.0f }) noexcept;

/// @brief Safely normalizes an XZ direction vector and outputs its length (0 if fallback used).
[[nodiscard]] glm::vec2 SafeNormalizeXZ(const glm::vec2& v,
                                        float& outLength,
                                        const glm::vec2& fallback = { 1.0f, 0.0f }) noexcept;

} // namespace Sandbox::CombatMath

namespace Sandbox {
using CombatMath::SafeNormalizeXZ;
} // namespace Sandbox

#endif // SANDBOX_COMBAT_MATH_H
