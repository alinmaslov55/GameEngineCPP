#ifndef SCENE_WINDCOMPONENT_H
#define SCENE_WINDCOMPONENT_H

#include "Engine/Scene/ECS/Component.h"

#include <glm/glm.hpp>

namespace Engine {

class WindComponent final : public Component {
public:
    enum class Preset {
        GentleMeadowBreeze = 0,
        AutumnGusts = 1,
        RitualStorm = 2,
        StillAir = 3
    };

    bool Enabled = true;
    float DirectionDegrees = 25.0f;    // Wind travel direction on the XZ ground plane
    float Strength = 0.16f;            // Base horizontal top-edge sway amplitude (meters)
    float Speed = 2.15f;               // Primary wind oscillation angular speed (rad/s)
    float Gustiness = 0.55f;           // [0.0, 1.0] low-frequency gust envelope modulation
    float GustFrequency = 0.42f;       // Secondary gust envelope angular speed (rad/s)
    float SpatialWaveScale = 0.55f;    // Phase radians per meter across the clearing

    // Interactive Foliage Parting when dynamic colliders (Player / NPCs) brush past
    bool InteractiveRustle = true;
    float PlayerInteractionRadius = 1.25f;
    float PlayerPushStrength = 0.34f;

    void ApplyPreset(Preset preset);

    glm::vec2 GetWindDirectionXZ() const;

    float ComputeSpatialPhase(const glm::vec3& anchorPos, float phaseOffset = 0.0f) const;

    // Exact CPU mirror of the GLSL 410 vertex-shader top-anchored wind formula
    float EvaluateSwayDisplacement(float timeSeconds,
                                   float topWeight,
                                   float spatialPhase,
                                   float proximityBend = 0.0f) const;

    // Evaluates signed top-edge bend (along swayRightAxis) when a dynamic entity brushes past foliage
    float EvaluateProximityBend(const glm::vec3& standeeAnchor,
                                const glm::vec3& interactorPos,
                                const glm::vec3& swayRightAxis,
                                float standeeSwayWeight,
                                float timeSeconds = 0.0f,
                                float interactorSpeedXZ = 0.0f) const;
};

} // namespace Engine

#endif // SCENE_WINDCOMPONENT_H
