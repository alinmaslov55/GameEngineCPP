#ifndef SANDBOX_START_MENU_SCENE_H
#define SANDBOX_START_MENU_SCENE_H

#include "Scripts/Sanctuary/SanctuaryStationComponent.h"

#include <Engine/Scene/Scene.h>

#include <memory>

namespace Sandbox {

/// @brief Reuses SanctuaryStationComponent (Kind = StartMenu) to stay within ComponentMask128 limits.
using StartMenuControllerComponent = SanctuaryStationComponent;

/// @brief Builds the standalone non-playable 2.5D atmospheric Sanctuary Start Menu diorama scene.
class StartMenuScene {
public:
    static std::shared_ptr<Engine::Scene> Create();
    static void EnsureFactoryRegistered();
    [[nodiscard]] static bool IsStartMenuScene(const Engine::Scene& scene);
};

} // namespace Sandbox

#endif // SANDBOX_START_MENU_SCENE_H
