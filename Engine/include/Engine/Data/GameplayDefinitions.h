#ifndef DATA_GAMEPLAYDEFINITIONS_H
#define DATA_GAMEPLAYDEFINITIONS_H

#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace Engine {

namespace JsonHelper {

template<typename T>
inline T Get(const nlohmann::json& j, const char* key, const T& defaultVal) {
    if (j.contains(key) && !j[key].is_null()) {
        try {
            return j[key].get<T>();
        } catch (...) {
            return defaultVal;
        }
    }
    return defaultVal;
}

} // namespace JsonHelper

// 1. Permanent Sanctuary Hub Progression Roots (16 Nodes)
struct RootDefinition {
    std::string Id;
    std::string Name;
    std::string Description;
    std::string Category = "Physical"; // "Physical" or "Spiritual"
    uint32_t MaxRank = 5;
    uint32_t BaseCostAshes = 100;
    float CostMultiplier = 1.5f;
    std::string StatModifier;
    float ModifierPerRank = 0.1f;
    std::string Icon;
};

bool ParseRootDefinition(const nlohmann::json& j, RootDefinition& out);

// 2. In-Run Shrine Buffs (24 Branches)
struct BranchDefinition {
    std::string Id;
    std::string Name;
    std::string Description;
    std::string Rarity = "Common"; // "Common", "Rare", "Epic", "Legendary"
    std::vector<std::string> Tags;
    std::string StatModifier;
    float Value = 0.0f;
    std::string Icon;
};

bool ParseBranchDefinition(const nlohmann::json& j, BranchDefinition& out);

// 3. Active Spells & Runes (4 Runes)
struct RuneDefinition {
    std::string Id;
    std::string Name;
    std::string Description;
    float FuelCost = 10.0f;
    float CooldownSec = 5.0f;
    float Radius = 6.0f;
    float DurationSec = 3.0f;
    std::string Icon;
};

bool ParseRuneDefinition(const nlohmann::json& j, RuneDefinition& out);

// 4. Weapons & Tiers (9 Entries: Maul, Halberd, Sickle x 3 tiers)
struct WeaponDefinition {
    std::string Id;
    std::string WeaponType = "Maul"; // "Maul", "Halberd", "Sickle"
    uint32_t Tier = 1;
    std::string Name;
    float Damage = 25.0f;
    float SwingArcDeg = 120.0f;
    float Reach = 2.5f;
    float KnockbackImpulse = 18.0f;
    float AttackRate = 1.2f;
    std::string Sprite;
};

bool ParseWeaponDefinition(const nlohmann::json& j, WeaponDefinition& out);

// 5. Deployables & Drops (4 Structures)
struct DropDefinition {
    std::string Id;
    std::string Name;
    std::string Description;
    uint32_t WoodCost = 4;
    float BuildTimeSec = 0.5f;
    float Health = 100.0f;
    std::string PrefabPath;
    std::string Icon;
};

bool ParseDropDefinition(const nlohmann::json& j, DropDefinition& out);

// 6. Enemy Archetypes (5 Mobs)
struct EnemyDefinition {
    std::string Id;
    std::string Name;
    std::string Archetype = "Swarm"; // "Swarm", "Jumper", "EliteStalker"
    float Health = 40.0f;
    float MoveSpeed = 3.5f;
    float Damage = 10.0f;
    float Mass = 30.0f;
    float LightVulnerability = 1.0f;
    std::string SpriteSheet;
};

bool ParseEnemyDefinition(const nlohmann::json& j, EnemyDefinition& out);

} // namespace Engine

#endif // DATA_GAMEPLAYDEFINITIONS_H
