#ifndef SANDBOX_DEPLOYABLE_REGISTRY_H
#define SANDBOX_DEPLOYABLE_REGISTRY_H

#include <Engine/UI/Widgets/UIRadialWheelComponent.h>
#include <SDL3/SDL_scancode.h>

#include <array>

namespace Sandbox {

struct DeployableDescriptor {
    Engine::RadialWheelItem Item = Engine::RadialWheelItem::None;
    const char* DropId = "";
    const char* DisplayName = "DeployableStructure";
    int FallbackWoodCost = 0;
    float FallbackHealth = 100.0f;
    const char* FallbackPrefabPath = "";
    SDL_Scancode Hotkey = SDL_SCANCODE_UNKNOWN;
    const char* TexturePath = nullptr;
};

class DeployableRegistry {
public:
    static constexpr std::array<DeployableDescriptor, 4> kEntries = {{
        { Engine::RadialWheelItem::SplinterBarricade, "drop_barricade", "Splinter Barricade", 4, 120.0f, "assets/prefabs/barricade.prefab", SDL_SCANCODE_1, "assets/diorama/splinter_barricade.png" },
        { Engine::RadialWheelItem::FlarePeg, "drop_beacon", "Flare Peg", 10, 80.0f, "assets/prefabs/beacon.prefab", SDL_SCANCODE_2, nullptr },
        { Engine::RadialWheelItem::Thumper, "drop_springboard", "Thumper", 15, 75.0f, "assets/prefabs/springboard.prefab", SDL_SCANCODE_3, nullptr },
        { Engine::RadialWheelItem::TarSiphon, "drop_siphon", "Tar Siphon", 20, 100.0f, "assets/prefabs/siphon.prefab", SDL_SCANCODE_4, nullptr }
    }};

    [[nodiscard]] static const std::array<DeployableDescriptor, 4>& All() noexcept;
    [[nodiscard]] static const DeployableDescriptor* Find(Engine::RadialWheelItem item) noexcept;
    [[nodiscard]] static int ResolveWoodCost(Engine::RadialWheelItem item);
    [[nodiscard]] static float ResolveMaxHealth(Engine::RadialWheelItem item);
};

} // namespace Sandbox

#endif // SANDBOX_DEPLOYABLE_REGISTRY_H
