#ifndef SANDBOX_GHOUL_ARCHETYPE_H
#define SANDBOX_GHOUL_ARCHETYPE_H

#include "Scripts/Enemies/IEnemyArchetype.h"

namespace Sandbox {

class GhoulArchetype final : public IEnemyArchetype {
public:
    [[nodiscard]] const char* GetTexturePath() const noexcept override;
};

} // namespace Sandbox

#endif // SANDBOX_GHOUL_ARCHETYPE_H
