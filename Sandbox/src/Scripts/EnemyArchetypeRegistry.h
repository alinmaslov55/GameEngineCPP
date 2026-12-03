#ifndef SANDBOX_ENEMY_ARCHETYPE_REGISTRY_H
#define SANDBOX_ENEMY_ARCHETYPE_REGISTRY_H

#include <string_view>

namespace Sandbox {

class IEnemyArchetype;

class EnemyArchetypeRegistry {
public:
    [[nodiscard]] static const IEnemyArchetype& Resolve(std::string_view enemyId,
                                                        std::string_view archetypeTag = {});
};

} // namespace Sandbox

#endif // SANDBOX_ENEMY_ARCHETYPE_REGISTRY_H
