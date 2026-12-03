#ifndef SCENE_ENTITY_TAG_H
#define SCENE_ENTITY_TAG_H

#include <cstdint>
#include <string_view>

namespace Engine {

enum class EntityTag : uint16_t {
    Untagged = 0,
    Player,
    Enemy,
    Companion,
    Foliage,
    HarvestableTree,
    DestructibleProp,
    TacticalStructure,
    SafeZoneBrazier,
    Shrine,
    ResourcePickup,
    Projectile
};

inline constexpr size_t kEntityTagCount = 12;

namespace EntityLayer {
    constexpr uint32_t Default       = 1U << 0;
    constexpr uint32_t Environment   = 1U << 1;
    constexpr uint32_t LowObstacle   = 1U << 2;
    constexpr uint32_t Player        = 1U << 3;
    constexpr uint32_t Enemy         = 1U << 4;
    constexpr uint32_t Companion     = 1U << 5;
    constexpr uint32_t PlayerHitbox  = 1U << 6;
    constexpr uint32_t EnemyHitbox   = 1U << 7;
    constexpr uint32_t Projectile    = 1U << 8;
    constexpr uint32_t Pickup        = 1U << 9;
    constexpr uint32_t All           = 0xFFFFFFFFU;
}

const char* EntityTagToString(EntityTag tag) noexcept;
EntityTag StringToEntityTag(std::string_view str) noexcept;

} // namespace Engine

#endif // SCENE_ENTITY_TAG_H
