#ifndef SCENE_SQUASHSTRETCHCOMPONENT_H
#define SCENE_SQUASHSTRETCHCOMPONENT_H

#include "Engine/Scene/ECS/Component.h"

#include <glm/glm.hpp>

namespace Engine {

class SquashStretchComponent final : public Component {
public:
    bool Enabled = true;

    // Damped harmonic spring constants
    float Stiffness = 175.0f;
    float Damping = 14.5f;
    float MaxSquash = 0.32f;
    float MaxStretch = 0.38f;

    // Locomotion waddle & jump/land secondary impulses
    bool EnableWalkHop = true;
    float WalkBobFrequency = 11.5f;
    float WalkSquashAmount = 0.075f;
    float WalkTiltDegrees = 4.8f;
    float JumpLaunchStretch = 4.20f;
    float LandingSquashImpact = 0.85f;

    void TriggerImpulse(float verticalScaleVelocity, float tiltImpulseDegrees = 0.0f);

    void Reset() noexcept;

    void OnPoolAcquire() override;
    void OnPoolRelease() override;

    void Update(float deltaTime) override;

    // Volume-preserving 2.5D visual scale multiplier (sx * sqrt(sy) == 1.0)
    glm::vec2 GetScaleMultiplier() const;

    float GetVisualTiltDegrees() const;

private:
    float m_VerticalDeform = 0.0f;
    float m_VerticalDeformVelocity = 0.0f;
    float m_TiltAngle = 0.0f;
    float m_TiltVelocity = 0.0f;

    float m_WalkPhase = 0.0f;
    float m_WalkBlend = 0.0f;

    bool m_InitializedTracking = false;
    glm::vec3 m_LastPosition{ 0.0f };
    bool m_WasGrounded = true;
    float m_LastAirVerticalSpeed = 0.0f;
};

} // namespace Engine

#endif // SCENE_SQUASHSTRETCHCOMPONENT_H
