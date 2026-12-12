#include "Engine/Renderer/Cameras/PerspectiveCamera.h"
#include "Engine/Utils/Logger.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <array>
#include <cmath>

namespace Engine {

namespace {

[[nodiscard]] float ComputeEffectiveVerticalFOVRadians(float verticalFovDeg,
                                                       float portraitHorizontalFovDeg,
                                                       float aspectRatio,
                                                       FOVAdaptationMode mode) noexcept {
    if (mode == FOVAdaptationMode::LandscapeVert_PortraitHorz && aspectRatio < 1.0f) {
        const float horizFovRad = glm::radians(portraitHorizontalFovDeg);
        const float halfHorizTan = std::tan(horizFovRad * 0.5f);
        return 2.0f * std::atan(halfHorizTan / aspectRatio);
    }
    return glm::radians(verticalFovDeg);
}

} // namespace

PerspectiveCamera::PerspectiveCamera(float fovDegrees, float aspectRatio, float nearClip, float farClip)
    : m_FOVDegrees(std::clamp(fovDegrees, 10.0f, 110.0f)),
      m_AspectRatio(aspectRatio > 0.001f ? aspectRatio : (16.0f / 9.0f)),
      m_NearClip(std::max(0.01f, nearClip)),
      m_FarClip(std::max(nearClip + 1.0f, farClip)) {
    ENGINE_CORE_TRACE_FUNC();
    if (!std::isfinite(fovDegrees) || !std::isfinite(aspectRatio) ||
        !std::isfinite(nearClip) || !std::isfinite(farClip) ||
        aspectRatio <= 0.001f || farClip <= nearClip) {
        ENGINE_CORE_WARN("PerspectiveCamera: Sanitizing invalid constructor params (fov={}, aspect={}, near={}, far={})",
                         fovDegrees, aspectRatio, nearClip, farClip);
    }
    RecalculateProjection();
    RecalculateView();
    ENGINE_CORE_DEBUG("PerspectiveCamera created: FOV={:.1f} deg, Aspect={:.3f}, Near={:.2f}, Far={:.2f}",
                      m_FOVDegrees, m_AspectRatio, m_NearClip, m_FarClip);
}

void PerspectiveCamera::SetPerspective(float fovDegrees, float aspectRatio, float nearClip, float farClip) {
    ENGINE_CORE_TRACE_FUNC();
    if (!std::isfinite(fovDegrees) || !std::isfinite(aspectRatio) ||
        !std::isfinite(nearClip) || !std::isfinite(farClip) ||
        aspectRatio <= 0.001f || farClip <= nearClip) {
        ENGINE_CORE_WARN("PerspectiveCamera::SetPerspective: Sanitizing invalid params (fov={}, aspect={}, near={}, far={})",
                         fovDegrees, aspectRatio, nearClip, farClip);
    }
    m_FOVDegrees = std::clamp(fovDegrees, 10.0f, 110.0f);
    if (aspectRatio > 0.001f) {
        m_AspectRatio = aspectRatio;
    }
    m_NearClip = std::max(0.01f, nearClip);
    m_FarClip = std::max(m_NearClip + 1.0f, farClip);
    RecalculateProjection();
    ENGINE_CORE_DEBUG("PerspectiveCamera::SetPerspective: FOV={:.1f} deg, Aspect={:.3f}, Near={:.2f}, Far={:.2f}",
                      m_FOVDegrees, m_AspectRatio, m_NearClip, m_FarClip);
}

void PerspectiveCamera::SetAspectRatio(float aspectRatio) {
    if (!std::isfinite(aspectRatio) || aspectRatio <= 0.001f) {
        ENGINE_CORE_WARN("PerspectiveCamera::SetAspectRatio ignored invalid aspectRatio={}", aspectRatio);
        return;
    }
    if (std::abs(m_AspectRatio - aspectRatio) < 1e-6f) {
        return;
    }
    m_AspectRatio = aspectRatio;
    RecalculateProjection();
    ENGINE_CORE_DEBUG("PerspectiveCamera::SetAspectRatio -> {:.3f}", m_AspectRatio);
}

void PerspectiveCamera::SetFOVDegrees(float fovDegrees) {
    if (!std::isfinite(fovDegrees)) {
        ENGINE_CORE_WARN("PerspectiveCamera::SetFOVDegrees ignored non-finite fov={}", fovDegrees);
        return;
    }
    const float clamped = std::clamp(fovDegrees, 10.0f, 110.0f);
    if (std::abs(m_FOVDegrees - clamped) < 1e-6f) {
        return;
    }
    m_FOVDegrees = clamped;
    RecalculateProjection();
    ENGINE_CORE_DEBUG("PerspectiveCamera::SetFOVDegrees -> {:.1f}", m_FOVDegrees);
}

void PerspectiveCamera::SetFOVAdaptationMode(FOVAdaptationMode mode) {
    if (m_FOVAdaptationMode == mode) {
        return;
    }
    m_FOVAdaptationMode = mode;
    RecalculateProjection();
    ENGINE_CORE_DEBUG("PerspectiveCamera::SetFOVAdaptationMode -> {}", static_cast<int>(m_FOVAdaptationMode));
}

void PerspectiveCamera::SetPortraitHorizontalFOVDegrees(float horizontalFovDegrees) {
    if (!std::isfinite(horizontalFovDegrees)) {
        ENGINE_CORE_WARN("PerspectiveCamera::SetPortraitHorizontalFOVDegrees ignored non-finite fov={}",
                         horizontalFovDegrees);
        return;
    }
    const float clamped = std::clamp(horizontalFovDegrees, 10.0f, 120.0f);
    if (std::abs(m_PortraitHorizontalFOVDegrees - clamped) < 1e-6f) {
        return;
    }
    m_PortraitHorizontalFOVDegrees = clamped;
    RecalculateProjection();
    ENGINE_CORE_DEBUG("PerspectiveCamera::SetPortraitHorizontalFOVDegrees -> {:.1f}", m_PortraitHorizontalFOVDegrees);
}

float PerspectiveCamera::GetEffectiveVerticalFOVDegrees() const noexcept {
    return glm::degrees(ComputeEffectiveVerticalFOVRadians(
        m_FOVDegrees, m_PortraitHorizontalFOVDegrees, m_AspectRatio, m_FOVAdaptationMode));
}

float PerspectiveCamera::GetEffectiveHorizontalFOVDegrees() const noexcept {
    if (m_FOVAdaptationMode == FOVAdaptationMode::LandscapeVert_PortraitHorz && m_AspectRatio < 1.0f) {
        return m_PortraitHorizontalFOVDegrees;
    }
    const float halfVertTan = std::tan(glm::radians(m_FOVDegrees) * 0.5f);
    return glm::degrees(2.0f * std::atan(halfVertTan * m_AspectRatio));
}

void PerspectiveCamera::SetFocalPoint(const glm::vec3& focalPoint) {
    if (!std::isfinite(focalPoint.x) || !std::isfinite(focalPoint.y) || !std::isfinite(focalPoint.z)) {
        ENGINE_CORE_WARN("PerspectiveCamera::SetFocalPoint ignored non-finite point ({}, {}, {})",
                         focalPoint.x, focalPoint.y, focalPoint.z);
        return;
    }
    if (m_FocalPoint == focalPoint) {
        return;
    }
    m_FocalPoint = focalPoint;
    m_ViewDirty = true;
}

void PerspectiveCamera::SetDistance(float distance) {
    if (!std::isfinite(distance)) {
        ENGINE_CORE_WARN("PerspectiveCamera::SetDistance ignored non-finite distance={}", distance);
        return;
    }
    const float clamped = std::clamp(distance, 1.5f, 120.0f);
    if (m_Distance == clamped) {
        return;
    }
    m_Distance = clamped;
    m_ViewDirty = true;
}

void PerspectiveCamera::SetPitchDegrees(float pitchDegrees) {
    if (!std::isfinite(pitchDegrees)) {
        ENGINE_CORE_WARN("PerspectiveCamera::SetPitchDegrees ignored non-finite pitch={}", pitchDegrees);
        return;
    }
    const float clamped = std::clamp(pitchDegrees, 10.0f, 85.0f);
    if (m_PitchDegrees == clamped) {
        return;
    }
    m_PitchDegrees = clamped;
    m_ViewDirty = true;
}

void PerspectiveCamera::SetYawDegrees(float yawDegrees) {
    if (!std::isfinite(yawDegrees)) {
        ENGINE_CORE_WARN("PerspectiveCamera::SetYawDegrees ignored non-finite yaw={}", yawDegrees);
        return;
    }
    const float wrapped = std::fmod(yawDegrees, 360.0f);
    if (m_YawDegrees == wrapped) {
        return;
    }
    m_YawDegrees = wrapped;
    m_ViewDirty = true;
}

void PerspectiveCamera::UpdateDerivedMatrices() const noexcept {
    m_ViewProjectionMatrix = m_ProjectionMatrix * m_ViewMatrix;
    m_InverseViewProjectionMatrix = glm::inverse(m_ViewProjectionMatrix);
    m_Frustum = Frustum::FromViewProjection(m_ViewProjectionMatrix);
}

void PerspectiveCamera::RecalculateProjection() {
    const float effectiveVertFovRad = ComputeEffectiveVerticalFOVRadians(
        m_FOVDegrees, m_PortraitHorizontalFOVDegrees, m_AspectRatio, m_FOVAdaptationMode);
    m_ProjectionMatrix = glm::perspective(effectiveVertFovRad, m_AspectRatio, m_NearClip, m_FarClip);
    if (m_ViewDirty) {
        RecalculateView();
    } else {
        UpdateDerivedMatrices();
    }
}

void PerspectiveCamera::RecalculateView() const noexcept {
    m_ViewDirty = false;
    const float yawRad = glm::radians(m_YawDegrees);
    const float pitchRad = glm::radians(m_PitchDegrees);

    const float sinYaw = std::sin(yawRad);
    const float cosYaw = std::cos(yawRad);
    const float sinPitch = std::sin(pitchRad);
    const float cosPitch = std::cos(pitchRad);

    // At Yaw = 0°, ForwardXZ points North (-Z) into the diorama and RightXZ points East (+X)
    m_ForwardXZ = glm::normalize(glm::vec3(sinYaw, 0.0f, -cosYaw));
    m_RightXZ = glm::normalize(glm::vec3(cosYaw, 0.0f, sinYaw));

    m_Forward = glm::normalize(m_ForwardXZ * cosPitch + glm::vec3(0.0f, -sinPitch, 0.0f));
    m_Right = m_RightXZ;
    m_Up = glm::normalize(glm::cross(m_Right, m_Forward));

    m_Position = m_FocalPoint - m_Forward * m_Distance;
    m_ViewMatrix = glm::lookAt(m_Position, m_FocalPoint, m_Up);
    UpdateDerivedMatrices();
}

bool PerspectiveCamera::RaycastGroundPlane(const glm::vec2& ndc, float planeY, glm::vec3& outHitPoint) const {
    if (!std::isfinite(ndc.x) || !std::isfinite(ndc.y) || !std::isfinite(planeY)) {
        ENGINE_CORE_WARN("PerspectiveCamera::RaycastGroundPlane ignored non-finite input (ndc=({}, {}), planeY={})",
                         ndc.x, ndc.y, planeY);
        return false;
    }
    FlushViewIfDirty();
    if (std::abs(m_ProjectionMatrix[0][0]) < 1e-6f || std::abs(m_ProjectionMatrix[1][1]) < 1e-6f) {
        ENGINE_CORE_WARN("PerspectiveCamera::RaycastGroundPlane aborted: degenerate projection matrix");
        return false;
    }

    // Analytical perspective unprojection avoids far-plane hyperbolic w_far precision amplification
    const glm::vec3 rayOrigin = m_Position;
    const glm::vec3 rayDir = glm::normalize(
        m_Right * (ndc.x / m_ProjectionMatrix[0][0]) +
        m_Up    * (ndc.y / m_ProjectionMatrix[1][1]) +
        m_Forward
    );

    if (std::abs(rayDir.y) < 1e-5f) {
        return false;
    }

    const float t = (planeY - rayOrigin.y) / rayDir.y;
    if (t < 0.0f) {
        return false;
    }

    outHitPoint = rayOrigin + rayDir * t;
    ENGINE_CORE_TRACE("PerspectiveCamera::RaycastGroundPlane: Hit at ({:.2f}, {:.2f}, {:.2f}) for NDC ({:.2f}, {:.2f})",
                      outHitPoint.x, outHitPoint.y, outHitPoint.z, ndc.x, ndc.y);
    return true;
}

bool PerspectiveCamera::GetGroundPlaneVisibleAABB(float planeY, glm::vec2& outMinXZ, glm::vec2& outMaxXZ) const {
    if (!std::isfinite(planeY)) {
        ENGINE_CORE_WARN("PerspectiveCamera::GetGroundPlaneVisibleAABB: Non-finite planeY={}", planeY);
        outMinXZ = { m_FocalPoint.x - 60.0f, m_FocalPoint.z - 60.0f };
        outMaxXZ = { m_FocalPoint.x + 60.0f, m_FocalPoint.z + 60.0f };
        return false;
    }
    FlushViewIfDirty();
    // Unproject all 8 NDC corners of the view frustum polyhedron
    static const std::array<glm::vec3, 8> kNdcCorners = {{
        { -1.0f, -1.0f, -1.0f }, // 0: Near Bottom-Left
        {  1.0f, -1.0f, -1.0f }, // 1: Near Bottom-Right
        {  1.0f,  1.0f, -1.0f }, // 2: Near Top-Right
        { -1.0f,  1.0f, -1.0f }, // 3: Near Top-Left
        { -1.0f, -1.0f,  1.0f }, // 4: Far Bottom-Left
        {  1.0f, -1.0f,  1.0f }, // 5: Far Bottom-Right
        {  1.0f,  1.0f,  1.0f }, // 6: Far Top-Right
        { -1.0f,  1.0f,  1.0f }  // 7: Far Top-Left
    }};

    std::array<glm::vec3, 8> worldCorners{};
    for (size_t i = 0; i < 8; ++i) {
        glm::vec4 wp = m_InverseViewProjectionMatrix * glm::vec4(kNdcCorners[i], 1.0f);
        if (std::abs(wp.w) > 1e-6f) {
            wp /= wp.w;
        }
        worldCorners[i] = glm::vec3(wp);
    }

    // 12 edges of the frustum hexahedron: 4 side rays, 4 near-plane edges, 4 far-plane edges
    static constexpr std::array<std::pair<uint8_t, uint8_t>, 12> kFrustumEdges = {{
        { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 }, // Side rays (Near -> Far)
        { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 }, // Near quad
        { 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 4 }  // Far quad
    }};

    float minX = 1e9f, maxX = -1e9f;
    float minZ = 1e9f, maxZ = -1e9f;
    int hitCount = 0;

    for (const auto& [idxA, idxB] : kFrustumEdges) {
        const glm::vec3& a = worldCorners[idxA];
        const glm::vec3& b = worldCorners[idxB];
        const float dyA = a.y - planeY;
        const float dyB = b.y - planeY;

        if (dyA * dyB <= 0.0f) {
            const float denom = b.y - a.y;
            const float t = (std::abs(denom) > 1e-6f) ? ((planeY - a.y) / denom) : 0.0f;
            const glm::vec3 hit = a + (b - a) * std::clamp(t, 0.0f, 1.0f);
            minX = std::min(minX, hit.x);
            maxX = std::max(maxX, hit.x);
            minZ = std::min(minZ, hit.z);
            maxZ = std::max(maxZ, hit.z);
            hitCount++;
        }
    }

    if (hitCount > 0) {
        const float margin = 2.5f;
        outMinXZ = { minX - margin, minZ - margin };
        outMaxXZ = { maxX + margin, maxZ + margin };
        return true;
    }

    outMinXZ = { m_FocalPoint.x - 60.0f, m_FocalPoint.z - 60.0f };
    outMaxXZ = { m_FocalPoint.x + 60.0f, m_FocalPoint.z + 60.0f };
    return false;
}

float PerspectiveCamera::GetFOVDegrees() const noexcept {
    return m_FOVDegrees;
}

FOVAdaptationMode PerspectiveCamera::GetFOVAdaptationMode() const noexcept {
    return m_FOVAdaptationMode;
}

float PerspectiveCamera::GetPortraitHorizontalFOVDegrees() const noexcept {
    return m_PortraitHorizontalFOVDegrees;
}

float PerspectiveCamera::GetAspectRatio() const noexcept {
    return m_AspectRatio;
}

float PerspectiveCamera::GetNearClip() const noexcept {
    return m_NearClip;
}

float PerspectiveCamera::GetFarClip() const noexcept {
    return m_FarClip;
}

const glm::vec3& PerspectiveCamera::GetFocalPoint() const noexcept {
    return m_FocalPoint;
}

float PerspectiveCamera::GetDistance() const noexcept {
    return m_Distance;
}

float PerspectiveCamera::GetPitchDegrees() const noexcept {
    return m_PitchDegrees;
}

float PerspectiveCamera::GetYawDegrees() const noexcept {
    return m_YawDegrees;
}

const glm::vec3& PerspectiveCamera::GetPosition() const noexcept {
    FlushViewIfDirty();
    return m_Position;
}

const glm::vec3& PerspectiveCamera::GetForward() const noexcept {
    FlushViewIfDirty();
    return m_Forward;
}

const glm::vec3& PerspectiveCamera::GetRight() const noexcept {
    FlushViewIfDirty();
    return m_Right;
}

const glm::vec3& PerspectiveCamera::GetUp() const noexcept {
    FlushViewIfDirty();
    return m_Up;
}

const glm::vec3& PerspectiveCamera::GetForwardXZ() const noexcept {
    FlushViewIfDirty();
    return m_ForwardXZ;
}

const glm::vec3& PerspectiveCamera::GetRightXZ() const noexcept {
    FlushViewIfDirty();
    return m_RightXZ;
}

const glm::mat4& PerspectiveCamera::GetProjectionMatrix() const noexcept {
    return m_ProjectionMatrix;
}

const glm::mat4& PerspectiveCamera::GetViewMatrix() const noexcept {
    FlushViewIfDirty();
    return m_ViewMatrix;
}

const glm::mat4& PerspectiveCamera::GetViewProjectionMatrix() const noexcept {
    FlushViewIfDirty();
    return m_ViewProjectionMatrix;
}

const glm::mat4& PerspectiveCamera::GetInverseViewProjectionMatrix() const noexcept {
    FlushViewIfDirty();
    return m_InverseViewProjectionMatrix;
}

const Frustum& PerspectiveCamera::GetFrustum() const noexcept {
    FlushViewIfDirty();
    return m_Frustum;
}

void PerspectiveCamera::FlushViewIfDirty() const noexcept {
    if (m_ViewDirty) {
        RecalculateView();
    }
}

} // namespace Engine
