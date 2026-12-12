#include "Scripts/Weapons/HalberdWeaponBehavior.h"

#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Utils/Logger.h>

namespace Sandbox {

const WeaponArchetypeConfig& HalberdWeaponBehavior::GetConfig() const noexcept {
    static constexpr WeaponArchetypeConfig kConfig{
        0.20f, 0.35f, 0.030f, 0.24f, 0.0f, false, 0, 0.0f, 0.80f, 2.2f, "assets/audio/sfx_maul_swing.wav"
    };
    return kConfig;
}

void HalberdWeaponBehavior::OnTargetHit(Engine::GameObject& target) const {
    ENGINE_TRACE_FUNC();
    if (auto* targetRb = target.GetComponent<Engine::Rigidbody2D>();
        targetRb && targetRb->VerticalVelocity > 0.0f) {
        // Interrupt hopping enemies (e.g. Jiangshi) mid-air
        ENGINE_DEBUG("HalberdWeaponBehavior: Interrupted airborne target '{}' (verticalVel={:.2f} -> 0)",
                     target.GetName(), targetRb->VerticalVelocity);
        targetRb->VerticalVelocity = 0.0f;
    }
}

} // namespace Sandbox
