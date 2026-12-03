#ifndef SANDBOX_SICKLE_WEAPON_BEHAVIOR_H
#define SANDBOX_SICKLE_WEAPON_BEHAVIOR_H

#include "Scripts/Weapons/IWeaponBehavior.h"

namespace Sandbox {

class SickleWeaponBehavior final : public IWeaponBehavior {
public:
    [[nodiscard]] const WeaponArchetypeConfig& GetConfig() const noexcept override;
    void OnSwingConnected(int& frenzyStacks, float& frenzyDecayTimer) const override;
};

} // namespace Sandbox

#endif // SANDBOX_SICKLE_WEAPON_BEHAVIOR_H
