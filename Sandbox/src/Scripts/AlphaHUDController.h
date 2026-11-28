#ifndef SANDBOX_ALPHA_HUD_CONTROLLER_H
#define SANDBOX_ALPHA_HUD_CONTROLLER_H

#include "Scripts/UIOverlaySystem.h"
#include "Scripts/WaveDirectorComponent.h"

#include <Engine/Scene/Component.h>

#include <memory>
#include <vector>

namespace Engine {
class GameObject;
class MinimapFogSystem;
class Scene;
class UILabel;
class UIMinimapComponent;
class UIPanel;
class UIRadialWheelComponent;
} // namespace Engine

namespace Sandbox {

class TorchComponent;

class AlphaHUDController final : public Engine::Component {
public:
    void Update(float deltaTime) override;

    [[nodiscard]] bool IsSummaryOpen() const noexcept { return m_SummaryOverlay.IsOpen(); }
    [[nodiscard]] Engine::UILabel* GetSummaryLabel() const noexcept { return m_SummaryOverlay.GetSummaryLabel(); }

    void TriggerRetryRun();
    void TriggerReturnToSanctuary();
    void OnDestroy() override;

    [[nodiscard]] Engine::UIPanel* GetHealthBar() const noexcept { return m_HealthBar; }
    [[nodiscard]] Engine::UIPanel* GetTorchBar() const noexcept { return m_TorchBar; }
    [[nodiscard]] Engine::UIPanel* GetRuneCooldownPanel() const noexcept { return m_RuneCooldownPanel; }
    [[nodiscard]] Engine::UIPanel* GetBossBar() const noexcept { return m_BossBar; }
    [[nodiscard]] Engine::UILabel* GetClockLabel() const noexcept { return m_ClockLabel; }
    [[nodiscard]] Engine::UILabel* GetPhaseLabel() const noexcept { return m_PhaseLabel; }
    [[nodiscard]] Engine::UILabel* GetResourcesLabel() const noexcept { return m_ResourcesLabel; }
    [[nodiscard]] Engine::UIMinimapComponent* GetMinimap() const noexcept { return m_Minimap; }
    [[nodiscard]] Engine::UIRadialWheelComponent* GetRadialWheel() const noexcept { return m_RadialWheel; }

private:
    void BuildHUD();
    [[nodiscard]] static const char* PhaseToString(NightPhase phase) noexcept;
    [[nodiscard]] static TorchComponent* ResolveTorch(Engine::GameObject* player) noexcept;
    [[nodiscard]] static WaveDirectorComponent* FindWaveDirector(Engine::Scene& scene) noexcept;
    void CloseSummary();

    bool m_Built = false;
    UI::RunSummaryOverlay m_SummaryOverlay;
    float m_PulseTime = 0.0f;
    Engine::UIPanel* m_HealthBar = nullptr;
    Engine::UILabel* m_HealthLabel = nullptr;
    Engine::UIPanel* m_TorchBar = nullptr;
    Engine::UILabel* m_TorchLabel = nullptr;
    Engine::UIPanel* m_RuneCooldownPanel = nullptr;
    Engine::UILabel* m_RuneLabel = nullptr;
    Engine::UILabel* m_ClockLabel = nullptr;
    Engine::UILabel* m_PhaseLabel = nullptr;
    Engine::UIPanel* m_XPBar = nullptr;
    Engine::UILabel* m_XPLabel = nullptr;
    Engine::UIPanel* m_BossBar = nullptr;
    Engine::UILabel* m_BossLabel = nullptr;
    Engine::UIMinimapComponent* m_Minimap = nullptr;
    std::shared_ptr<Engine::MinimapFogSystem> m_FogSystem;
    Engine::UILabel* m_ResourcesLabel = nullptr;
    Engine::UILabel* m_HotkeyStripLabel = nullptr;
    Engine::UIRadialWheelComponent* m_RadialWheel = nullptr;
    Engine::UILabel* m_PromptLabel = nullptr;
    std::vector<Engine::GameObject*> m_BrazierScratch;
};

} // namespace Sandbox

#endif // SANDBOX_ALPHA_HUD_CONTROLLER_H
