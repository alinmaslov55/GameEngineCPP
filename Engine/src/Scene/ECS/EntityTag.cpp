#include "Engine/Scene/ECS/EntityTag.h"

namespace Engine {

const char* EntityTagToString(EntityTag tag) noexcept {
    switch (tag) {
        case EntityTag::Player:            return "Player";
        case EntityTag::Enemy:             return "Enemy";
        case EntityTag::Companion:         return "Companion";
        case EntityTag::Foliage:           return "Foliage";
        case EntityTag::HarvestableTree:   return "HarvestableTree";
        case EntityTag::DestructibleProp:  return "DestructibleProp";
        case EntityTag::TacticalStructure: return "TacticalStructure";
        case EntityTag::SafeZoneBrazier:   return "SafeZoneBrazier";
        case EntityTag::Shrine:            return "Shrine";
        case EntityTag::ResourcePickup:    return "ResourcePickup";
        case EntityTag::Projectile:        return "Projectile";
        case EntityTag::Untagged:
        default:                           return "Untagged";
    }
}

EntityTag StringToEntityTag(std::string_view str) noexcept {
    if (str == "Player")            return EntityTag::Player;
    if (str == "Enemy")             return EntityTag::Enemy;
    if (str == "Companion")         return EntityTag::Companion;
    if (str == "Foliage")           return EntityTag::Foliage;
    if (str == "HarvestableTree")   return EntityTag::HarvestableTree;
    if (str == "DestructibleProp")  return EntityTag::DestructibleProp;
    if (str == "TacticalStructure") return EntityTag::TacticalStructure;
    if (str == "SafeZoneBrazier")   return EntityTag::SafeZoneBrazier;
    if (str == "Shrine")            return EntityTag::Shrine;
    if (str == "ResourcePickup")    return EntityTag::ResourcePickup;
    if (str == "Projectile")        return EntityTag::Projectile;
    return EntityTag::Untagged;
}

} // namespace Engine
