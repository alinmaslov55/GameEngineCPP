#include "Scripts/Runes/RuneRegistry.h"

#include "Scripts/Runes/ChronosRuneStrategy.h"
#include "Scripts/Runes/ConsecrationRuneStrategy.h"
#include "Scripts/Runes/IgnitionRuneStrategy.h"
#include "Scripts/Runes/IRuneStrategy.h"
#include "Scripts/Runes/ShockwaveRuneStrategy.h"

#include <Engine/Data/GameplayDefinitions.h>

#include <unordered_map>

namespace Sandbox {

const IRuneStrategy* RuneRegistry::FindStrategy(std::string_view runeId) {
    static const IgnitionRuneStrategy s_Ignite;
    static const ChronosRuneStrategy s_Chronos;
    static const ShockwaveRuneStrategy s_Shockwave;
    static const ConsecrationRuneStrategy s_Consecrate;

    static const std::unordered_map<std::string_view, const IRuneStrategy*> kStrategies = {
        { "rune_ignite", &s_Ignite },
        { "rune_chronos", &s_Chronos },
        { "rune_shockwave", &s_Shockwave },
        { "rune_consecrate", &s_Consecrate },
    };
    const auto it = kStrategies.find(runeId);
    return (it != kStrategies.end()) ? it->second : nullptr;
}

bool RuneRegistry::TryGetFallbackDefinition(std::string_view runeId, Engine::RuneDefinition& outDef) {
    static const std::unordered_map<std::string_view, Engine::RuneDefinition> kFallbacks = {
        { "rune_ignite", { "rune_ignite", "Rune of Ignition", "", 15.0f, 4.0f, 5.0f, 3.5f, "" } },
        { "rune_chronos", { "rune_chronos", "Rune of Chronos", "", 20.0f, 8.0f, 7.0f, 4.0f, "" } },
        { "rune_shockwave", { "rune_shockwave", "Rune of Shockwave", "", 12.0f, 3.5f, 6.0f, 0.5f, "" } },
        { "rune_consecrate", { "rune_consecrate", "Rune of Consecration", "", 25.0f, 10.0f, 8.0f, 6.0f, "" } },
    };
    const auto it = kFallbacks.find(runeId);
    if (it == kFallbacks.end()) {
        return false;
    }
    outDef = it->second;
    return true;
}

} // namespace Sandbox
