#ifndef SANDBOX_CHRONOS_RUNE_STRATEGY_H
#define SANDBOX_CHRONOS_RUNE_STRATEGY_H

#include "Scripts/Runes/IRuneStrategy.h"

namespace Sandbox {

class ChronosRuneStrategy final : public IRuneStrategy {
public:
    void Cast(const RuneCastContext& ctx) const override;
};

} // namespace Sandbox

#endif // SANDBOX_CHRONOS_RUNE_STRATEGY_H
