#ifndef RENDERER_PERSPECTIVECAMERA_H
#define RENDERER_PERSPECTIVECAMERA_H

#include "Engine/Math/Frustum.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>

namespace Engine {

enum class FOVAdaptationMode : uint8_t {
    FixedVertical = 0,              // Legacy Hor+ (always locks vertical FOV)
    LandscapeVert_PortraitHorz = 1
};

class PerspectiveCamera {
public:
    PerspectiveCamera(float fovDegrees = 32.0f,
                      float aspectRatio = 16.0f / 9.0f,
                      float nearClip = 0.1f,
                      float farClip = 250.0f);

    void SetPerspective(float fovDegrees, float aspectRatio, float nearClip = 0.1f, float farClip = 250.0f);
    void SetAspectRatio(float aspectRatio);

    [[nodiscard]] float GetFOVDegrees() const noexcept;
    void SetFOVDegrees(float fovDegrees);

    [[nodiscard]] FOVAdaptationMode GetFOVAdaptationMode() const noexcept;
    void SetFOVAdaptationMode(FOVAdaptationMode mode);

    [[nodiscard]] float GetPortraitHorizontalFOVDegrees() const noexcept;
    void SetPortraitHorizontalFOVDegrees(float horizontalFovDegrees);

    [[nodiscard]] float GetEffectiveVerticalFOVDegrees() const noexcept;
    [[nodiscard]] float GetEffectiveHorizontalFOVDegrees() const noexcept;

    [[nodiscard]] float GetAspectRatio() const noexcept;
    [[nodiscard]] float GetNearClip() const noexcept;
    [[nodiscard]] float GetFarClip() const noexcept;

    [[nodiscard]] const glm::vec3& GetFocalPoint() const noexcept;
    void SetFocalPoint(const glm::vec3& focalPoint);

    [[nodiscard]] float GetDistance() const noexcept;
    void SetDistance(float distance);

    [[nodiscard]] float GetPitchDegrees() const noexcept;
    void SetPitchDegrees(float pitchDegrees);

    [[nodiscard]] float GetYawDegrees() const noexcept;
    void SetYawDegrees(float yawDegrees);

    [[nodiscard]] const glm::vec3& GetPosition() const noexcept;
    [[nodiscard]] const glm::vec3& GetForward() const noexcept;
    [[nodiscard]] const glm::vec3& GetRight() const noexcept;
    [[nodiscard]] const glm::vec3& GetUp() const noexcept;

    // Horizontal ground-plane basis vectors (Y = 0) for camera-relative movement & panning
    [[nodiscard]] const glm::vec3& GetForwardXZ() const noexcept;
    [[nodiscard]] const glm::vec3& GetRightXZ() const noexcept;

    [[nodiscard]] const glm::mat4& GetProjectionMatrix() const noexcept;
    [[nodiscard]] const glm::mat4& GetViewMatrix() const noexcept;
    [[nodiscard]] const glm::mat4& GetViewProjectionMatrix() const noexcept;
    [[nodiscard]] const glm::mat4& GetInverseViewProjectionMatrix() const noexcept;
    [[nodiscard]] const Frustum& GetFrustum() const noexcept;

    // Unprojects Normalized Device Coordinates [-1, 1]^2 onto horizontal plane Y = planeY
    bool RaycastGroundPlane(const glm::vec2& ndc, float planeY, glm::vec3& outHitPoint) const;

    // Computes visible ground plane bounds [minX, minZ] to [maxX, maxZ] on Y = planeY
    bool GetGroundPlaneVisibleAABB(float planeY, glm::vec2& outMinXZ, glm::vec2& outMaxXZ) const;

private:
    void RecalculateProjection();
    void FlushViewIfDirty() const noexcept;
    void RecalculateView() const noexcept;
    void UpdateDerivedMatrices() const noexcept;

private:
    float m_FOVDegrees = 32.0f;
    float m_PortraitHorizontalFOVDegrees = 22.0f;
    FOVAdaptationMode m_FOVAdaptationMode = FOVAdaptationMode::LandscapeVert_PortraitHorz;
    float m_AspectRatio = 16.0f / 9.0f;
    float m_NearClip = 0.1f;
    float m_FarClip = 250.0f;

    glm::vec3 m_FocalPoint = { 6.5f, 0.0f, 6.5f };
    float m_Distance = 14.0f;
    float m_PitchDegrees = 40.0f;
    float m_YawDegrees = 0.0f;

    mutable glm::vec3 m_Position = { 6.5f, 9.0f, 17.2f };
    mutable glm::vec3 m_Forward = { 0.0f, -0.6428f, -0.7660f };
    mutable glm::vec3 m_Right = { 1.0f, 0.0f, 0.0f };
    mutable glm::vec3 m_Up = { 0.0f, 0.7660f, -0.6428f };
    mutable glm::vec3 m_ForwardXZ = { 0.0f, 0.0f, -1.0f };
    mutable glm::vec3 m_RightXZ = { 1.0f, 0.0f, 0.0f };

    glm::mat4 m_ProjectionMatrix{ 1.0f };
    mutable glm::mat4 m_ViewMatrix{ 1.0f };
    mutable glm::mat4 m_ViewProjectionMatrix{ 1.0f };
    mutable glm::mat4 m_InverseViewProjectionMatrix{ 1.0f };
    mutable Frustum m_Frustum{};
    mutable bool m_ViewDirty = false;
};

} // namespace Engine

#endif // RENDERER_PERSPECTIVECAMERA_H

