#include "Engine/Data/GameplayDefinitions.h"

namespace Engine {

bool ParseRootDefinition(const nlohmann::json& j, RootDefinition& out) {
    if (!j.is_object() || !j.contains("Id") || !j["Id"].is_string()) {
        return false;
    }
    out.Id = j["Id"].get<std::string>();
    if (out.Id.empty()) {
        return false;
    }
    out.Name = JsonHelper::Get(j, "Name", out.Id);
    out.Description = JsonHelper::Get(j, "Description", std::string{});
    out.Category = JsonHelper::Get(j, "Category", std::string("Physical"));
    out.MaxRank = JsonHelper::Get(j, "MaxRank", 5u);
    out.BaseCostAshes = JsonHelper::Get(j, "BaseCostAshes", 100u);
    out.CostMultiplier = JsonHelper::Get(j, "CostMultiplier", 1.5f);
    out.StatModifier = JsonHelper::Get(j, "StatModifier", std::string{});
    out.ModifierPerRank = JsonHelper::Get(j, "ModifierPerRank", 0.1f);
    out.Icon = JsonHelper::Get(j, "Icon", std::string{});
    return true;
}

bool ParseBranchDefinition(const nlohmann::json& j, BranchDefinition& out) {
    if (!j.is_object() || !j.contains("Id") || !j["Id"].is_string()) {
        return false;
    }
    out.Id = j["Id"].get<std::string>();
    if (out.Id.empty()) {
        return false;
    }
    out.Name = JsonHelper::Get(j, "Name", out.Id);
    out.Description = JsonHelper::Get(j, "Description", std::string{});
    out.Rarity = JsonHelper::Get(j, "Rarity", std::string("Common"));
    out.StatModifier = JsonHelper::Get(j, "StatModifier", std::string{});
    out.Value = JsonHelper::Get(j, "Value", 0.0f);
    out.Icon = JsonHelper::Get(j, "Icon", std::string{});

    out.Tags.clear();
    if (j.contains("Tags") && j["Tags"].is_array()) {
        for (const auto& tag : j["Tags"]) {
            if (tag.is_string()) {
                out.Tags.push_back(tag.get<std::string>());
            }
        }
    }
    return true;
}

bool ParseRuneDefinition(const nlohmann::json& j, RuneDefinition& out) {
    if (!j.is_object() || !j.contains("Id") || !j["Id"].is_string()) {
        return false;
    }
    out.Id = j["Id"].get<std::string>();
    if (out.Id.empty()) {
        return false;
    }
    out.Name = JsonHelper::Get(j, "Name", out.Id);
    out.Description = JsonHelper::Get(j, "Description", std::string{});
    out.FuelCost = JsonHelper::Get(j, "FuelCost", 10.0f);
    out.CooldownSec = JsonHelper::Get(j, "CooldownSec", 5.0f);
    out.Radius = JsonHelper::Get(j, "Radius", 6.0f);
    out.DurationSec = JsonHelper::Get(j, "DurationSec", 3.0f);
    out.Icon = JsonHelper::Get(j, "Icon", std::string{});
    return true;
}

bool ParseWeaponDefinition(const nlohmann::json& j, WeaponDefinition& out) {
    if (!j.is_object() || !j.contains("Id") || !j["Id"].is_string()) {
        return false;
    }
    out.Id = j["Id"].get<std::string>();
    if (out.Id.empty()) {
        return false;
    }
    out.WeaponType = JsonHelper::Get(j, "WeaponType", std::string("Maul"));
    out.Tier = JsonHelper::Get(j, "Tier", 1u);
    out.Name = JsonHelper::Get(j, "Name", out.Id);
    out.Damage = JsonHelper::Get(j, "Damage", 25.0f);
    out.SwingArcDeg = JsonHelper::Get(j, "SwingArcDeg", 120.0f);
    out.Reach = JsonHelper::Get(j, "Reach", 2.5f);
    out.KnockbackImpulse = JsonHelper::Get(j, "KnockbackImpulse", 18.0f);
    out.AttackRate = JsonHelper::Get(j, "AttackRate", 1.2f);
    out.Sprite = JsonHelper::Get(j, "Sprite", std::string{});
    return true;
}

bool ParseDropDefinition(const nlohmann::json& j, DropDefinition& out) {
    if (!j.is_object() || !j.contains("Id") || !j["Id"].is_string()) {
        return false;
    }
    out.Id = j["Id"].get<std::string>();
    if (out.Id.empty()) {
        return false;
    }
    out.Name = JsonHelper::Get(j, "Name", out.Id);
    out.Description = JsonHelper::Get(j, "Description", std::string{});
    out.WoodCost = JsonHelper::Get(j, "WoodCost", 4u);
    out.BuildTimeSec = JsonHelper::Get(j, "BuildTimeSec", 0.5f);
    out.Health = JsonHelper::Get(j, "Health", 100.0f);
    out.PrefabPath = JsonHelper::Get(j, "PrefabPath", std::string{});
    out.Icon = JsonHelper::Get(j, "Icon", std::string{});
    return true;
}

bool ParseEnemyDefinition(const nlohmann::json& j, EnemyDefinition& out) {
    if (!j.is_object() || !j.contains("Id") || !j["Id"].is_string()) {
        return false;
    }
    out.Id = j["Id"].get<std::string>();
    if (out.Id.empty()) {
        return false;
    }
    out.Name = JsonHelper::Get(j, "Name", out.Id);
    out.Archetype = JsonHelper::Get(j, "Archetype", std::string("Swarm"));
    out.Health = JsonHelper::Get(j, "Health", 40.0f);
    out.MoveSpeed = JsonHelper::Get(j, "MoveSpeed", 3.5f);
    out.Damage = JsonHelper::Get(j, "Damage", 10.0f);
    out.Mass = JsonHelper::Get(j, "Mass", 30.0f);
    out.LightVulnerability = JsonHelper::Get(j, "LightVulnerability", 1.0f);
    out.SpriteSheet = JsonHelper::Get(j, "SpriteSheet", std::string{});
    return true;
}

} // namespace Engine
