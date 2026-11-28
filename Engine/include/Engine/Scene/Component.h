#ifndef SCENE_COMPONENT_H
#define SCENE_COMPONENT_H

#include <cstdint>

namespace Engine {
class GameObject;
class Scene;
struct Collision2DInfo;

class Component {
public:
    static constexpr uint16_t kInvalidTypeID = 0xFFFF;
    static constexpr uint32_t kInvalidPhaseIndex = 0xFFFFFFFFu;

    virtual ~Component() = default;

    virtual void Awake() {}
    virtual void OnEnable() {}
    virtual void OnDisable() {}
    virtual void Start() {}
    virtual void Update(float /*deltaTime*/) {}
    virtual void FixedUpdate(float /*fixedDeltaTime*/) {}
    virtual void LateUpdate(float /*deltaTime*/) {}
    virtual void OnDestroy() {}

    // Object Pooling Lifecycle Hooks
    virtual void OnPoolAcquire() {}
    virtual void OnPoolRelease() {}

    // 2D Ground-plane physics & sensor callbacks
    virtual void OnCollisionEnter2D(const Collision2DInfo& /*info*/) {}
    virtual void OnCollisionExit2D(GameObject* /*other*/) {}
    virtual void OnTriggerEnter2D(GameObject* /*other*/) {}
    virtual void OnTriggerExit2D(GameObject* /*other*/) {}

    void SetEnabled(bool enabled) noexcept;
    [[nodiscard]] bool IsEnabled() const noexcept { return (m_Flags & kFlagEnabled) != 0; }
    [[nodiscard]] bool HasStarted() const noexcept { return (m_Flags & kFlagHasStarted) != 0; }
    [[nodiscard]] bool IsPendingRemoval() const noexcept { return (m_Flags & kFlagPendingRemoval) != 0; }
    [[nodiscard]] bool HasOverriddenStart() const noexcept { return (m_Flags & kFlagOverriddenStart) != 0; }
    [[nodiscard]] bool HasOverriddenUpdate() const noexcept { return (m_Flags & kFlagOverriddenUpdate) != 0; }
    [[nodiscard]] bool HasOverriddenFixedUpdate() const noexcept { return (m_Flags & kFlagOverriddenFixedUpdate) != 0; }
    [[nodiscard]] bool HasOverriddenLateUpdate() const noexcept { return (m_Flags & kFlagOverriddenLateUpdate) != 0; }

    [[nodiscard]] uint16_t GetTypeID() const noexcept { return m_TypeID; }
    [[nodiscard]] uint16_t GetBaseTypeID() const noexcept { return m_BaseTypeID; }

    [[nodiscard]] GameObject* GetGameObject() const noexcept { return m_GameObject; }

protected:
    void SetStarted(bool started) noexcept {
        if (started) {
            m_Flags |= kFlagHasStarted;
        } else {
            m_Flags &= static_cast<uint8_t>(~kFlagHasStarted);
        }
    }

private:
    friend class GameObject;
    friend class Scene;

    static constexpr uint8_t kFlagEnabled = 1u << 0;
    static constexpr uint8_t kFlagHasStarted = 1u << 1;
    static constexpr uint8_t kFlagPendingRemoval = 1u << 2;
    static constexpr uint8_t kFlagOverriddenStart = 1u << 3;
    static constexpr uint8_t kFlagOverriddenUpdate = 1u << 4;
    static constexpr uint8_t kFlagOverriddenFixedUpdate = 1u << 5;
    static constexpr uint8_t kFlagOverriddenLateUpdate = 1u << 6;

    GameObject* m_GameObject{ nullptr };
    uint16_t m_TypeID{ kInvalidTypeID };
    uint16_t m_BaseTypeID{ kInvalidTypeID };
    uint8_t m_Flags{ kFlagEnabled };
};
} // namespace Engine

#endif // SCENE_COMPONENT_H
