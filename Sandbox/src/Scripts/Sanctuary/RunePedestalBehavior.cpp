#include "Scripts/Sanctuary/RunePedestalBehavior.h"

#include "Scripts/Runes/RuneCasterComponent.h"
#include "Scripts/Progression/RunSessionManager.h"

#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Utils/Logger.h>

#include <array>

namespace Sandbox {

const char* RunePedestalBehavior::GetPromptText() const noexcept {
    return "[E] Swap Rune";
}

bool RunePedestalBehavior::Interact(Engine::Scene& scene, Engine::GameObject& player) {
    ENGINE_TRACE_FUNC();
    static constexpr std::array<const char*, 4> kRunes = {
        "rune_ignite", "rune_chronos", "rune_shockwave", "rune_consecrate"
    };
    auto& session = RunSessionManager::Get();
    m_Index = (m_Index + 1u) % kRunes.size();
    session.SelectedRuneId = kRunes[m_Index];
    if (auto* rc = player.GetComponent<RuneCasterComponent>()) {
        if (!rc->EquipRune(session.SelectedRuneId)) {
            ENGINE_WARN("RunePedestal::Interact: Failed to equip rune '{}' on '{}'",
                session.SelectedRuneId, player.GetName());
        }
    } else {
        ENGINE_WARN("RunePedestal::Interact: Player '{}' missing RuneCasterComponent", player.GetName());
    }
    ENGINE_INFO("RunePedestal: Swapped rune to '{}' (index={})", session.SelectedRuneId, m_Index);
    session.AutosaveMilestone(&scene);
    return true;
}

} // namespace Sandbox
