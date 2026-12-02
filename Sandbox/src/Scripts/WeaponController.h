#ifndef SANDBOX_WEAPON_CONTROLLER_H
#define SANDBOX_WEAPON_CONTROLLER_H

#include <Engine/Data/GameplayDefinitions.h>
#include <Engine/Scene/Component.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Engine {
class GameObject;
} // namespace Engine

namespace Sandbox {

class IWeaponBehavior;

class IWeaponArchetype;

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

    [[nodiscard]] const Engine::WeaponDefinition& GetEquippedWeapon() const noexcept { return m_Weapon; }
    [[nodiscard]] SwingPhase GetSwingPhase() const noexcept { return m_Phase; }
    [[nodiscard]] bool IsAttackBuffered() const noexcept { return m_AttackBuffered; }
    [[nodiscard]] uint32_t GetLastHitCount() const noexcept { return m_LastHitCount; }
    [[nodiscard]] int GetFrenzyStacks() const noexcept { return m_FrenzyStacks; }

    void AddSwingArcBonus(float extraDeg) noexcept {
        if (std::isfinite(extraDeg) && extraDeg > 0.0f) {
            m_Weapon.SwingArcDeg = std::min(360.0f, m_Weapon.SwingArcDeg + extraDeg);
        }
    }

    void SetAimOverrideXZ(const glm::vec2& aimXZ) noexcept {
        m_HasAimOverride = true;
        m_AimOverrideXZ = aimXZ;
    }
    void ClearAimOverrideXZ() noexcept { m_HasAimOverride = false; }

    bool RequestAttack();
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
    std::vector<Engine::GameObject*> m_HitScratch;
};

} // namespace Sandbox

#endif // SANDBOX_WEAPON_CONTROLLER_H
