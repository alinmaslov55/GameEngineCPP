#ifndef SANDBOX_STAT_MODIFIER_REGISTRY_H
#define SANDBOX_STAT_MODIFIER_REGISTRY_H

#include "Scripts/Player/PlayerStatsComponent.h"

#include <cstdint>
#include <string_view>
#include <unordered_map>

namespace Engine {
class GameObject;
} // namespace Engine

namespace Sandbox {

class HealthComponent;
class TorchComponent;
class WeaponController;

enum class StatModifierKey : uint16_t {
    MaxHealth = 0,
    BaseDamage,
    DamageReduction,
    MoveSpeed,
    AttackRate,
    KnockbackImpulse,
    KnockbackResistance,
    WoodHarvestRate,
    OreHarvestRate,
    RepairEfficiency,
    MaxTorchFuel,
    MaxFuel,
    FuelDepletionRate,
    SlowBurnRate,
    VisionRadius,
    AshAttractionRange,
    AshGainMultiplier,
    RuneCooldownReduction,
    AuraDamage,
    SecondChanceRevive,
    StartingWood,
    BurnDamageOnHit,
    SwingArcDeg,
    ReflectDamageRatio,
    FuelOnKill,
    RunePowerMultiplier,
    DeployableHealthBonus,
    SpeedOnKill,
    StackingAttackSpeed,
    FireWaveDamage,
    BlindDuration,
    HealOnBurnKill,
    HyperArmorDuration,
    BonusRuneCharges,
    AshFrenzyBoost,
    QuakeRadius,
    BeaconRegenRate
};

struct ModifierApplyContext {
    Engine::GameObject& Player;
    PlayerStatsComponent* Stats = nullptr;
    HealthComponent* Health = nullptr;
    TorchComponent* Torch = nullptr;
    WeaponController* Weapon = nullptr;
    StatLayer Layer = StatLayer::Run;
};

/// @brief Shared dispatch registry for all roots.json and branches.json StatModifier keys.
class StatModifierRegistry {
public:
    using ApplyFn = void (*)(const ModifierApplyContext&, float);

    [[nodiscard]] static TorchComponent* FindTorch(Engine::GameObject& player) noexcept;
    [[nodiscard]] static bool TryParseKey(std::string_view name, StatModifierKey& outKey) noexcept;
    [[nodiscard]] static bool IsSupported(std::string_view key) noexcept;

    static bool Apply(Engine::GameObject& player,
                      StatModifierKey key,
                      float value,
                      StatLayer layer = StatLayer::Run);

    static bool Apply(Engine::GameObject& player,
                      std::string_view key,
                      float value,
                      StatLayer layer = StatLayer::Run);

private:
    [[nodiscard]] static const std::unordered_map<std::string_view, StatModifierKey>& GetKeyMap();
    [[nodiscard]] static const std::unordered_map<StatModifierKey, ApplyFn>& GetTable();
};

} // namespace Sandbox

#endif // SANDBOX_STAT_MODIFIER_REGISTRY_H
