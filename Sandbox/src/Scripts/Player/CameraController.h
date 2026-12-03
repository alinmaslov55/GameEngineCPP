#ifndef CAMERA_CONTROLLER_H
#define CAMERA_CONTROLLER_H

#include <Engine/Scene/ECS/Component.h>
#include <glm/glm.hpp>

namespace Engine {
class PerspectiveCamera;
} // namespace Engine

namespace Sandbox {

/// @deprecated Superseded by Engine::CameraComponent. Retained temporarily for legacy test compatibility.
class [[deprecated("Use Engine::CameraComponent instead")]] CameraController final : public Engine::Component {
public:
    Engine::PerspectiveCamera* camera = nullptr;

    glm::vec2 deadzone = { 1.4f, 1.0f };
    float smoothSpeed = 8.0f;

    void Awake() override;
    void Update(float deltaTime) override;
};

} // namespace Sandbox

#endif // CAMERA_CONTROLLER_H
