#ifndef SANDBOX_CONSECRATION_RUNE_STRATEGY_H
#define SANDBOX_CONSECRATION_RUNE_STRATEGY_H

#include "Scripts/Runes/IRuneStrategy.h"

namespace Sandbox {

class ConsecrationRuneStrategy final : public IRuneStrategy {
public:
    void Cast(const RuneCastContext& ctx) const override;
};

} // namespace Sandbox

#endif // SANDBOX_CONSECRATION_RUNE_STRATEGY_H
