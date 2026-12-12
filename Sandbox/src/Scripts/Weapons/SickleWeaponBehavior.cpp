#include "Scripts/Weapons/SickleWeaponBehavior.h"

#include <Engine/Utils/Logger.h>

#include <algorithm>

namespace Sandbox {

const WeaponArchetypeConfig& SickleWeaponBehavior::GetConfig() const noexcept {
    static constexpr WeaponArchetypeConfig kConfig{
        0.15f, 0.10f, 0.015f, 0.12f, 4.0f, true, 5, 3.0f, 0.95f, 1.2f, "assets/audio/sfx_maul_swing.wav"
    };
    return kConfig;
}

void SickleWeaponBehavior::OnSwingConnected(int& frenzyStacks, float& frenzyDecayTimer) const {
    ENGINE_TRACE_FUNC();
    const auto& cfg = GetConfig();
    frenzyStacks = std::min(cfg.MaxFrenzyStacks, frenzyStacks + 1);
    frenzyDecayTimer = cfg.FrenzyDecaySec;
    ENGINE_DEBUG("SickleWeaponBehavior: Frenzy stacks {}/{} (decay={:.2f}s)",
                 frenzyStacks, cfg.MaxFrenzyStacks, frenzyDecayTimer);
}

} // namespace Sandbox
