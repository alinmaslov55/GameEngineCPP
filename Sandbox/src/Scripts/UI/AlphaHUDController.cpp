#include "Scripts/UI/AlphaHUDController.h"

#include "Scripts/Deployables/DeployableStructureComponent.h"
#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Sanctuary/PlayerInteractionSensor.h"
#include "Scripts/Player/PlayerStatsComponent.h"
#include "Scripts/Runes/RuneCasterComponent.h"
#include "Scripts/Progression/RunProgressionComponent.h"
#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/Progression/RunTransitionService.h"
#include "Scripts/Utils/SceneContext.h"
#include "Scripts/World/TorchComponent.h"
#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Scene/Components/LightComponents.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Terrain/Streaming/TerrainChunkManager.h>
#include <Engine/UI/MinimapFogSystem.h>
#include <Engine/UI/Widgets/UILabel.h>
#include <Engine/UI/Widgets/UIMinimapComponent.h>
#include <Engine/UI/Widgets/UIPanel.h>
#include <Engine/UI/Widgets/UIRadialWheelComponent.h>
#include <Engine/Utils/Logger.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace Sandbox {

void AlphaHUDController::Update(float deltaTime) {
    if (!m_Built) {
        BuildHUD();
    }
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene) {
        return;
    }

    if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
        m_PulseTime += deltaTime * 6.0f;
    }

    auto* player = SceneContext::GetPlayer(*scene);
    auto* stats = player ? player->GetComponent<PlayerStatsComponent>() : nullptr;
    auto* playerHealth = player ? player->GetComponent<HealthComponent>() : nullptr;
    auto* torch = SceneContext::GetTorch<TorchComponent>(*scene);
    auto* runeCaster = player ? player->GetComponent<RuneCasterComponent>() : nullptr;
    auto* prog = player ? player->GetComponent<RunProgressionComponent>() : nullptr;
    auto* director = SceneContext::GetWaveDirector<WaveDirectorComponent>(*scene);

    const float currentHP = stats ? stats->HP : (playerHealth ? playerHealth->CurrentHP : 0.0f);
    const float maxHP = stats ? stats->MaxHP : (playerHealth ? playerHealth->MaxHP : 0.0f);

    // 1. Top-Left: HP Bar, Torch Fuel Bar, Active Rune RadialSweepCW
    if (m_HealthBar && (playerHealth || stats)) {
        m_HealthBar->fillAmount = (maxHP > 1e-4f) ? std::clamp(currentHP / maxHP, 0.0f, 1.0f) : 0.0f;
        if (m_HealthLabel) {
            const int hpInt = static_cast<int>(std::ceil(currentHP));
            const int maxHpInt = static_cast<int>(maxHP);
            if (hpInt != m_LastHP || maxHpInt != m_LastMaxHP) {
                m_LastHP = hpInt;
                m_LastMaxHP = maxHpInt;
                char buf[48];
                std::snprintf(buf, sizeof(buf), "HP %d / %d", hpInt, maxHpInt);
                m_HealthLabel->text = buf;
            }
        }
    }

    if (m_TorchBar && torch) {
        const float fuel01 = torch->GetFuel01();
        m_TorchBar->fillAmount = fuel01;
        if (torch->IsAshFrenzy()) {
            const float pulse = 0.5f + 0.5f * std::sin(m_PulseTime);
            m_TorchBar->color = { 0.92f, 0.14f + 0.16f * pulse, 0.14f, 0.98f };
        } else if (torch->IsDarknessDread()) {
            m_TorchBar->color = { 0.35f, 0.12f, 0.18f, 0.85f };
        } else {
            m_TorchBar->color = { 1.0f, 0.62f, 0.18f, 0.96f };
        }
        if (m_TorchLabel) {
            const int torchPct = static_cast<int>(std::round(fuel01 * 100.0f));
            if (torchPct != m_LastTorchPct) {
                m_LastTorchPct = torchPct;
                char buf[48];
                std::snprintf(buf, sizeof(buf), "TORCH %d%%", torchPct);
                m_TorchLabel->text = buf;
            }
        }
    }

    if (m_RuneCooldownPanel && runeCaster) {
        const auto& rune = runeCaster->GetEquippedRune();
        const float cd = runeCaster->GetCooldownRemaining();
        const float maxCd = std::max(0.01f, rune.CooldownSec);
        m_RuneCooldownPanel->fillAmount = std::clamp(1.0f - (cd / maxCd), 0.0f, 1.0f);
        if (m_RuneLabel && m_LastRuneName != rune.Name) {
            m_LastRuneName = rune.Name;
            m_RuneLabel->text = rune.Name + " [Q]";
        }
    }

    // 2. Top-Center: Clock, Phase Banner, Level/XP, Boss Bar
    if (director) {
        const int totalSec = static_cast<int>(director->GetElapsedSeconds());
        if (m_ClockLabel && totalSec != m_LastClockSec) {
            m_LastClockSec = totalSec;
            const int mins = totalSec / 60;
            const int secs = totalSec % 60;
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%02d:%02d / 05:00", mins, secs);
            m_ClockLabel->text = buf;
        }
        const int phaseInt = static_cast<int>(director->GetCurrentPhase());
        if (m_PhaseLabel && phaseInt != m_LastPhase) {
            m_LastPhase = phaseInt;
            m_PhaseLabel->text = PhaseToString(director->GetCurrentPhase());
        }

        Engine::GameObject* boss = director->GetActiveBoss();
        if (m_BossBar && m_BossLabel) {
            if (boss) {
                auto* bHealth = boss->GetComponent<HealthComponent>();
                const float ratio = (bHealth && bHealth->MaxHP > 1e-4f)
                    ? std::clamp(bHealth->CurrentHP / bHealth->MaxHP, 0.0f, 1.0f)
                    : 1.0f;
                m_BossBar->fillAmount = ratio;
                m_BossBar->color = { 0.82f, 0.14f, 0.22f, 0.95f };
                if (!m_LastHasBoss) {
                    m_LastHasBoss = true;
                    m_BossLabel->text = "APEX WENDIGO";
                    ENGINE_DEBUG("AlphaHUD: Active boss bar shown for '{}'", boss->GetName());
                }
            } else if (m_LastHasBoss) {
                m_LastHasBoss = false;
                m_BossBar->fillAmount = 0.0f;
                m_BossBar->color = { 0.0f, 0.0f, 0.0f, 0.0f };
                m_BossLabel->text.clear();
                ENGINE_DEBUG("AlphaHUD: Active boss bar cleared");
            }
        }
    }

    if (m_XPLabel && m_XPBar && stats) {
        const int lvl = prog ? prog->GetLevel() : 0;
        const int next = prog ? prog->GetNextLevelThreshold() : 15;
        m_XPBar->fillAmount = (next > 0) ? std::clamp(static_cast<float>(stats->XP) / static_cast<float>(next), 0.0f, 1.0f) : 0.0f;
        if (lvl != m_LastLvl || stats->XP != m_LastXP || next != m_LastNextXP) {
            m_LastLvl = lvl;
            m_LastXP = stats->XP;
            m_LastNextXP = next;
            char buf[48];
            std::snprintf(buf, sizeof(buf), "Lv.%d  XP %d/%d", lvl, stats->XP, next);
            m_XPLabel->text = buf;
        }
    }

    // 3. Top-Right: Circular MinimapFogSystem (throttled to ~8 Hz, fed directly from PointLightEntities & tag bucket)
    if (m_Minimap && m_FogSystem && player) {
        constexpr float kMinimapUpdateInterval = 0.125f;
        if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
            m_MinimapUpdateTimer += deltaTime;
        }
        if (!m_MinimapInitialized || m_MinimapUpdateTimer >= kMinimapUpdateInterval) {
            m_MinimapInitialized = true;
            m_MinimapUpdateTimer = 0.0f;

            const Engine::WorldBiomeGenerator* biomeGen = scene->GetActiveBiomeGenerator();

            float heroTorchRadius = 0.0f;
            m_LightScratch.clear();
            for (Engine::GameObject* lightGo : scene->GetPointLightEntities()) {
                if (!lightGo || lightGo->IsPendingDestroy() || !lightGo->IsActiveInHierarchy()) {
                    continue;
                }
                auto* pl = lightGo->GetComponent<Engine::PointLightComponent>();
                if (!pl || !pl->IsEnabled() || pl->Intensity <= 0.0f) {
                    continue;
                }
                if (pl->Priority == Engine::LightPriority::Critical_HeroTorch) {
                    heroTorchRadius = pl->Radius;
                } else if (pl->Semantic == Engine::LightSemantic::SafeLifeline) {
                    const glm::vec3 lPos = lightGo->GetTransform()->GetWorldPosition();
                    m_LightScratch.emplace_back(lPos.x, lPos.z, pl->Radius);
                }
            }

            const glm::vec3 pPos = player->GetTransform()->GetWorldPosition();
            m_FogSystem->Update({ pPos.x, pPos.z }, heroTorchRadius, m_LightScratch, biomeGen);

            m_FogSystem->ClearPins();
            m_BrazierScratch.clear();
            scene->FindGameObjectsWithTag(Engine::EntityTag::SafeZoneBrazier, m_BrazierScratch);
            for (Engine::GameObject* brazier : m_BrazierScratch) {
                if (!brazier || brazier->IsPendingDestroy()) {
                    continue;
                }
                const glm::vec3 bPos = brazier->GetTransform()->GetWorldPosition();
                Engine::MinimapPOIPin pin;
                pin.EntityUUID = brazier->GetUUID();
                auto* ds = brazier->GetComponent<DeployableStructureComponent>();
                pin.Type = (ds && ds->GetKind() == Engine::RadialWheelItem::FlarePeg)
                    ? Engine::POIType::FlarePeg
                    : Engine::POIType::IgnitedBrazier;
                pin.WorldXZ = { bPos.x, bPos.z };
                pin.Label = brazier->GetName();
                pin.IconColor = { 1.0f, 0.72f, 0.24f, 1.0f };
                pin.Discovered = true;
                m_FogSystem->AddPin(pin);
            }
            m_FogSystem->SyncGpuTexture();
        }
    }

    // 4. Bottom-Left: Wood & Run-Ash counters + quick-drop hotkey strip
    if (m_ResourcesLabel && stats) {
        if (stats->Wood != m_LastWood || stats->RunAshes != m_LastAshes) {
            m_LastWood = stats->Wood;
            m_LastAshes = stats->RunAshes;
            char buf[64];
            std::snprintf(buf, sizeof(buf), "Wood: %d   Ashes: %d", stats->Wood, stats->RunAshes);
            m_ResourcesLabel->text = buf;
        }
    }

    // 5. Center Interaction Prompt (nearest interactable station or low torch stoke)
    if (m_PromptLabel) {
        NearestInteractableResult nearest;
        if (player) {
            const glm::vec3 pPos = player->GetTransform()->GetWorldPosition();
            nearest = PlayerInteractionSensor::FindNearest(*scene, { pPos.x, pPos.z }, player);
        }
        if (nearest.Station && nearest.PromptText && nearest.PromptText[0] != '\0') {
            if (m_LastPromptPtr != nearest.PromptText || m_LastPromptIsLowTorch) {
                m_LastPromptPtr = nearest.PromptText;
                m_LastPromptIsLowTorch = false;
                m_PromptLabel->text = nearest.PromptText;
            }
        } else if (torch && stats && torch->GetFuel01() <= 0.50f && stats->Wood >= torch->StokeWoodCost) {
            if (!m_LastPromptIsLowTorch) {
                m_LastPromptPtr = nullptr;
                m_LastPromptIsLowTorch = true;
                m_PromptLabel->text = "[E] Stoke Torch (2 Wood)";
            }
        } else if (m_LastPromptPtr != nullptr || m_LastPromptIsLowTorch) {
            m_LastPromptPtr = nullptr;
            m_LastPromptIsLowTorch = false;
            m_PromptLabel->text.clear();
        }
    }

    // 6. Run Summary Trigger (Player HP <= 0 or Dawn Break Victory)
    if (!m_SummaryOverlay.IsOpen() && (((playerHealth || stats) && currentHP <= 0.0f) || (director && director->IsVictory()))) {
        const float elapsed = director ? director->GetElapsedSeconds() : 0.0f;
        const uint64_t ashes = stats ? static_cast<uint64_t>(std::max(0, stats->RunAshes)) : 0ULL;
        const bool victory = (director && director->IsVictory());
        auto& session = RunSessionManager::Get();
        session.BankRunSummary(elapsed, session.EnemiesSlain, session.DominoKills, ashes, victory);

        m_SummaryOverlay.SurvivalSec = elapsed;
        m_SummaryOverlay.EnemiesSlain = session.EnemiesSlain;
        m_SummaryOverlay.DominoKills = session.DominoKills;
        m_SummaryOverlay.AshesEarned = ashes;
        m_SummaryOverlay.Victory = victory;
        m_SummaryOverlay.OnRetry = [this]() { TriggerRetryRun(); };
        m_SummaryOverlay.OnReturnToSanctuary = [this]() { TriggerReturnToSanctuary(); };
        ENGINE_INFO("AlphaHUD: Triggering RunSummaryOverlay (victory={}, elapsed={:.1f}s, slain={}, domino={}, ashes={})",
                    victory, elapsed, session.EnemiesSlain, session.DominoKills, static_cast<unsigned long long>(ashes));
        m_SummaryOverlay.Open(*scene);
    }
}

