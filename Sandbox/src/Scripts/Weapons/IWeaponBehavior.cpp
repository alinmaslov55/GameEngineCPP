#include "Scripts/Weapons/IWeaponBehavior.h"

namespace Sandbox {

void IWeaponBehavior::OnTargetHit(Engine::GameObject& /*target*/) const {}

void IWeaponBehavior::OnSwingConnected(int& /*frenzyStacks*/, float& /*frenzyDecayTimer*/) const {}

} // namespace Sandbox
