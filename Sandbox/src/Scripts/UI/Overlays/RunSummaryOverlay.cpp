#include "Scripts/UI/Overlays/RunSummaryOverlay.h"

#include "Scripts/UI/Overlays/SimulationPauseStack.h"
#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/UI/Widgets/UILabel.h>
#include <Engine/UI/Widgets/UIPanel.h>

#include <cstdio>

namespace Sandbox::UI {

void RunSummaryOverlay::Open(Engine::Scene& scene) {
    Close(&scene);
    m_Open = true;
    SimulationPauseStack::Acquire();

    m_Root = scene.CreateGameObject("RunSummaryOverlay");
    WidgetBuilder::MakePanel(*m_Root, Engine::UIAnchor::Center, { 0.0f, 0.0f }, { 460.0f, 320.0f }, 230, { 0.07f, 0.06f, 0.11f, 0.94f });

    char buf[192];
    const int mins = static_cast<int>(SurvivalSec) / 60;
    const int secs = static_cast<int>(SurvivalSec) % 60;
    std::snprintf(buf, sizeof(buf),
                  "%s | Time %02d:%02d | Slain %u | Domino %u | Ashes +%llu",
                  Victory ? "DAWN BREAK VICTORY" : "EXTINGUISHED",
                  mins, secs, EnemiesSlain, DominoKills, static_cast<unsigned long long>(AshesEarned));
    m_SummaryLabel = WidgetBuilder::MakeLabel(*m_Root, buf, 0.85f);

    WidgetBuilder::MakeButton(scene, "Btn_RetryRun", m_Root, { -105.0f, -90.0f }, { 180.0f, 42.0f }, 231,
                              { 0.28f, 0.22f, 0.34f, 0.95f }, "Retry Run", 0.80f,
                              [this]() {
                                  if (OnRetry) {
                                      OnRetry();
                                  }
                              });
    WidgetBuilder::MakeButton(scene, "Btn_ReturnSanctuary", m_Root, { 105.0f, -90.0f }, { 180.0f, 42.0f }, 231,
                              { 0.28f, 0.22f, 0.34f, 0.95f }, "Return to Sanctuary", 0.80f,
                              [this]() {
                                  if (OnReturnToSanctuary) {
                                      OnReturnToSanctuary();
                                  }
                              });
}

void RunSummaryOverlay::Close(Engine::Scene* scene) {
    if (m_Open) {
        m_Open = false;
        SimulationPauseStack::Release();
    }
    if (m_Root) {
        Engine::Scene* targetScene = scene ? scene : m_Root->GetScene();
        if (targetScene) {
            targetScene->DestroyGameObject(m_Root);
        }
        m_Root = nullptr;
        m_SummaryLabel = nullptr;
    }
}

bool RunSummaryOverlay::IsOpen() const noexcept {
    return m_Open;
}

bool RunSummaryOverlay::PausesSimulation() const noexcept {
    return true;
}

Engine::UILabel* RunSummaryOverlay::GetSummaryLabel() const noexcept {
    return m_SummaryLabel;
}

} // namespace Sandbox::UI
