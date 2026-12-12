#include "Engine/Renderer/Cameras/OrthographicCamera.h"
#include "Engine/Utils/Logger.h"
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace Engine {
OrthographicCamera::OrthographicCamera(float left, float right, float bottom, float top)
    : m_ProjectionMatrix(glm::ortho(left, right, bottom, top, -1.0f, 1.0f)), m_ViewMatrix(1.0f) {
    ENGINE_CORE_TRACE_FUNC();
    if (!std::isfinite(left) || !std::isfinite(right) || !std::isfinite(bottom) || !std::isfinite(top) ||
        left >= right || bottom >= top) {
        ENGINE_CORE_WARN("OrthographicCamera created with degenerate/non-finite bounds: left={}, right={}, bottom={}, top={}",
                         left, right, bottom, top);
    }
    m_ViewProjectionMatrix = m_ProjectionMatrix * m_ViewMatrix;
    ENGINE_CORE_DEBUG("OrthographicCamera created with bounds: left={:.2f}, right={:.2f}, bottom={:.2f}, top={:.2f}",
                      left, right, bottom, top);
}

void OrthographicCamera::SetProjection(float left, float right, float bottom, float top) {
    ENGINE_CORE_TRACE_FUNC();
    if (!std::isfinite(left) || !std::isfinite(right) || !std::isfinite(bottom) || !std::isfinite(top) ||
        left >= right || bottom >= top) {
        ENGINE_CORE_WARN("OrthographicCamera::SetProjection received degenerate/non-finite bounds: left={}, right={}, bottom={}, top={}",
                         left, right, bottom, top);
    }
    ENGINE_CORE_DEBUG("OrthographicCamera SetProjection: left={:.2f}, right={:.2f}, bottom={:.2f}, top={:.2f}",
                      left, right, bottom, top);
    m_ProjectionMatrix = glm::ortho(left, right, bottom, top, -1.0f, 1.0f);
    m_ViewProjectionMatrix = m_ProjectionMatrix * m_ViewMatrix;
}

void OrthographicCamera::RecalculateViewMatrix() {
    ENGINE_CORE_TRACE("OrthographicCamera RecalculateViewMatrix (pos: {:.2f}, {:.2f}, {:.2f}; rot: {:.2f})",
                      m_Position.x, m_Position.y, m_Position.z, m_Rotation);
    glm::mat4 transform = glm::translate(glm::mat4(1.0f), m_Position) *
                          glm::rotate(glm::mat4(1.0f), glm::radians(m_Rotation), glm::vec3(0, 0, 1));

    m_ViewMatrix = glm::inverse(transform);
    m_ViewProjectionMatrix = m_ProjectionMatrix * m_ViewMatrix;
}

const glm::vec3& OrthographicCamera::GetPosition() const {
    return m_Position;
}

void OrthographicCamera::SetPosition(const glm::vec3& position) {
    if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) {
        ENGINE_CORE_WARN("OrthographicCamera::SetPosition ignored non-finite position ({}, {}, {})",
                         position.x, position.y, position.z);
        return;
    }
    m_Position = position;
    RecalculateViewMatrix();
}

float OrthographicCamera::GetRotation() const {
    return m_Rotation;
}

void OrthographicCamera::SetRotation(float rotation) {
    if (!std::isfinite(rotation)) {
        ENGINE_CORE_WARN("OrthographicCamera::SetRotation ignored non-finite rotation={}", rotation);
        return;
    }
    m_Rotation = rotation;
    RecalculateViewMatrix();
}

const glm::mat4& OrthographicCamera::GetProjectionMatrix() const {
    return m_ProjectionMatrix;
}

const glm::mat4& OrthographicCamera::GetViewMatrix() const {
    return m_ViewMatrix;
}

const glm::mat4& OrthographicCamera::GetViewProjectionMatrix() const {
    return m_ViewProjectionMatrix;
}

} // namespace Engine
