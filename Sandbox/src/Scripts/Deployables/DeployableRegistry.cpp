#include "Scripts/Deployables/DeployableRegistry.h"

#include <Engine/Data/GameplayData.h>

namespace Sandbox {

const std::array<DeployableDescriptor, 4>& DeployableRegistry::All() noexcept {
    return kEntries;
}

const DeployableDescriptor* DeployableRegistry::Find(Engine::RadialWheelItem item) noexcept {
    for (const auto& entry : kEntries) {
        if (entry.Item == item) {
            return &entry;
        }
    }
    return nullptr;
}

int DeployableRegistry::ResolveWoodCost(Engine::RadialWheelItem item) {
    const auto* desc = Find(item);
    if (!desc) {
        return 0;
    }
    if (Engine::GameplayData::IsInitialized()) {
        if (const auto* def = Engine::GameplayData::Drops().Find(desc->DropId)) {
            return static_cast<int>(def->WoodCost);
        }
    }
    return desc->FallbackWoodCost;
}

float DeployableRegistry::ResolveMaxHealth(Engine::RadialWheelItem item) {
    const auto* desc = Find(item);
    if (!desc) {
        return 100.0f;
    }
    if (Engine::GameplayData::IsInitialized()) {
        if (const auto* def = Engine::GameplayData::Drops().Find(desc->DropId)) {
            if (def->Health > 0.0f) {
                return def->Health;
            }
        }
    }
    return desc->FallbackHealth;
}

} // namespace Sandbox
