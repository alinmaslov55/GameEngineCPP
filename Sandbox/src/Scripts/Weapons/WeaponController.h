#ifndef SANDBOX_WEAPON_CONTROLLER_H
#define SANDBOX_WEAPON_CONTROLLER_H

#include <Engine/Data/GameplayDefinitions.h>
#include <Engine/Scene/ECS/Component.h>
#include <glm/vec2.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Engine {
class GameObject;
} // namespace Engine

namespace Sandbox {

class IWeaponBehavior;

class WeaponController final : public Engine::Component {
public:
    enum class SwingPhase : uint8_t {
        Idle = 0,
        Windup,
        ActiveCleave,
        Recovery
    };

    std::string InitialWeaponId = "weapon_maul_t1";

    void Awake() override;
    bool EquipWeapon(std::string_view weaponId);

    [[nodiscard]] const Engine::WeaponDefinition& GetEquippedWeapon() const noexcept;
    [[nodiscard]] SwingPhase GetSwingPhase() const noexcept;
    [[nodiscard]] bool IsAttackBuffered() const noexcept;
    [[nodiscard]] uint32_t GetLastHitCount() const noexcept;
    [[nodiscard]] int GetFrenzyStacks() const noexcept;
    [[nodiscard]] float GetMovementSpeedMultiplier() const noexcept;
    [[nodiscard]] bool IsFacingLocked() const noexcept;

    void AddSwingArcBonus(float extraDeg) noexcept;
    void SetAimOverrideXZ(const glm::vec2& aimXZ) noexcept;
    void ClearAimOverrideXZ() noexcept;

    bool RequestAttack();
    bool CancelForDodge() noexcept;
    void Update(float deltaTime) override;

private:
    void StartSwing();
    void ExecuteActiveCleave();

    Engine::WeaponDefinition m_Weapon;
    const IWeaponBehavior* m_Behavior = nullptr;
    SwingPhase m_Phase = SwingPhase::Idle;
    float m_PhaseTimer = 0.0f;
    float m_WindupDuration = 0.15f;
    float m_RecoveryDuration = 0.35f;
    bool m_AttackBuffered = false;
    uint32_t m_LastHitCount = 0;
    int m_FrenzyStacks = 0;
    float m_FrenzyDecayTimer = 0.0f;
    bool m_HasAimOverride = false;
    glm::vec2 m_AimOverrideXZ{ 1.0f, 0.0f };
    bool m_HasCommittedSwingAim = false;
    glm::vec2 m_CommittedSwingAimXZ{ 1.0f, 0.0f };
    std::vector<Engine::GameObject*> m_HitScratch;
};

} // namespace Sandbox

#endif // SANDBOX_WEAPON_CONTROLLER_H
