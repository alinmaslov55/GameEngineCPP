#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Core/Time.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Utils/Logger.h"

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace Engine {

namespace {

inline bool Vec3BitEqual(const glm::vec3& a, const glm::vec3& b) noexcept {
    return std::memcmp(&a, &b, sizeof(glm::vec3)) == 0;
}

/// @brief Direct analytical TRS matrix for R = Rx(x) * Ry(y) * Rz(z), with a 6-op fast path for unrotated transforms.
glm::mat4 BuildTRSMatrix(const glm::vec3& pos, const glm::vec3& eulerDeg, const glm::vec3& scl) noexcept {
    if (eulerDeg.x == 0.0f && eulerDeg.y == 0.0f && eulerDeg.z == 0.0f) {
        glm::mat4 m(1.0f);
        m[0][0] = scl.x;
        m[1][1] = scl.y;
        m[2][2] = scl.z;
        m[3] = glm::vec4(pos, 1.0f);
        return m;
    }

    const float rx = glm::radians(eulerDeg.x);
    const float ry = glm::radians(eulerDeg.y);
    const float rz = glm::radians(eulerDeg.z);

    const float cx = std::cos(rx), sx = std::sin(rx);
    const float cy = std::cos(ry), sy = std::sin(ry);
    const float cz = std::cos(rz), sz = std::sin(rz);

    glm::mat4 m(1.0f);
    m[0][0] = (cy * cz) * scl.x;
    m[0][1] = (cx * sz + sx * sy * cz) * scl.x;
    m[0][2] = (sx * sz - cx * sy * cz) * scl.x;

    m[1][0] = (-cy * sz) * scl.y;
    m[1][1] = (cx * cz - sx * sy * sz) * scl.y;
    m[1][2] = (sx * cz + cx * sy * sz) * scl.y;

    m[2][0] = (sy) * scl.z;
    m[2][1] = (-sx * cy) * scl.z;
    m[2][2] = (cx * cy) * scl.z;

    m[3] = glm::vec4(pos, 1.0f);
    return m;
}

glm::mat3 EulerDegreesToRotationMatrix3(const glm::vec3& eulerDeg) noexcept {
    if (eulerDeg.x == 0.0f && eulerDeg.y == 0.0f && eulerDeg.z == 0.0f) {
        return glm::mat3(1.0f);
    }
    const float rx = glm::radians(eulerDeg.x);
    const float ry = glm::radians(eulerDeg.y);
    const float rz = glm::radians(eulerDeg.z);

    const float cx = std::cos(rx), sx = std::sin(rx);
    const float cy = std::cos(ry), sy = std::sin(ry);
    const float cz = std::cos(rz), sz = std::sin(rz);

    glm::mat3 m;
    m[0][0] = cy * cz;
    m[0][1] = cx * sz + sx * sy * cz;
    m[0][2] = sx * sz - cx * sy * cz;
    m[1][0] = -cy * sz;
    m[1][1] = cx * cz - sx * sy * sz;
    m[1][2] = sx * cz + cx * sy * sz;
    m[2][0] = sy;
    m[2][1] = -sx * cy;
    m[2][2] = cx * cy;
    return m;
}

glm::vec3 DecomposeRotationMatrix(const glm::mat3& rotMat) noexcept {
    glm::vec3 outRot(0.0f);
    const float sy = std::clamp(rotMat[2][0], -1.0f, 1.0f);
    if (sy < 0.99999f) {
        if (sy > -0.99999f) {
            outRot.y = std::asin(sy);
            outRot.x = std::atan2(-rotMat[2][1], rotMat[2][2]);
            outRot.z = std::atan2(-rotMat[1][0], rotMat[0][0]);
        } else {
            outRot.y = -glm::half_pi<float>();
            outRot.x = -std::atan2(rotMat[0][1], rotMat[1][1]);
            outRot.z = 0.0f;
        }
    } else {
        outRot.y = glm::half_pi<float>();
        outRot.x = std::atan2(rotMat[0][1], rotMat[1][1]);
        outRot.z = 0.0f;
    }
    return glm::degrees(outRot);
}

glm::mat3 ExtractOrthonormalRotation(const glm::mat4& transform, glm::vec3& outScale) noexcept {
    outScale.x = glm::length(glm::vec3(transform[0]));
    outScale.y = glm::length(glm::vec3(transform[1]));
    outScale.z = glm::length(glm::vec3(transform[2]));

    glm::mat3 rotMat;
    rotMat[0] = (outScale.x > 1e-6f) ? (glm::vec3(transform[0]) / outScale.x) : glm::vec3(1.0f, 0.0f, 0.0f);
    rotMat[1] = (outScale.y > 1e-6f) ? (glm::vec3(transform[1]) / outScale.y) : glm::vec3(0.0f, 1.0f, 0.0f);
    rotMat[2] = (outScale.z > 1e-6f) ? (glm::vec3(transform[2]) / outScale.z) : glm::vec3(0.0f, 0.0f, 1.0f);
    return rotMat;
}

void DecomposeMatrix(const glm::mat4& transform, glm::vec3& outPos, glm::vec3& outRot, glm::vec3& outScale) noexcept {
    outPos = glm::vec3(transform[3]);
    const glm::mat3 rotMat = ExtractOrthonormalRotation(transform, outScale);
    outRot = DecomposeRotationMatrix(rotMat);
}

} // namespace

void Transform::DetachFromParent() noexcept {
    if (!m_Parent) {
        m_NextSibling = nullptr;
        return;
    }
    Transform* prev = nullptr;
    Transform* curr = m_Parent->m_FirstChild;
    while (curr) {
        if (curr == this) {
            if (prev) {
                prev->m_NextSibling = m_NextSibling;
            } else {
                m_Parent->m_FirstChild = m_NextSibling;
            }
            break;
        }
        prev = curr;
        curr = curr->m_NextSibling;
    }
    m_Parent = nullptr;
    m_NextSibling = nullptr;
}

void Transform::AttachChildTail(Transform* child) noexcept {
    if (!child) {
        return;
    }
    child->m_NextSibling = nullptr;
    if (!m_FirstChild) {
        m_FirstChild = child;
        return;
    }
    Transform* tail = m_FirstChild;
    while (tail->m_NextSibling) {
        tail = tail->m_NextSibling;
    }
    tail->m_NextSibling = child;
}

Transform::~Transform() {
    DetachFromParent();

    Transform* child = m_FirstChild;
    m_FirstChild = nullptr;
    while (child) {
        Transform* next = child->m_NextSibling;
        child->m_NextSibling = nullptr;
        child->m_Parent = nullptr;
        child->SetDirty();
        if (auto* childGo = child->GetGameObject()) {
            if (!childGo->IsPendingDestroy() &&
                childGo->ComputeActiveInHierarchy() != childGo->IsActiveInHierarchy()) {
                childGo->NotifyHierarchyActiveChanged();
            }
        }
        child = next;
    }
}

std::vector<Transform*> Transform::GetChildren() const {
    std::vector<Transform*> result;
    for (Transform* child = m_FirstChild; child != nullptr; child = child->m_NextSibling) {
        result.push_back(child);
    }
    return result;
}

Transform* Transform::GetParent() const noexcept {
    return m_Parent;
}

Transform* Transform::GetFirstChild() const noexcept {
    return m_FirstChild;
}

Transform* Transform::GetNextSibling() const noexcept {
    return m_NextSibling;
}

bool Transform::HasChildren() const noexcept {
    return m_FirstChild != nullptr;
}

void Transform::SnapshotPrevious() noexcept {
    prevPosition = position;
    prevRotation = rotation;
    m_CachedInterpFrame = ~0ULL;
}

glm::vec3 Transform::GetInterpolatedPosition(float alpha) const noexcept {
    return glm::mix(prevPosition, position, glm::clamp(alpha, 0.0f, 1.0f));
}

glm::vec3 Transform::GetInterpolatedRotation(float alpha) const noexcept {
    return glm::mix(prevRotation, rotation, glm::clamp(alpha, 0.0f, 1.0f));
}

void Transform::Translate(const glm::vec3& translation) {
    position += translation;
    SetDirty();
    NotifySpatialTransformChanged();
}

void Transform::Rotate(const glm::vec3& eulerAngles) {
    rotation += eulerAngles;
    SetDirty();
    NotifySpatialTransformChanged();
}

bool Transform::IsDescendantOf(const Transform* ancestor) const noexcept {
    if (!ancestor) return false;
    for (const Transform* curr = m_Parent; curr != nullptr; curr = curr->m_Parent) {
        if (curr == ancestor) return true;
    }
    return false;
}

void Transform::SetDirty() const noexcept {
    m_WorldDirty = true;
    m_CachedInterpFrame = ~0ULL;
    for (Transform* child = m_FirstChild; child != nullptr; child = child->m_NextSibling) {
        if (!child->m_WorldDirty || child->m_CachedInterpFrame != ~0ULL) {
            child->SetDirty();
        }
    }
}

void Transform::NotifySpatialTransformChanged() const noexcept {
    if (auto* go = GetGameObject()) {
        go->NotifyStaticSpatialColliderStateChanged();
    }
    for (const Transform* child = m_FirstChild; child != nullptr; child = child->m_NextSibling) {
        child->NotifySpatialTransformChanged();
    }
}

bool Transform::SetParent(Transform* newParent, bool keepWorldTransform) {
    if (newParent == m_Parent) {
        return true;
    }
    ENGINE_CORE_TRACE_FUNC();

    // Cycle rejection: cannot parent to self or descendant
    if (newParent == this || (newParent && newParent->IsDescendantOf(this))) {
        ENGINE_CORE_WARN("Transform::SetParent: Cycle detected! Cannot parent transform to itself or a descendant.");
        return false;
    }

    const bool wasActiveInHier = GetGameObject() ? GetGameObject()->IsActiveInHierarchy() : false;

    if (keepWorldTransform) {
        const glm::mat4 currentWorld = GetWorldMatrix();
        if (newParent) {
            const glm::mat4 newParentWorldInv = SafeInvertMatrix(newParent->GetWorldMatrix());
            const glm::mat4 newLocal = newParentWorldInv * currentWorld;
            DecomposeMatrix(newLocal, position, rotation, scale);
        } else {
            DecomposeMatrix(currentWorld, position, rotation, scale);
        }
    }

    DetachFromParent();
    m_Parent = newParent;
    if (m_Parent) {
        m_Parent->AttachChildTail(this);
    }

    SetDirty();
    NotifySpatialTransformChanged();

    const bool isActiveInHier = GetGameObject() ? GetGameObject()->ComputeActiveInHierarchy() : false;
    if (wasActiveInHier != isActiveInHier) {
        if (auto* go = GetGameObject()) {
            go->NotifyHierarchyActiveChanged();
        }
    }

    ENGINE_CORE_DEBUG("Transform::SetParent: '{}' reparented to '{}' (keepWorld={})",
                      GetGameObject() ? GetGameObject()->GetName() : "<unnamed>",
                      (m_Parent && m_Parent->GetGameObject()) ? m_Parent->GetGameObject()->GetName() : "<root>",
                      keepWorldTransform);
    return true;
}

glm::mat4 Transform::SafeInvertMatrix(const glm::mat4& mat) noexcept {
    const float det = glm::determinant(mat);
    if (std::abs(det) >= 1e-6f) {
        return glm::inverse(mat);
    }

    glm::vec3 scl(1.0f);
    const glm::mat3 R = ExtractOrthonormalRotation(mat, scl);
    const glm::vec3 T = glm::vec3(mat[3]);

    glm::vec3 invScale(0.0f);
    if (std::abs(scl.x) >= 1e-6f) invScale.x = 1.0f / scl.x;
    if (std::abs(scl.y) >= 1e-6f) invScale.y = 1.0f / scl.y;
    if (std::abs(scl.z) >= 1e-6f) invScale.z = 1.0f / scl.z;

    const glm::mat3 invRotScale = glm::mat3(glm::scale(glm::mat4(1.0f), invScale)) * glm::transpose(R);
    const glm::vec3 invT = -invRotScale * T;

    glm::mat4 result(invRotScale);
    result[3] = glm::vec4(invT, 1.0f);
    return result;
}

glm::mat4 Transform::GetLocalMatrix() const noexcept {
    return BuildTRSMatrix(position, rotation, scale);
}

bool Transform::IsLocallyDirtyOrModified() const noexcept {
    return m_WorldDirty ||
           !Vec3BitEqual(position, m_LastSyncedPos) ||
           !Vec3BitEqual(rotation, m_LastSyncedRot) ||
           !Vec3BitEqual(scale, m_LastSyncedScale);
}

void Transform::UpdateWorldMatrixFromParent() const noexcept {
    const glm::mat4 localMatrix = GetLocalMatrix();
    m_CachedWorldMatrix = m_Parent ? (m_Parent->m_CachedWorldMatrix * localMatrix) : localMatrix;
    m_LastSyncedPos = position;
    m_LastSyncedRot = rotation;
    m_LastSyncedScale = scale;
    m_LastSyncedParentVersion = m_Parent ? m_Parent->m_WorldVersion : 0ULL;
    ++m_WorldVersion;
    m_CachedInterpFrame = ~0ULL;
    m_WorldDirty = false;
}

const glm::mat4& Transform::GetTransformMatrix() const noexcept {
    return GetWorldMatrix();
}

const glm::mat4& Transform::GetWorldMatrix() const noexcept {
    if (m_Parent) {
        (void)m_Parent->GetWorldMatrix();
    }
    if (IsLocallyDirtyOrModified() || NeedsParentSync()) {
        UpdateWorldMatrixFromParent();
    }
    return m_CachedWorldMatrix;
}

glm::vec3 Transform::GetWorldPosition() const noexcept {
    if (!m_Parent) {
        return position;
    }
    return glm::vec3(GetWorldMatrix()[3]);
}

void Transform::SetWorldPosition(const glm::vec3& worldPos) noexcept {
    if (!m_Parent) {
        position = worldPos;
    } else {
        const glm::mat4 parentWorldInv = SafeInvertMatrix(m_Parent->GetWorldMatrix());
        const glm::vec4 localPos = parentWorldInv * glm::vec4(worldPos, 1.0f);
        position = glm::vec3(localPos);
    }
    SetDirty();
    NotifySpatialTransformChanged();
}

glm::vec3 Transform::GetWorldRotation() const noexcept {
    if (!m_Parent) {
        return rotation;
    }
    glm::vec3 wPos, wRot, wScale;
    DecomposeMatrix(GetWorldMatrix(), wPos, wRot, wScale);
    return wRot;
}

void Transform::SetWorldRotation(const glm::vec3& worldRot) noexcept {
    if (!m_Parent) {
        rotation = worldRot;
    } else {
        glm::vec3 unusedParentScale(1.0f);
        const glm::mat3 parentRotMat = ExtractOrthonormalRotation(m_Parent->GetWorldMatrix(), unusedParentScale);
        const glm::mat3 desiredWorldRotMat = EulerDegreesToRotationMatrix3(worldRot);
        const glm::mat3 localRotMat = glm::transpose(parentRotMat) * desiredWorldRotMat;
        rotation = DecomposeRotationMatrix(localRotMat);
    }
    SetDirty();
    NotifySpatialTransformChanged();
}

glm::vec3 Transform::GetWorldScale() const noexcept {
    if (!m_Parent) {
        return scale;
    }
    glm::vec3 wPos, wRot, wScale;
    DecomposeMatrix(GetWorldMatrix(), wPos, wRot, wScale);
    return wScale;
}

glm::mat4 Transform::GetInterpolatedLocalMatrix(float alpha) const noexcept {
    const glm::vec3 interpPos = GetInterpolatedPosition(alpha);
    const glm::vec3 interpRot = GetInterpolatedRotation(alpha);
    return BuildTRSMatrix(interpPos, interpRot, scale);
}

const glm::mat4& Transform::GetInterpolatedTransformMatrix(float alpha) const noexcept {
    const uint64_t frame = Time::GetFrameCount();
    const glm::mat4* parentInterp = nullptr;
    uint64_t parentInterpVer = 0;
    if (m_Parent) {
        parentInterp = &m_Parent->GetInterpolatedTransformMatrix(alpha);
        parentInterpVer = m_Parent->m_InterpVersion;
    }
    if (!IsLocallyDirtyOrModified() &&
        !NeedsParentSync() &&
        m_CachedInterpFrame == frame &&
        m_CachedInterpAlpha == alpha &&
        m_CachedInterpParentVer == parentInterpVer) {
        return m_CachedInterpMatrix;
    }
    const glm::mat4 local = GetInterpolatedLocalMatrix(alpha);
    m_CachedInterpMatrix = parentInterp ? ((*parentInterp) * local) : local;
    m_CachedInterpFrame = frame;
    m_CachedInterpAlpha = alpha;
    m_CachedInterpParentVer = parentInterpVer;
    ++m_InterpVersion;
    return m_CachedInterpMatrix;
}

glm::vec3 Transform::GetInterpolatedWorldPosition(float alpha) const noexcept {
    if (!m_Parent) {
        return GetInterpolatedPosition(alpha);
    }
    const glm::mat4& worldMat = GetInterpolatedTransformMatrix(alpha);
    return glm::vec3(worldMat[3]);
}

glm::vec3 Transform::GetInterpolatedWorldRotation(float alpha) const noexcept {
    if (!m_Parent) {
        return GetInterpolatedRotation(alpha);
    }
    glm::vec3 wPos, wRot, wScale;
    DecomposeMatrix(GetInterpolatedTransformMatrix(alpha), wPos, wRot, wScale);
    return wRot;
}

} // namespace Engine
