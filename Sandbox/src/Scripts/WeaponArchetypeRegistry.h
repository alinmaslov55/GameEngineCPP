#ifndef SANDBOX_WEAPON_ARCHETYPE_REGISTRY_H
#define SANDBOX_WEAPON_ARCHETYPE_REGISTRY_H

#include <string_view>

namespace Sandbox {

class IWeaponBehavior;

class WeaponArchetypeRegistry {
public:
    [[nodiscard]] static const IWeaponBehavior& Resolve(std::string_view weaponType);
};

} // namespace Sandbox

#endif // SANDBOX_WEAPON_ARCHETYPE_REGISTRY_H
