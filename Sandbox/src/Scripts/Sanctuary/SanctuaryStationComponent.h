#ifndef SANDBOX_SANCTUARY_STATION_COMPONENT_H
#define SANDBOX_SANCTUARY_STATION_COMPONENT_H

#include "Scripts/Sanctuary/IInteractableBehavior.h"
#include "Scripts/UI/Overlays/TitleMenuOverlay.h"

#include <Engine/Scene/ECS/Component.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox {

enum class SanctuaryStationKind : uint8_t {
    WeaponRack = 0,
    RunePedestal = 1,
    RootAltar = 2,
    UmbralGate = 3,
    TitleOverlay = 4
};

class SanctuaryStationComponent final : public Engine::Component {
public:
    SanctuaryStationKind Kind = SanctuaryStationKind::WeaponRack;
    float InteractRadius = 2.4f;
    std::string ActiveRootId = "root_iron_sinew";
    std::function<void()> OnQuitRequested;

    void Awake() override;
    void OnEnable() override;
    void OnDisable() override;
    void Start() override;

    [[nodiscard]] bool IsOpen() const noexcept;
    [[nodiscard]] bool IsSettingsOpen() const noexcept;
    [[nodiscard]] bool IsPlayerInRange() const noexcept;
    [[nodiscard]] const char* GetPromptText();
    [[nodiscard]] bool CanInteract(Engine::Scene& scene, Engine::GameObject& player);
    void DismissTitle();
    void ToggleSettings();
    void ApplySettings(float masterVol, float sfxVol, float musicVol, bool fullscreen, bool vsync);
    bool Interact();

    void Update(float deltaTime) override;
    void OnDestroy() override;

private:
    void EnsureBehavior();
    void EnsureTitleOpened();

    SanctuaryStationKind m_BuiltKind = SanctuaryStationKind::WeaponRack;
    std::unique_ptr<Sandbox::IInteractableBehavior> m_Behavior;
    Sandbox::UI::TitleMenuOverlay m_TitleOverlay;
    bool m_TitleBuilt = false;
    bool m_PlayerInRange = false;
};

using TitleOverlayComponent = SanctuaryStationComponent;

} // namespace Sandbox

#endif // SANDBOX_SANCTUARY_STATION_COMPONENT_H
