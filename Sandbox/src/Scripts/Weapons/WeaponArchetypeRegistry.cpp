#include "Scripts/Weapons/WeaponArchetypeRegistry.h"

#include "Scripts/Weapons/HalberdWeaponBehavior.h"
#include "Scripts/Weapons/IWeaponBehavior.h"
#include "Scripts/Weapons/MaulWeaponBehavior.h"
#include "Scripts/Weapons/SickleWeaponBehavior.h"

#include <Engine/Utils/Logger.h>

#include <unordered_map>

namespace Sandbox {

const IWeaponBehavior& WeaponArchetypeRegistry::Resolve(std::string_view weaponType) {
    static const MaulWeaponBehavior s_Maul;
    static const HalberdWeaponBehavior s_Halberd;
    static const SickleWeaponBehavior s_Sickle;

    static const std::unordered_map<std::string_view, const IWeaponBehavior*> kByType = {
        { "Maul", &s_Maul },
        { "Halberd", &s_Halberd },
        { "Sickle", &s_Sickle },
    };
    const auto it = kByType.find(weaponType);
    if (it != kByType.end()) {
        return *it->second;
    }
    ENGINE_WARN("WeaponArchetypeRegistry::Resolve: Unknown weaponType '{}', falling back to Maul", weaponType);
    return s_Maul;
}

} // namespace Sandbox
