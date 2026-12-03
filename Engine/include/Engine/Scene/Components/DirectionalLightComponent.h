#ifndef SCENE_DIRECTIONALLIGHTCOMPONENT_H
#define SCENE_DIRECTIONALLIGHTCOMPONENT_H

#include "Engine/Scene/ECS/Component.h"

#include <cstdint>
#include <glm/glm.hpp>

namespace Engine {

class DirectionalLightComponent final : public Component {
public:
    float ElevationDegrees = 42.0f; // [10, 85] degrees above horizon
    float AzimuthDegrees = -38.0f;  // [-180, 180] horizontal sun direction

    glm::vec3 SunColor = { 1.0f, 0.92f, 0.76f };
    float SunIntensity = 1.05f;

    // Cool indigo-violet ambient sky/shadow fill (signature Cult of the Lamb shade)
    glm::vec3 AmbientColor = { 0.38f, 0.43f, 0.62f };
    float AmbientIntensity = 0.62f;

    bool CastShadows = true;
    float ShadowSoftness = 1.35f;
    float ShadowBias = 0.0018f;

    // Unit vector pointing FROM the sun TOWARD the ground scene
    glm::vec3 GetLightDirection() const;

    // Unit horizontal vector perpendicular to the sun's ground direction so 2.5D cutout
    // standees face the sun un-foreshortened during Pass 0 across all 360° azimuths
    glm::vec3 GetSunRightXZ() const;

    // Builds an orthographic Light ViewProjection matrix snapped to shadow-map texel increments
    // in light space so panning or following the player never shimmers shadow silhouette edges
    glm::mat4 ComputeLightSpaceMatrix(const glm::vec3& focusPoint,
                                      float orthoRadius,
                                      uint32_t shadowMapResolution) const;
};

} // namespace Engine

#endif // SCENE_DIRECTIONALLIGHTCOMPONENT_H
