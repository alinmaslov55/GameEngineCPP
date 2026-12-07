#ifndef SCENE_TRANSFORM_H
#define SCENE_TRANSFORM_H

#include "Engine/Scene/ECS/Component.h"

#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vector>

namespace Engine {

class Transform final : public Component {
public:
    glm::vec3 position{ 0.0f, 0.0f, 0.0f };
    glm::vec3 prevPosition{ 0.0f, 0.0f, 0.0f };
    glm::vec3 rotation{ 0.0f, 0.0f, 0.0f }; // Euler angles in degrees
    glm::vec3 prevRotation{ 0.0f, 0.0f, 0.0f };
    glm::vec3 scale{ 1.0f, 1.0f, 1.0f };

    Transform() = default;
    ~Transform() override;

    Transform(const Transform&) = delete;
    Transform& operator=(const Transform&) = delete;
    Transform(Transform&&) = delete;
    Transform& operator=(Transform&&) = delete;

    void SnapshotPrevious() noexcept;

    [[nodiscard]] glm::vec3 GetInterpolatedPosition(float alpha) const noexcept;

    [[nodiscard]] glm::vec3 GetInterpolatedRotation(float alpha) const noexcept;

    void Translate(const glm::vec3& translation);

    void Rotate(const glm::vec3& eulerAngles);

    // Hierarchy management (intrusive sibling list: m_FirstChild -> m_NextSibling)
    bool SetParent(Transform* newParent, bool keepWorldTransform = true);
    [[nodiscard]] Transform* GetParent() const noexcept;
    [[nodiscard]] Transform* GetFirstChild() const noexcept;
    [[nodiscard]] Transform* GetNextSibling() const noexcept;
    [[nodiscard]] bool HasChildren() const noexcept;
    [[nodiscard]] std::vector<Transform*> GetChildren() const;
    [[nodiscard]] bool IsDescendantOf(const Transform* ancestor) const noexcept;

    template<typename Fn>
    void ForEachChild(Fn&& fn) const {
        for (Transform* child = m_FirstChild; child != nullptr; child = child->m_NextSibling) {
            fn(child);
        }
    }

    /// @brief Iterates direct children using a caller-owned scratch buffer (stack-sliced by base index)
    /// so recursive traversals never allocate per node and remain safe if callbacks mutate siblings.
    template<typename Fn>
    void ForEachChildBuffered(std::vector<Transform*>& scratch, Fn&& fn) const {
        if (!m_FirstChild) {
            return;
        }
        const size_t baseIdx = scratch.size();
        struct ScratchRestoreGuard {
            std::vector<Transform*>& vec;
            size_t base;
            ~ScratchRestoreGuard() noexcept { vec.resize(base); }
        } restoreGuard{ scratch, baseIdx };

        for (Transform* child = m_FirstChild; child != nullptr; child = child->m_NextSibling) {
            scratch.push_back(child);
        }
        const size_t endIdx = scratch.size();
        for (size_t i = baseIdx; i < endIdx; ++i) {
            if (Transform* child = scratch[i]) {
                fn(child);
            }
        }
    }

    // Matrices and world coordinate queries
    [[nodiscard]] glm::mat4 GetLocalMatrix() const noexcept;
    [[nodiscard]] const glm::mat4& GetTransformMatrix() const noexcept;
    [[nodiscard]] const glm::mat4& GetWorldMatrix() const noexcept;
    [[nodiscard]] bool IsWorldDirty() const noexcept { return m_WorldDirty; }
    [[nodiscard]] bool IsLocallyDirtyOrModified() const noexcept;
    [[nodiscard]] uint64_t GetWorldVersion() const noexcept { return m_WorldVersion; }
    [[nodiscard]] bool NeedsParentSync() const noexcept { return m_Parent && m_Parent->m_WorldVersion != m_LastSyncedParentVersion; }
    void UpdateWorldMatrixFromParent() const noexcept;

    /// @brief Inverts an affine TRS transformation matrix safely, falling back to a regularized
    /// pseudo-inverse if singular (det ~= 0 or zero scale along any axis) to strictly prevent NaNs/Infs.
    [[nodiscard]] static glm::mat4 SafeInvertMatrix(const glm::mat4& mat) noexcept;

    [[nodiscard]] glm::vec3 GetWorldPosition() const noexcept;
    void SetWorldPosition(const glm::vec3& worldPos) noexcept;
    [[nodiscard]] glm::vec3 GetWorldRotation() const noexcept;
    void SetWorldRotation(const glm::vec3& worldRot) noexcept;
    [[nodiscard]] glm::vec3 GetWorldScale() const noexcept;

    [[nodiscard]] glm::mat4 GetInterpolatedLocalMatrix(float alpha) const noexcept;
    [[nodiscard]] const glm::mat4& GetInterpolatedTransformMatrix(float alpha) const noexcept;
    [[nodiscard]] glm::vec3 GetInterpolatedWorldPosition(float alpha) const noexcept;
    [[nodiscard]] glm::vec3 GetInterpolatedWorldRotation(float alpha) const noexcept;

    void SetDirty() const noexcept;

private:
    void DetachFromParent() noexcept;
    void AttachChildTail(Transform* child) noexcept;
    void NotifySpatialTransformChanged() const noexcept;

    Transform* m_Parent = nullptr;
    Transform* m_FirstChild = nullptr;
    Transform* m_NextSibling = nullptr;

    mutable glm::mat4 m_CachedWorldMatrix{ 1.0f };
    mutable glm::mat4 m_CachedInterpMatrix{ 1.0f };
    mutable glm::vec3 m_LastSyncedPos{ 0.0f, 0.0f, 0.0f };
    mutable glm::vec3 m_LastSyncedRot{ 0.0f, 0.0f, 0.0f };
    mutable glm::vec3 m_LastSyncedScale{ 1.0f, 1.0f, 1.0f };
    mutable uint64_t m_WorldVersion{ 0 };
    mutable uint64_t m_LastSyncedParentVersion{ ~0ULL };
    mutable uint64_t m_InterpVersion{ 0 };
    mutable uint64_t m_CachedInterpParentVer{ ~0ULL };
    mutable uint64_t m_CachedInterpFrame{ ~0ULL };
    mutable float m_CachedInterpAlpha{ -1.0f };
    mutable bool m_WorldDirty{ true };
};

} // namespace Engine

#endif // SCENE_TRANSFORM_H
