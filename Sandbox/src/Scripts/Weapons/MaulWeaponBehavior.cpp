#include "Scripts/Weapons/MaulWeaponBehavior.h"

namespace Sandbox {

const WeaponArchetypeConfig& MaulWeaponBehavior::GetConfig() const noexcept {
    static constexpr WeaponArchetypeConfig kConfig{
        0.28f, 0.25f, 0.045f, 0.38f, 0.0f, false, 0, 0.0f, 0.70f, 3.5f, "assets/audio/sfx_maul_swing.wav"
    };
    return kConfig;
}

} // namespace Sandbox
