#ifndef SANDBOX_MAUL_WEAPON_BEHAVIOR_H
#define SANDBOX_MAUL_WEAPON_BEHAVIOR_H

#include "Scripts/Weapons/IWeaponBehavior.h"

namespace Sandbox {

class MaulWeaponBehavior final : public IWeaponBehavior {
public:
    [[nodiscard]] const WeaponArchetypeConfig& GetConfig() const noexcept override;
};

} // namespace Sandbox

#endif // SANDBOX_MAUL_WEAPON_BEHAVIOR_H
