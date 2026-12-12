#include "Scripts/UI/Overlays/RunSummaryOverlay.h"

#include "Scripts/UI/Overlays/SimulationPauseStack.h"
#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/UI/Widgets/UILabel.h>
#include <Engine/UI/Widgets/UIPanel.h>
#include <Engine/Utils/Logger.h>

#include <cstdio>

namespace Sandbox::UI {

void RunSummaryOverlay::Open(Engine::Scene& scene) {
    ENGINE_TRACE_FUNC();
    Close(&scene);
    m_Open = true;
    SimulationPauseStack::Acquire();

    m_Scene = &scene;
    auto* root = scene.CreateGameObject("RunSummaryOverlay");
    if (!root) {
        ENGINE_ERROR("RunSummaryOverlay::Open failed to create root GameObject");
        Close(&scene);
        return;
    }
    m_RootUUID = root->GetUUID();
    WidgetBuilder::MakePanel(*root, Engine::UIAnchor::Center, { 0.0f, 0.0f }, { 460.0f, 320.0f }, 230, { 0.07f, 0.06f, 0.11f, 0.94f });

    char buf[192];
    const int mins = static_cast<int>(SurvivalSec) / 60;
    const int secs = static_cast<int>(SurvivalSec) % 60;
    std::snprintf(buf, sizeof(buf),
                  "%s | Time %02d:%02d | Slain %u | Domino %u | Ashes +%llu",
                  Victory ? "DAWN BREAK VICTORY" : "EXTINGUISHED",
                  mins, secs, EnemiesSlain, DominoKills, static_cast<unsigned long long>(AshesEarned));
    WidgetBuilder::MakeLabel(*root, buf, 0.85f);

    WidgetBuilder::MakeButton(scene, "Btn_RetryRun", root, { -105.0f, -90.0f }, { 180.0f, 42.0f }, 231,
                              { 0.28f, 0.22f, 0.34f, 0.95f }, "Retry Run", 0.80f,
                              [this]() {
                                  ENGINE_INFO("RunSummaryOverlay: Retry Run clicked");
                                  if (OnRetry) {
                                      OnRetry();
                                  }
                              });
    WidgetBuilder::MakeButton(scene, "Btn_ReturnSanctuary", root, { 105.0f, -90.0f }, { 180.0f, 42.0f }, 231,
                              { 0.28f, 0.22f, 0.34f, 0.95f }, "Return to Sanctuary", 0.80f,
                              [this]() {
                                  ENGINE_INFO("RunSummaryOverlay: Return to Sanctuary clicked");
                                  if (OnReturnToSanctuary) {
                                      OnReturnToSanctuary();
                                  }
                              });
    ENGINE_INFO("RunSummaryOverlay: Opened ({})", buf);
}

void RunSummaryOverlay::Close(Engine::Scene* scene) {
    ENGINE_TRACE_FUNC();
    if (m_Open) {
        m_Open = false;
        SimulationPauseStack::Release();
        ENGINE_INFO("RunSummaryOverlay: Closed");
    }
    Engine::Scene* targetScene = scene ? scene : m_Scene;
    if (targetScene && m_RootUUID != 0) {
        if (auto* root = targetScene->FindGameObjectByUUID(m_RootUUID)) {
            targetScene->DestroyGameObject(root);
        }
    }
    m_RootUUID = 0;
    m_Scene = nullptr;
}

bool RunSummaryOverlay::IsOpen() const noexcept {
    return m_Open;
}

bool RunSummaryOverlay::PausesSimulation() const noexcept {
    return true;
}

Engine::UILabel* RunSummaryOverlay::GetSummaryLabel() const noexcept {
    if (!m_Scene || m_RootUUID == 0) {
        return nullptr;
    }
    auto* root = m_Scene->FindGameObjectByUUID(m_RootUUID);
    return root ? root->GetComponent<Engine::UILabel>() : nullptr;
}

} // namespace Sandbox::UI
