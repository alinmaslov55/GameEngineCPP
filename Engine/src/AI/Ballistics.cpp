#include "Engine/AI/Ballistics.h"
#include "Engine/Utils/Logger.h"
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace Engine::Ballistics {

JumpArcSolution SolveInterceptHopArc(
    glm::vec2 jumperXZ, glm::vec2 targetXZ, glm::vec2 targetVelXZ,
    float maxHopRange, float flightDuration, float gravityY, float leadFactor) noexcept {
    ENGINE_CORE_TRACE_FUNC();
    JumpArcSolution solution{};

    if (!std::isfinite(jumperXZ.x) || !std::isfinite(jumperXZ.y) ||
        !std::isfinite(targetXZ.x) || !std::isfinite(targetXZ.y) ||
        !std::isfinite(targetVelXZ.x) || !std::isfinite(targetVelXZ.y) ||
        !std::isfinite(flightDuration) || flightDuration <= 0.0f ||
        !std::isfinite(maxHopRange) || maxHopRange <= 0.0f ||
        !std::isfinite(gravityY) || !std::isfinite(leadFactor)) {
        ENGINE_CORE_WARN("Ballistics::SolveInterceptHopArc: Invalid parameters (duration={}, maxHopRange={}, gravityY={}); returning zero arc",
                         flightDuration, maxHopRange, gravityY);
        solution.VelocityXZ = glm::vec2(0.0f);
        solution.LandingSpotXZ = (std::isfinite(jumperXZ.x) && std::isfinite(jumperXZ.y)) ? jumperXZ : glm::vec2(0.0f);
        solution.InitialVelocityY = 0.0f;
        solution.FlightDuration = 0.0f;
        solution.PeakHeight = 0.0f;
        return solution;
    }

    // Enforce valid positive flight time and downward gravity
    const float T = flightDuration;
    if (gravityY >= 0.0f) {
        ENGINE_CORE_WARN("Ballistics::SolveInterceptHopArc: Non-negative gravityY ({}), defaulting to -22.0", gravityY);
    }
    const float g_y = (gravityY < 0.0f) ? gravityY : -22.0f;

    // 1. Predict target position at intercept time: p_pred = p_target + lambda * v_target * T
    const glm::vec2 predictedTarget = targetXZ + targetVelXZ * (leadFactor * T);

    // 2. Compute hop vector and clamp to maxHopRange:
    // p_land = p_jumper + clampLength(p_pred - p_jumper, R_max)
    const glm::vec2 jumpVec = predictedTarget - jumperXZ;
    const float jumpDist = glm::length(jumpVec);

    glm::vec2 landingSpot = predictedTarget;
    if (maxHopRange > 0.0f && jumpDist > maxHopRange) {
        landingSpot = jumperXZ + (jumpVec / jumpDist) * maxHopRange;
        ENGINE_CORE_DEBUG("Ballistics::SolveInterceptHopArc: Clamped hop distance {:.3f} -> {:.3f}", jumpDist, maxHopRange);
    }

    // 3. Horizontal velocity: v_xz = (p_land - p_jumper) / T
    solution.VelocityXZ = (landingSpot - jumperXZ) / T;
    solution.LandingSpotXZ = landingSpot;
    solution.FlightDuration = T;

    // 4. Vertical launch velocity: v_y,0 = -0.5 * g_y * T
    solution.InitialVelocityY = -0.5f * g_y * T;

    // 5. Peak height: y_max = -0.125 * g_y * T^2
    solution.PeakHeight = -0.125f * g_y * (T * T);

    ENGINE_CORE_DEBUG("Ballistics::SolveInterceptHopArc: landing=({:.2f}, {:.2f}), velXZ=({:.2f}, {:.2f}), velY={:.2f}, peakY={:.2f}",
                      solution.LandingSpotXZ.x, solution.LandingSpotXZ.y,
                      solution.VelocityXZ.x, solution.VelocityXZ.y,
                      solution.InitialVelocityY, solution.PeakHeight);
    return solution;
}

} // namespace Engine::Ballistics
