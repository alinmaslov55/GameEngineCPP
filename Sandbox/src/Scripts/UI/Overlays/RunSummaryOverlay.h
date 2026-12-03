#ifndef SANDBOX_RUN_SUMMARY_OVERLAY_H
#define SANDBOX_RUN_SUMMARY_OVERLAY_H

#include "Scripts/UI/Overlays/IUIOverlay.h"

#include <cstdint>
#include <functional>

namespace Engine {
class GameObject;
class Scene;
class UILabel;
} // namespace Engine

namespace Sandbox::UI {

/// @brief End-of-run summary overlay with Retry / Return to Sanctuary actions.
class RunSummaryOverlay final : public IUIOverlay {
public:
    float SurvivalSec = 0.0f;
    uint32_t EnemiesSlain = 0;
    uint32_t DominoKills = 0;
    uint64_t AshesEarned = 0;
    bool Victory = false;
    std::function<void()> OnRetry;
    std::function<void()> OnReturnToSanctuary;

    void Open(Engine::Scene& scene) override;
    void Close(Engine::Scene* scene) override;
    [[nodiscard]] bool IsOpen() const noexcept override;
    [[nodiscard]] bool PausesSimulation() const noexcept override;
    [[nodiscard]] Engine::UILabel* GetSummaryLabel() const noexcept;

private:
    bool m_Open = false;
    Engine::GameObject* m_Root = nullptr;
    Engine::UILabel* m_SummaryLabel = nullptr;
};

} // namespace Sandbox::UI

#endif // SANDBOX_RUN_SUMMARY_OVERLAY_H
