#ifndef SANDBOX_IGNITION_RUNE_STRATEGY_H
#define SANDBOX_IGNITION_RUNE_STRATEGY_H

#include "Scripts/Runes/IRuneStrategy.h"

namespace Sandbox {

class IgnitionRuneStrategy final : public IRuneStrategy {
public:
    void Cast(const RuneCastContext& ctx) const override;
};

} // namespace Sandbox

#endif // SANDBOX_IGNITION_RUNE_STRATEGY_H
