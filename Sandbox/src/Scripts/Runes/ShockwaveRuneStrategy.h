#ifndef SANDBOX_SHOCKWAVE_RUNE_STRATEGY_H
#define SANDBOX_SHOCKWAVE_RUNE_STRATEGY_H

#include "Scripts/Runes/IRuneStrategy.h"

namespace Sandbox {

class ShockwaveRuneStrategy final : public IRuneStrategy {
public:
    void Cast(const RuneCastContext& ctx) const override;
};

} // namespace Sandbox

#endif // SANDBOX_SHOCKWAVE_RUNE_STRATEGY_H
