#ifndef SANDBOX_RUNE_REGISTRY_H
#define SANDBOX_RUNE_REGISTRY_H

#include <string_view>

namespace Engine {
struct RuneDefinition;
} // namespace Engine

namespace Sandbox {

class IRuneStrategy;

class RuneRegistry {
public:
    [[nodiscard]] static const IRuneStrategy* FindStrategy(std::string_view runeId);
    static bool TryGetFallbackDefinition(std::string_view runeId, Engine::RuneDefinition& outDef);
};

} // namespace Sandbox

#endif // SANDBOX_RUNE_REGISTRY_H
