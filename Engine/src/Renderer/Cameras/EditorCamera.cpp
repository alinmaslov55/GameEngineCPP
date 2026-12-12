#include "Engine/Renderer/Cameras/EditorCamera.h"
#include "Engine/Utils/Logger.h"
#include <algorithm>
#include <cmath>

namespace Engine {

EditorCamera::EditorCamera(float aspectRatio, float distance)
    : m_DefaultDistance(std::clamp(distance, 3.0f, 60.0f)),
      m_Camera(32.0f, aspectRatio, 0.1f, 250.0f) {
    ENGINE_CORE_TRACE_FUNC();
    if (!std::isfinite(aspectRatio) || aspectRatio <= 0.0f || !std::isfinite(distance)) {
        ENGINE_CORE_WARN("EditorCamera: Non-finite or invalid initial parameters (aspectRatio={}, distance={})",
                         aspectRatio, distance);
    }
    m_Camera.SetFocalPoint(m_DefaultFocalPoint);
    m_Camera.SetDistance(m_DefaultDistance);
    m_Camera.SetPitchDegrees(m_DefaultPitchDegrees);
    m_Camera.SetYawDegrees(m_DefaultYawDegrees);
    ENGINE_CORE_DEBUG("EditorCamera initialized (3D Diorama FOV: 32°, Pitch: {:.1f}°, Distance: {:.2f})",
                      m_DefaultPitchDegrees, m_DefaultDistance);
}

void EditorCamera::OnViewportResize(uint32_t width, uint32_t height) {
    ENGINE_CORE_TRACE_FUNC();
    if (width == 0 || height == 0) {
        ENGINE_CORE_WARN("EditorCamera::OnViewportResize ignored zero-sized viewport ({}x{})", width, height);
        return;
    }
    const float aspectRatio = static_cast<float>(width) / static_cast<float>(height);
    m_Camera.SetAspectRatio(aspectRatio);
    ENGINE_CORE_DEBUG("EditorCamera::OnViewportResize: {}x{} (Aspect={:.3f})", width, height, aspectRatio);
}

void EditorCamera::OnMouseScroll(float yOffset) {
    if (!std::isfinite(yOffset)) {
        ENGINE_CORE_WARN("EditorCamera::OnMouseScroll ignored non-finite yOffset={}", yOffset);
        return;
    }
    float nextDistance = m_Camera.GetDistance() - yOffset * 0.12f * m_Camera.GetDistance();
    nextDistance = std::clamp(nextDistance, 3.0f, 60.0f);
    m_Camera.SetDistance(nextDistance);
}

void EditorCamera::Pan(const glm::vec2& pixelDelta, const glm::vec2& viewportSize) {
    if (!std::isfinite(pixelDelta.x) || !std::isfinite(pixelDelta.y) ||
        !std::isfinite(viewportSize.x) || !std::isfinite(viewportSize.y) ||
        viewportSize.x <= 0.0f || viewportSize.y <= 0.0f) {
        ENGINE_CORE_WARN("EditorCamera::Pan ignored invalid delta=({}, {}) or viewport=({}, {})",
                         pixelDelta.x, pixelDelta.y, viewportSize.x, viewportSize.y);
        return;
    }

    const float halfFovTan = std::tan(glm::radians(m_Camera.GetEffectiveVerticalFOVDegrees() * 0.5f));
    const float frustumHeight = 2.0f * m_Camera.GetDistance() * halfFovTan;
    const float frustumWidth = frustumHeight * m_Camera.GetAspectRatio();

    // Scale ground-plane travel by 1 / sin(pitch) so vertical mouse drag matches ground depth under pitch
    const float sinPitch = std::max(0.25f, std::sin(glm::radians(m_Camera.GetPitchDegrees())));

    const float moveRight = -(pixelDelta.x / viewportSize.x) * frustumWidth;
    const float moveForward = (pixelDelta.y / viewportSize.y) * (frustumHeight / sinPitch);

    const glm::vec3 nextFocal = m_Camera.GetFocalPoint() +
                                m_Camera.GetRightXZ() * moveRight +
                                m_Camera.GetForwardXZ() * moveForward;
    m_Camera.SetFocalPoint(nextFocal);
}

void EditorCamera::Orbit(float deltaYawDegrees, float deltaPitchDegrees) {
    if (!std::isfinite(deltaYawDegrees) || !std::isfinite(deltaPitchDegrees)) {
        ENGINE_CORE_WARN("EditorCamera::Orbit ignored non-finite delta (yaw={}, pitch={})",
                         deltaYawDegrees, deltaPitchDegrees);
        return;
    }
    m_Camera.SetYawDegrees(m_Camera.GetYawDegrees() + deltaYawDegrees);
    if (std::abs(deltaPitchDegrees) > 1e-5f) {
        const float nextPitch = std::clamp(m_Camera.GetPitchDegrees() + deltaPitchDegrees, 15.0f, 80.0f);
        m_Camera.SetPitchDegrees(nextPitch);
    }
}

void EditorCamera::Reset() {
    ENGINE_CORE_TRACE_FUNC();
    m_Camera.SetFocalPoint(m_DefaultFocalPoint);
    m_Camera.SetDistance(m_DefaultDistance);
    m_Camera.SetPitchDegrees(m_DefaultPitchDegrees);
    m_Camera.SetYawDegrees(m_DefaultYawDegrees);
    ENGINE_CORE_DEBUG("EditorCamera::Reset: FocalPoint=({:.1f}, {:.1f}, {:.1f}), Distance={:.1f}, Pitch={:.1f} deg",
                      m_DefaultFocalPoint.x, m_DefaultFocalPoint.y, m_DefaultFocalPoint.z, m_DefaultDistance, m_DefaultPitchDegrees);
}

void EditorCamera::SetFocalPoint(const glm::vec3& focalPoint) {
    if (!std::isfinite(focalPoint.x) || !std::isfinite(focalPoint.y) || !std::isfinite(focalPoint.z)) {
        ENGINE_CORE_WARN("EditorCamera::SetFocalPoint ignored non-finite point ({}, {}, {})",
                         focalPoint.x, focalPoint.y, focalPoint.z);
        return;
    }
    m_Camera.SetFocalPoint(focalPoint);
}

void EditorCamera::SetDistance(float distance) {
    if (!std::isfinite(distance)) {
        ENGINE_CORE_WARN("EditorCamera::SetDistance ignored non-finite distance={}", distance);
        return;
    }
    m_Camera.SetDistance(std::clamp(distance, 3.0f, 60.0f));
}

const PerspectiveCamera& EditorCamera::GetCamera() const {
    return m_Camera;
}

PerspectiveCamera& EditorCamera::GetCamera() {
    return m_Camera;
}

const glm::vec3& EditorCamera::GetFocalPoint() const {
    return m_Camera.GetFocalPoint();
}

const glm::vec3& EditorCamera::GetPosition() const {
    return m_Camera.GetFocalPoint();
}

void EditorCamera::SetPosition(const glm::vec3& focalPoint) {
    SetFocalPoint(focalPoint);
}

float EditorCamera::GetDistance() const {
    return m_Camera.GetDistance();
}

float EditorCamera::GetZoomLevel() const {
    return m_Camera.GetDistance();
}

void EditorCamera::SetZoomLevel(float distance) {
    SetDistance(distance);
}

float EditorCamera::GetYawDegrees() const {
    return m_Camera.GetYawDegrees();
}

float EditorCamera::GetPitchDegrees() const {
    return m_Camera.GetPitchDegrees();
}

} // namespace Engine
