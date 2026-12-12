#include "Scripts/Sanctuary/RunePedestalBehavior.h"

#include "Scripts/Runes/RuneCasterComponent.h"
#include "Scripts/Progression/RunSessionManager.h"

#include <Engine/Scene/ECS/GameObject.h>

#include <array>

namespace Sandbox {

const char* RunePedestalBehavior::GetPromptText() const noexcept {
    return "[E] Swap Rune";
}

bool RunePedestalBehavior::Interact(Engine::Scene& scene, Engine::GameObject& player) {
    static constexpr std::array<const char*, 4> kRunes = {
        "rune_ignite", "rune_chronos", "rune_shockwave", "rune_consecrate"
    };
    auto& session = RunSessionManager::Get();
    m_Index = (m_Index + 1u) % kRunes.size();
    session.SelectedRuneId = kRunes[m_Index];
    if (auto* rc = player.GetComponent<RuneCasterComponent>()) {
        rc->EquipRune(session.SelectedRuneId);
    }
    session.AutosaveMilestone(&scene);
    return true;
}

} // namespace Sandbox
