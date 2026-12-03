#include "Scripts/EnemyArchetypeRegistry.h"

#include "Scripts/GhoulArchetype.h"
#include "Scripts/IEnemyArchetype.h"
#include "Scripts/JiangshiArchetype.h"
#include "Scripts/ThrallArchetype.h"
#include "Scripts/WendigoArchetype.h"
#include "Scripts/WispArchetype.h"

#include <unordered_map>

namespace Sandbox {

const IEnemyArchetype& EnemyArchetypeRegistry::Resolve(std::string_view enemyId,
                                                       std::string_view archetypeTag) {
    static const GhoulArchetype s_Ghoul;
    static const ThrallArchetype s_Thrall;
    static const JiangshiArchetype s_Jiangshi;
    static const WispArchetype s_Wisp;
    static const WendigoArchetype s_Wendigo;

    static const std::unordered_map<std::string_view, const IEnemyArchetype*> kById = {
        { "enemy_ghoul", &s_Ghoul },
        { "enemy_thrall", &s_Thrall },
        { "enemy_jiangshi", &s_Jiangshi },
        { "enemy_wisp", &s_Wisp },
        { "enemy_wendigo", &s_Wendigo },
    };
    if (const auto it = kById.find(enemyId); it != kById.end()) {
        return *it->second;
    }
    if (archetypeTag == "Jumper") return s_Jiangshi;
    if (archetypeTag == "EliteStalker") return s_Wendigo;
    return s_Ghoul;
}

} // namespace Sandbox