void AlphaHUDController::TriggerRetryRun() {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("AlphaHUD: Triggering retry run");
    CloseSummary();
    RunTransitionService::StartNewRun(0.45f);
}

void AlphaHUDController::TriggerReturnToSanctuary() {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("AlphaHUD: Saving and returning to Sanctuary from run summary");
    CloseSummary();
    auto& session = RunSessionManager::Get();
    session.SaveCurrentGame(nullptr);
    session.NotifyReturningToSanctuaryFromRun();
    RunTransitionService::ReturnToSanctuary(0.45f);
}

void AlphaHUDController::OnDestroy() {
    ENGINE_TRACE_FUNC();
    CloseSummary();
}

void AlphaHUDController::BuildHUD() {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (m_Built) {
        return;
    }
    if (!scene) {
        ENGINE_WARN("AlphaHUDController::BuildHUD skipped: no active scene");
        return;
    }
    m_Built = true;

    auto makePanel = [&](const char* name, Engine::UIAnchor anchor, glm::vec2 pivot,
                         glm::vec2 offset, glm::vec2 size, glm::vec4 color,
                         Engine::UIRenderMode mode, int32_t zOrder) -> Engine::UIPanel* {
        auto* obj = scene->CreateGameObject(name);
        obj->GetTransform()->SetParent(go->GetTransform(), false);
        auto* p = UI::WidgetBuilder::MakePanel(*obj, anchor, offset, size, zOrder, color);
        p->rectTransform.Pivot = pivot;
        p->renderMode = mode;
        return p;
    };

    auto makeLabel = [&](const char* name, Engine::UIAnchor anchor, glm::vec2 pivot,
                         glm::vec2 offset, const std::string& text, float scale,
                         int32_t zOrder) -> Engine::UILabel* {
        auto* obj = scene->CreateGameObject(name);
        obj->GetTransform()->SetParent(go->GetTransform(), false);
        auto* l = UI::WidgetBuilder::MakeLabel(*obj, text, scale);
        l->useRectTransform = true;
        l->rectTransform.Anchor = anchor;
        l->rectTransform.Pivot = pivot;
        l->rectTransform.AnchoredOffset = offset;
        l->rectTransform.ZOrder = zOrder;
        return l;
    };

    // Top-Left: HP Bar, Torch Bar, Rune RadialSweepCW
    m_HealthBar = makePanel("HUD_HealthBar", Engine::UIAnchor::TopLeft, { 0.0f, 1.0f },
                            { 24.0f, -24.0f }, { 260.0f, 22.0f }, { 0.85f, 0.18f, 0.20f, 0.95f },
                            Engine::UIRenderMode::HorizontalFill, 100);
    m_HealthLabel = makeLabel("HUD_HealthLabel", Engine::UIAnchor::TopLeft, { 0.0f, 1.0f },
                              { 32.0f, -26.0f }, "HP 100 / 100", 0.75f, 101);

    m_TorchBar = makePanel("HUD_TorchBar", Engine::UIAnchor::TopLeft, { 0.0f, 1.0f },
                           { 24.0f, -54.0f }, { 260.0f, 20.0f }, { 1.0f, 0.62f, 0.18f, 0.96f },
                           Engine::UIRenderMode::HorizontalFill, 100);
    m_TorchLabel = makeLabel("HUD_TorchLabel", Engine::UIAnchor::TopLeft, { 0.0f, 1.0f },
                             { 32.0f, -56.0f }, "TORCH 100%", 0.72f, 101);

    m_RuneCooldownPanel = makePanel("HUD_RuneCooldown", Engine::UIAnchor::TopLeft, { 0.0f, 1.0f },
                                    { 24.0f, -86.0f }, { 56.0f, 56.0f }, { 0.95f, 0.52f, 0.14f, 0.92f },
                                    Engine::UIRenderMode::RadialSweepCW, 100);
    m_RuneLabel = makeLabel("HUD_RuneLabel", Engine::UIAnchor::TopLeft, { 0.0f, 1.0f },
                            { 90.0f, -104.0f }, "Rune of Ignition [Q]", 0.75f, 101);

    // Top-Center: Clock, Phase Banner, XP Strip, Boss HP
    m_ClockLabel = makeLabel("HUD_Clock", Engine::UIAnchor::TopCenter, { 0.5f, 1.0f },
                             { 0.0f, -18.0f }, "00:00 / 05:00", 1.0f, 101);
    m_PhaseLabel = makeLabel("HUD_Phase", Engine::UIAnchor::TopCenter, { 0.5f, 1.0f },
                             { 0.0f, -48.0f }, "Dusk", 0.80f, 101);
    m_XPBar = makePanel("HUD_XPBar", Engine::UIAnchor::TopCenter, { 0.5f, 1.0f },
                        { 0.0f, -74.0f }, { 240.0f, 10.0f }, { 0.72f, 0.88f, 1.0f, 0.90f },
                        Engine::UIRenderMode::HorizontalFill, 100);
    m_XPLabel = makeLabel("HUD_XPLabel", Engine::UIAnchor::TopCenter, { 0.5f, 1.0f },
                          { 0.0f, -88.0f }, "Lv.0  XP 0/15", 0.68f, 101);

    m_BossBar = makePanel("HUD_BossBar", Engine::UIAnchor::TopCenter, { 0.5f, 1.0f },
                          { 0.0f, -118.0f }, { 420.0f, 18.0f }, { 0.0f, 0.0f, 0.0f, 0.0f },
                          Engine::UIRenderMode::HorizontalFill, 100);
    m_BossLabel = makeLabel("HUD_BossLabel", Engine::UIAnchor::TopCenter, { 0.5f, 1.0f },
                            { 0.0f, -120.0f }, "", 0.75f, 101);

    // Top-Right: Circular Fog-of-War Minimap
    auto* minimapGo = scene->CreateGameObject("HUD_Minimap");
    minimapGo->GetTransform()->SetParent(go->GetTransform(), false);
    m_Minimap = minimapGo->AddComponent<Engine::UIMinimapComponent>();
    m_Minimap->useRectTransform = true;
    m_Minimap->rectTransform.Anchor = Engine::UIAnchor::TopRight;
    m_Minimap->rectTransform.Pivot = { 1.0f, 1.0f };
    m_Minimap->rectTransform.AnchoredOffset = { -24.0f, -24.0f };
    m_Minimap->rectTransform.Size = { 172.0f, 172.0f };
    m_Minimap->rectTransform.ZOrder = 100;
    m_FogSystem = std::make_shared<Engine::MinimapFogSystem>();
    m_Minimap->fogSystem = m_FogSystem;

    // Bottom-Left: Wood/Ash Counters & Quick-Drop Hotkey Strip
    m_ResourcesLabel = makeLabel("HUD_Resources", Engine::UIAnchor::BottomLeft, { 0.0f, 0.0f },
                                 { 24.0f, 52.0f }, "Wood: 0   Ashes: 0", 0.85f, 101);
    m_HotkeyStripLabel = makeLabel(
        "HUD_Hotkeys", Engine::UIAnchor::BottomLeft, { 0.0f, 0.0f }, { 24.0f, 22.0f },
        "[1] Barricade 4W  [2] Flare 10W  [3] Thumper 15W  [4] Siphon 20W  [E] Stoke 2W", 0.68f, 101);

    // Center Overlay: Radial Drop Wheel & World/Center Interaction Prompt
    auto* wheelGo = scene->CreateGameObject("HUD_RadialWheel");
    wheelGo->GetTransform()->SetParent(go->GetTransform(), false);
    m_RadialWheel = wheelGo->AddComponent<Engine::UIRadialWheelComponent>();
    m_RadialWheel->useRectTransform = true;
    m_RadialWheel->rectTransform.Anchor = Engine::UIAnchor::Center;
    m_RadialWheel->rectTransform.Pivot = { 0.5f, 0.5f };
    m_RadialWheel->rectTransform.Size = { 320.0f, 320.0f };
    m_RadialWheel->rectTransform.ZOrder = 150;

    m_PromptLabel = makeLabel("HUD_Prompt", Engine::UIAnchor::BottomCenter, { 0.5f, 0.0f },
                              { 0.0f, 96.0f }, "", 0.85f, 102);
    ENGINE_DEBUG("AlphaHUD: Built HUD widgets and minimap fog system");
}

