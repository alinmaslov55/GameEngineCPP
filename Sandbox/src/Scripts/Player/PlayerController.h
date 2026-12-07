#ifndef PLAYER_CONTROLLER_H
#define PLAYER_CONTROLLER_H

#include <Engine/Particles/ParticleSystem.h>
#include <Engine/Scene/ECS/Component.h>
#include <glm/glm.hpp>

#include <cstddef>
#include <string_view>
#include <vector>

namespace Engine {
class CameraComponent;
class GameObject;
class Transform;
} // namespace Engine

namespace Sandbox {

class PlayerController final : public Engine::Component {
public:
    float moveSpeed = 4.2f;
    float jumpForce = 7.0f;

    // Dodge Roll parameters
    float dodgeSpeed = 11.5f;
    float dodgeDuration = 0.22f;
    float dodgeCooldown = 0.65f;
    float dodgeBufferWindow = 0.12f;
    float dodgeHopVelocity = 4.2f;
    float dodgeLinearDamping = 1.5f;

    // Socket layout offsets
    float torchSocketDistance = 0.55f;
    float torchSocketHeight = 0.85f;
    float weaponSocketDistance = 0.65f;
    float weaponSocketHeight = 0.55f;

    // Dynamic zoom pack-density range
    float packZoomRadius = 10.0f;
    float packZoomMaxEnemies = 12.0f;

    Engine::ParticleProps m_DustProps;

    void Awake() override;

    [[nodiscard]] glm::vec3 GetMovementInput() const;
    bool TriggerDodgeRoll(const glm::vec2& directionXZ);
    void TriggerImpactFeedback(float trauma01, const glm::vec2& directionalKickXZ = glm::vec2(0.0f));

    [[nodiscard]] bool IsDodging() const noexcept;
    [[nodiscard]] bool IsInvulnerable() const noexcept;
    [[nodiscard]] float GetDodgeCooldownRemaining() const noexcept;
    [[nodiscard]] const glm::vec2& GetAimDirectionXZ() const noexcept;
    [[nodiscard]] const glm::vec2& GetLastFacingXZ() const noexcept;
    [[nodiscard]] float GetEffectiveMoveSpeed() const noexcept;

    void FixedUpdate(float fixedDt) override;
    void Update(float deltaTime) override;

private:
    void ResolveCameraBasis(glm::vec3& outRightXZ, glm::vec3& outForwardXZ) const;
    Engine::Transform* FindChildByName(Engine::Transform* parent, std::string_view name) const noexcept;
    void UpdateAimAndSockets(Engine::Transform* transform, const Engine::CameraComponent* selfCam, float deltaTime);

    float m_FallbackVerticalVelocity = 0.0f;
    float m_DustTimer = 0.0f;
    float m_DodgeTimer = 0.0f;
    float m_DodgeCooldownTimer = 0.0f;
    float m_DodgeBufferTimer = 0.0f;
    float m_InvulnTimer = 0.0f;
    float m_EffectiveMoveSpeed = 4.2f;
    float m_PackZoomTimer = 0.0f;
    float m_CachedPackZoom01 = 0.0f;
    bool m_PackZoomInitialized = false;
    Engine::Transform* m_TorchSocket = nullptr;
    Engine::Transform* m_WeaponSocket = nullptr;
    size_t m_CachedChildCount = 0;
    bool m_SocketsResolved = false;
    glm::vec2 m_LastFacingXZ{ 0.0f, 1.0f };
    glm::vec2 m_AimDirectionXZ{ 0.0f, 1.0f };
    glm::vec2 m_DodgeDirXZ{ 0.0f, 1.0f };
    glm::vec2 m_BufferedDodgeDirXZ{ 0.0f, 1.0f };
    std::vector<Engine::GameObject*> m_NearbyEnemiesScratch;
};

} // namespace Sandbox

#endif // PLAYER_CONTROLLER_H
