#include "Scripts/Sanctuary/WeaponRackBehavior.h"

#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/Weapons/WeaponController.h"

#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Utils/Logger.h>

#include <array>

namespace Sandbox {

const char* WeaponRackBehavior::GetPromptText() const noexcept {
    return "[E] Swap Weapon";
}

bool WeaponRackBehavior::Interact(Engine::Scene& scene, Engine::GameObject& player) {
    ENGINE_TRACE_FUNC();
    static constexpr std::array<const char*, 3> kWeapons = {
        "weapon_maul_t1", "weapon_halberd_t1", "weapon_sickle_t1"
    };
    auto& session = RunSessionManager::Get();
    m_Index = (m_Index + 1u) % kWeapons.size();
    session.SelectedWeaponId = kWeapons[m_Index];
    if (auto* wc = player.GetComponent<WeaponController>()) {
        if (!wc->EquipWeapon(session.SelectedWeaponId)) {
            ENGINE_WARN("WeaponRack::Interact: Failed to equip weapon '{}' on '{}'",
                session.SelectedWeaponId, player.GetName());
        }
    } else {
        ENGINE_WARN("WeaponRack::Interact: Player '{}' missing WeaponController", player.GetName());
    }
    ENGINE_INFO("WeaponRack: Swapped weapon to '{}' (index={})", session.SelectedWeaponId, m_Index);
    session.AutosaveMilestone(&scene);
    return true;
}

} // namespace Sandbox
