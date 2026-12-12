#include "Scripts/Player/CameraController.h"

#include <Engine/Renderer/Cameras/PerspectiveCamera.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>

#include <algorithm>
#include <cmath>

namespace Sandbox {

void CameraController::Awake() {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("CameraController initialized (3D Diorama deadzone: {:.2f}x{:.2f})", deadzone.x, deadzone.y);
}

void CameraController::Update(float deltaTime) {
    if (!camera) return;

    auto* transform = GetGameObject()->GetTransform();
    if (!transform) return;

    glm::vec3 targetFocal = camera->GetFocalPoint();
    const glm::vec3& playerPos = transform->position;

    const float dx = playerPos.x - targetFocal.x;
    const float dz = playerPos.z - targetFocal.z;

    if (dx > deadzone.x * 0.5f) {
        targetFocal.x = playerPos.x - deadzone.x * 0.5f;
    } else if (dx < -deadzone.x * 0.5f) {
        targetFocal.x = playerPos.x + deadzone.x * 0.5f;
    }

    if (dz > deadzone.y * 0.5f) {
        targetFocal.z = playerPos.z - deadzone.y * 0.5f;
    } else if (dz < -deadzone.y * 0.5f) {
        targetFocal.z = playerPos.z + deadzone.y * 0.5f;
    }

    targetFocal.y = 0.0f;

    const float alpha = 1.0f - std::exp(-smoothSpeed * std::max(0.0f, deltaTime));
    const glm::vec3 smoothed = glm::mix(camera->GetFocalPoint(), targetFocal, alpha);
    camera->SetFocalPoint(smoothed);
}

} // namespace Sandbox