const char* AlphaHUDController::PhaseToString(NightPhase phase) noexcept {
    switch (phase) {
        case NightPhase::Dusk:          return "Dusk";
        case NightPhase::DeepNight:     return "Deep Night";
        case NightPhase::UmbralSurge:   return "Umbral Surge";
        case NightPhase::EclipseClimax: return "Eclipse Climax";
        case NightPhase::DawnBreak:     return "Dawn Break";
    }
    return "Dusk";
}

TorchComponent* AlphaHUDController::ResolveTorch(Engine::GameObject* player) noexcept {
    return TorchComponent::FindOnEntityOrChildren(player);
}

WaveDirectorComponent* AlphaHUDController::FindWaveDirector(Engine::Scene& scene) noexcept {
    return SceneContext::GetWaveDirector<WaveDirectorComponent>(scene);
}

void AlphaHUDController::CloseSummary() {
    ENGINE_TRACE_FUNC();
    if (m_SummaryOverlay.IsOpen()) {
        ENGINE_DEBUG("AlphaHUD: Closing RunSummaryOverlay");
    }
    auto* go = GetGameObject();
    m_SummaryOverlay.Close(go ? go->GetScene() : nullptr);
}

bool AlphaHUDController::IsSummaryOpen() const noexcept {
    return m_SummaryOverlay.IsOpen();
}

