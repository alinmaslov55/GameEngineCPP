#ifndef SANDBOX_I_WEAPON_BEHAVIOR_H
#define SANDBOX_I_WEAPON_BEHAVIOR_H

namespace Engine {
class GameObject;
} // namespace Engine

namespace Sandbox {

struct WeaponArchetypeConfig {
    float WindupFraction = 0.25f;
    float StunSec = 0.20f;
    float HitStopSec = 0.030f;
    float Trauma = 0.24f;
    float InnateBurnDPS = 0.0f;
    bool IsFire = false;
    int MaxFrenzyStacks = 0;
    float FrenzyDecaySec = 3.0f;
    float WindupMoveSpeedMultiplier = 0.80f;
    float CleaveLungeImpulse = 2.5f;
    const char* SwingSfxPath = "assets/audio/sfx_maul_swing.wav";
};

/// @brief Non-Component strategy interface for weapon-type combat hooks (0 ComponentMask128 bits).
class IWeaponBehavior {
public:
    virtual ~IWeaponBehavior() = default;

    [[nodiscard]] virtual const WeaponArchetypeConfig& GetConfig() const noexcept = 0;
    virtual void OnTargetHit(Engine::GameObject& target) const;
    virtual void OnSwingConnected(int& frenzyStacks, float& frenzyDecayTimer) const;
};

} // namespace Sandbox

#endif // SANDBOX_I_WEAPON_BEHAVIOR_H
