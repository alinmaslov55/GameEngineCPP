#include "Scripts/Deployables/DeployableRegistry.h"

#include <Engine/Data/GameplayData.h>
#include <Engine/Utils/Logger.h>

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
    ENGINE_TRACE_FUNC();
    const auto* desc = Find(item);
    if (!desc) {
        ENGINE_WARN("DeployableRegistry::ResolveWoodCost unknown item {}", static_cast<int>(item));
        return 0;
    }
    if (Engine::GameplayData::IsInitialized()) {
        if (const auto* def = Engine::GameplayData::Drops().Find(desc->DropId)) {
            ENGINE_DEBUG("Resolved wood cost for item {} ('{}') = {} (GameplayData)",
                         static_cast<int>(item), desc->DropId ? desc->DropId : "", def->WoodCost);
            return static_cast<int>(def->WoodCost);
        }
    }
    ENGINE_DEBUG("Resolved wood cost for item {} = {} (fallback)",
                 static_cast<int>(item), desc->FallbackWoodCost);
    return desc->FallbackWoodCost;
}

float DeployableRegistry::ResolveMaxHealth(Engine::RadialWheelItem item) {
    ENGINE_TRACE_FUNC();
    const auto* desc = Find(item);
    if (!desc) {
        ENGINE_WARN("DeployableRegistry::ResolveMaxHealth unknown item {}", static_cast<int>(item));
        return 100.0f;
    }
    if (Engine::GameplayData::IsInitialized()) {
        if (const auto* def = Engine::GameplayData::Drops().Find(desc->DropId)) {
            if (def->Health > 0.0f) {
                ENGINE_DEBUG("Resolved max health for item {} ('{}') = {:.1f} (GameplayData)",
                             static_cast<int>(item), desc->DropId ? desc->DropId : "", def->Health);
                return def->Health;
            }
        }
    }
    ENGINE_DEBUG("Resolved max health for item {} = {:.1f} (fallback)",
                 static_cast<int>(item), desc->FallbackHealth);
    return desc->FallbackHealth;
}

} // namespace Sandbox