Engine::UILabel* AlphaHUDController::GetSummaryLabel() const noexcept {
    return m_SummaryOverlay.GetSummaryLabel();
}

Engine::UIPanel* AlphaHUDController::GetHealthBar() const noexcept {
    return m_HealthBar;
}

Engine::UIPanel* AlphaHUDController::GetTorchBar() const noexcept {
    return m_TorchBar;
}

Engine::UIPanel* AlphaHUDController::GetRuneCooldownPanel() const noexcept {
    return m_RuneCooldownPanel;
}

Engine::UIPanel* AlphaHUDController::GetBossBar() const noexcept {
    return m_BossBar;
}

Engine::UILabel* AlphaHUDController::GetClockLabel() const noexcept {
    return m_ClockLabel;
}

Engine::UILabel* AlphaHUDController::GetPhaseLabel() const noexcept {
    return m_PhaseLabel;
}

Engine::UILabel* AlphaHUDController::GetResourcesLabel() const noexcept {
    return m_ResourcesLabel;
}

Engine::UILabel* AlphaHUDController::GetPromptLabel() const noexcept {
    return m_PromptLabel;
}

Engine::UIMinimapComponent* AlphaHUDController::GetMinimap() const noexcept {
    return m_Minimap;
}

Engine::UIRadialWheelComponent* AlphaHUDController::GetRadialWheel() const noexcept {
    return m_RadialWheel;
}

} // namespace Sandbox
