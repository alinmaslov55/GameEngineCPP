#ifndef RENDERER_ORTHOGRAPHICCAMERA_H
#define RENDERER_ORTHOGRAPHICCAMERA_H
#include <glm/glm.hpp>

namespace Engine {
    class OrthographicCamera {
    public:
        OrthographicCamera(float left, float right, float bottom, float top);

        void SetProjection(float left, float right, float bottom, float top);

        // TODO: Avoid redundant view matrix recalculation if position or rotation hasn't changed (check for changes before calling RecalculateViewMatrix)
        const glm::vec3& GetPosition() const;
        void SetPosition(const glm::vec3& position);

        float GetRotation() const;
        void SetRotation(float rotation);

        const glm::mat4& GetProjectionMatrix() const;
        const glm::mat4& GetViewMatrix() const;
        const glm::mat4& GetViewProjectionMatrix() const;

    private:
        void RecalculateViewMatrix();

    private:
        glm::mat4 m_ProjectionMatrix;
        glm::mat4 m_ViewMatrix;
        glm::mat4 m_ViewProjectionMatrix;

        glm::vec3 m_Position = { 0.0f, 0.0f, 0.0f };
        float m_Rotation = 0.0f; // In degrees
    };
}

#endif // RENDERER_ORTHOGRAPHICCAMERA_H
