#ifndef SANDBOX_RUNE_CASTER_COMPONENT_H
#define SANDBOX_RUNE_CASTER_COMPONENT_H

#include <Engine/Data/GameplayDefinitions.h>
#include <Engine/Scene/ECS/Component.h>

#include <string>

namespace Sandbox {

class TorchComponent;

class RuneCasterComponent final : public Engine::Component {
public:
    void Awake() override;

    bool EquipRune(const std::string& runeId);

    [[nodiscard]] const Engine::RuneDefinition& GetEquippedRune() const noexcept;
    [[nodiscard]] float GetCooldownRemaining() const noexcept;

    bool TryCastRune();

    void Update(float deltaTime) override;

private:
    [[nodiscard]] TorchComponent* ResolveTorch() const noexcept;

    Engine::RuneDefinition m_EquippedRune{ "rune_ignite", "Rune of Ignition", "", 15.0f, 4.0f, 5.0f, 3.5f, "" };
    float m_CooldownTimer = 0.0f;
};

} // namespace Sandbox

#endif // SANDBOX_RUNE_CASTER_COMPONENT_H
