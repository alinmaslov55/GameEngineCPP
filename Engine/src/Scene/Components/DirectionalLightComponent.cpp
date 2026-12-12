#include "Engine/Scene/Components/DirectionalLightComponent.h"
#include "Engine/Utils/Logger.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace Engine {

glm::vec3 DirectionalLightComponent::GetLightDirection() const {
    const float elevRad = glm::radians(std::clamp(ElevationDegrees, 5.0f, 89.0f));
    const float azimRad = glm::radians(AzimuthDegrees);
    const float cosElev = std::cos(elevRad);

    const glm::vec3 dir = {
        -std::sin(azimRad) * cosElev,
        -std::sin(elevRad),
        -std::cos(azimRad) * cosElev
    };
    return glm::normalize(dir);
}

glm::vec3 DirectionalLightComponent::GetSunRightXZ() const {
    const glm::vec3 dir = GetLightDirection();
    const glm::vec3 horiz = { dir.x, 0.0f, dir.z };
    const float lenSq = glm::dot(horiz, horiz);
    if (lenSq < 1e-6f) {
        return { 1.0f, 0.0f, 0.0f };
    }
    const glm::vec3 forwardXZ = horiz / std::sqrt(lenSq);
    return glm::normalize(glm::cross(forwardXZ, glm::vec3(0.0f, 1.0f, 0.0f)));
}

glm::mat4 DirectionalLightComponent::ComputeLightSpaceMatrix(const glm::vec3& focusPoint,
                                                             float orthoRadius,
                                                             uint32_t shadowMapResolution) const {
    if (!std::isfinite(focusPoint.x) || !std::isfinite(focusPoint.y) || !std::isfinite(focusPoint.z) ||
        orthoRadius <= 0.0f || shadowMapResolution == 0u) {
        ENGINE_CORE_WARN("DirectionalLightComponent::ComputeLightSpaceMatrix: Invalid parameters (focus=({:.2f}, {:.2f}, {:.2f}), radius={:.2f}, res={})",
                         focusPoint.x, focusPoint.y, focusPoint.z, orthoRadius, shadowMapResolution);
    }
    const float safeRadius = std::max(2.0f, orthoRadius);
    const uint32_t safeRes = std::max(64u, shadowMapResolution);
    const glm::vec3 lightDir = GetLightDirection();

    const glm::vec3 upHint = (std::abs(lightDir.y) > 0.98f)
        ? glm::vec3(0.0f, 0.0f, -1.0f)
        : glm::vec3(0.0f, 1.0f, 0.0f);

    // Construct stabilized light basis around the origin first, then snap focusPoint in light XY
    const glm::mat4 basisView = glm::lookAt(-lightDir * 40.0f, glm::vec3(0.0f), upHint);
    glm::vec4 lightSpaceFocus = basisView * glm::vec4(focusPoint, 1.0f);

    const float worldUnitsPerTexel = (2.0f * safeRadius) / static_cast<float>(safeRes);
    lightSpaceFocus.x = std::floor(lightSpaceFocus.x / worldUnitsPerTexel) * worldUnitsPerTexel;
    lightSpaceFocus.y = std::floor(lightSpaceFocus.y / worldUnitsPerTexel) * worldUnitsPerTexel;

    const glm::vec3 snappedWorldFocus = glm::vec3(glm::inverse(basisView) * lightSpaceFocus);
    const glm::mat4 lightView = glm::lookAt(snappedWorldFocus - lightDir * 40.0f, snappedWorldFocus, upHint);
    const glm::mat4 lightProj = glm::ortho(-safeRadius, safeRadius, -safeRadius, safeRadius, 1.0f, 90.0f);
    return lightProj * lightView;
}

} // namespace Engine
