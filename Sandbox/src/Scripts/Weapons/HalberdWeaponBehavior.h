#ifndef SANDBOX_HALBERD_WEAPON_BEHAVIOR_H
#define SANDBOX_HALBERD_WEAPON_BEHAVIOR_H

#include "Scripts/Weapons/IWeaponBehavior.h"

namespace Sandbox {

class HalberdWeaponBehavior final : public IWeaponBehavior {
public:
    [[nodiscard]] const WeaponArchetypeConfig& GetConfig() const noexcept override;
    void OnTargetHit(Engine::GameObject& target) const override;
};

} // namespace Sandbox

#endif // SANDBOX_HALBERD_WEAPON_BEHAVIOR_H
