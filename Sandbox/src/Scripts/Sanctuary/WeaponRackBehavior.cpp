#include "Scripts/Sanctuary/WeaponRackBehavior.h"

#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/Weapons/WeaponController.h"

#include <Engine/Scene/ECS/GameObject.h>

#include <array>

namespace Sandbox {

const char* WeaponRackBehavior::GetPromptText() const noexcept {
    return "[E] Swap Weapon";
}

bool WeaponRackBehavior::Interact(Engine::Scene& scene, Engine::GameObject& player) {
    static constexpr std::array<const char*, 3> kWeapons = {
        "weapon_maul_t1", "weapon_halberd_t1", "weapon_sickle_t1"
    };
    auto& session = RunSessionManager::Get();
    m_Index = (m_Index + 1u) % kWeapons.size();
    session.SelectedWeaponId = kWeapons[m_Index];
    if (auto* wc = player.GetComponent<WeaponController>()) {
        wc->EquipWeapon(session.SelectedWeaponId);
    }
    session.AutosaveMilestone(&scene);
    return true;
}

} // namespace Sandbox
