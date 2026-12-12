#include "Scripts/Progression/RunProgressionComponent.h"

#include "Scripts/Utils/AudioCueHelper.h"
#include "Scripts/Player/PlayerStatsComponent.h"
#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/Player/StatModifierRegistry.h"
#include "Scripts/World/TorchComponent.h"

#include <Engine/Core/Input/Input.h>
#include <Engine/Data/GameplayData.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/UI/Widgets/UIButtonComponent.h>
#include <Engine/Utils/Logger.h>

namespace Sandbox {

int RunProgressionComponent::ComputeThresholdForLevel(int level) noexcept {
    // Level 1 -> 15, Level 2 -> 35, Level 3 -> 65, Level 4 -> 105, ...
    if (level <= 1) {
        return 15;
    }
    int threshold = 15;
    for (int l = 2; l <= level; ++l) {
        threshold += 10 * l;
    }
    return threshold;
}

float RunProgressionComponent::GetRarityWeight(const std::string& rarity) noexcept {
    if (rarity == "Legendary") return kWeightLegendary;
    if (rarity == "Epic")      return kWeightEpic;
    if (rarity == "Rare")      return kWeightRare;
    return kWeightCommon;
}

int RunProgressionComponent::GetLevel() const noexcept {
    return m_Level;
}

int RunProgressionComponent::GetNextLevelThreshold() const noexcept {
    return ComputeThresholdForLevel(m_Level + 1);
}

bool RunProgressionComponent::IsDraftOpen() const noexcept {
    return m_DraftOverlay.IsOpen();
}

const std::vector<Engine::BranchDefinition>& RunProgressionComponent::GetCurrentCards() const noexcept {
    return m_CurrentCards;
}

const std::vector<Engine::GameObject*>& RunProgressionComponent::GetCardButtons() const noexcept {
    return m_DraftOverlay.GetCardButtons();
}

const std::vector<std::string>& RunProgressionComponent::GetAcquiredBranchIds() const noexcept {
    return m_AcquiredBranchIds;
}

void RunProgressionComponent::Awake() {
    ENGINE_TRACE_FUNC();
    const uint64_t seed = RunSessionManager::Get().ActiveRunSeed ^ 0x51C8A231ULL;
    m_Rng.Seed(seed);
    ENGINE_DEBUG("RunProgression: Initialized RNG (seed={})", seed);
}

void RunProgressionComponent::Update(float /*deltaTime*/) {
    auto* go = GetGameObject();
    auto* stats = go ? go->GetComponent<PlayerStatsComponent>() : nullptr;
    auto* scene = go ? go->GetScene() : nullptr;
    if (!go || !stats || !scene) {
        return;
    }

    if (!m_DraftOverlay.IsOpen() && stats->XP >= GetNextLevelThreshold()) {
        ENGINE_INFO("RunProgression: XP threshold reached ({}/{}); triggering draft",
            stats->XP, GetNextLevelThreshold());
        OpenDraft(*scene);
        return;
    }

    if (m_DraftOverlay.IsOpen()) {
        if (Engine::Input::IsKeyJustPressed(SDL_SCANCODE_LEFT) ||
            Engine::Input::IsKeyJustPressed(SDL_SCANCODE_A)) {
            Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Left, *scene);
        } else if (Engine::Input::IsKeyJustPressed(SDL_SCANCODE_RIGHT) ||
                   Engine::Input::IsKeyJustPressed(SDL_SCANCODE_D)) {
            Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Right, *scene);
        } else if (Engine::Input::IsKeyJustPressed(SDL_SCANCODE_RETURN) ||
                   Engine::Input::IsKeyJustPressed(SDL_SCANCODE_SPACE)) {
            Engine::UIButtonComponent::SubmitActiveFocus();
        } else if (Engine::Input::IsKeyJustPressed(SDL_SCANCODE_1)) {
            SelectCard(0);
        } else if (Engine::Input::IsKeyJustPressed(SDL_SCANCODE_2)) {
            SelectCard(1);
        } else if (Engine::Input::IsKeyJustPressed(SDL_SCANCODE_3)) {
            SelectCard(2);
        }
    }
}

bool RunProgressionComponent::SelectCard(size_t cardIndex) {
    ENGINE_TRACE_FUNC();
    if (!m_DraftOverlay.IsOpen() || cardIndex >= m_CurrentCards.size()) {
        ENGINE_WARN("RunProgression::SelectCard: Rejected cardIndex={} (draftOpen={}, cardCount={})",
            cardIndex, m_DraftOverlay.IsOpen(), m_CurrentCards.size());
        return false;
    }
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    const Engine::BranchDefinition chosen = m_CurrentCards[cardIndex];
    ENGINE_INFO("RunProgression: Selected branch card [{}] '{}' ({}, {}={:.3f})",
        cardIndex, chosen.Id, chosen.Rarity, chosen.StatModifier, chosen.Value);
    ApplyBranchCard(chosen);
    CloseDraft();
    RunSessionManager::Get().AutosaveMilestone(scene);
    return true;
}

void RunProgressionComponent::ApplyBranchCard(const Engine::BranchDefinition& card) {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    if (!go) {
        ENGINE_ERROR("RunProgression::ApplyBranchCard: Missing GameObject for branch '{}'", card.Id);
        return;
    }
    if (!go->GetComponent<PlayerStatsComponent>()) {
        ENGINE_DEBUG("RunProgression: Adding missing PlayerStatsComponent to '{}'", go->GetName());
        go->AddComponent<PlayerStatsComponent>();
    }
    if (!Sandbox::StatModifierRegistry::Apply(*go, card.StatModifier, card.Value, StatLayer::Run)) {
        ENGINE_WARN("RunProgression: Failed to apply branch '{}' stat modifier '{}' (value={:.3f})",
            card.Id, card.StatModifier, card.Value);
    }
    if (!card.Id.empty()) {
        m_AcquiredBranchIds.push_back(card.Id);
        ENGINE_DEBUG("RunProgression: Recorded acquired branch '{}' (total={})",
            card.Id, m_AcquiredBranchIds.size());
    }
}

void RunProgressionComponent::RestoreProgress(int level, const std::vector<std::string>& acquiredBranchIds) {
    ENGINE_TRACE_FUNC();
    m_Level = std::max(0, level);
    m_AcquiredBranchIds.clear();
    m_Rng.Seed((RunSessionManager::Get().ActiveRunSeed ^ 0x51C8A231ULL) + static_cast<uint64_t>(m_Level) * 0x9E3779B97F4A7C15ULL);
    ENGINE_INFO("RunProgression: Restoring progress (level={}, branches={})", m_Level, acquiredBranchIds.size());

    const std::vector<Engine::BranchDefinition> fallbackPool = BuildCandidatePool();
    for (const auto& branchId : acquiredBranchIds) {
        if (branchId.empty()) {
            continue;
        }
        bool applied = false;
        if (Engine::GameplayData::IsInitialized()) {
            if (const auto* def = Engine::GameplayData::Branches().Find(branchId)) {
                ApplyBranchCard(*def);
                applied = true;
            }
        }
        if (!applied) {
            for (const auto& def : fallbackPool) {
                if (def.Id == branchId) {
                    ApplyBranchCard(def);
                    applied = true;
                    break;
                }
            }
        }
        if (!applied) {
            ENGINE_WARN("RunProgression::RestoreProgress: Unknown branch '{}'; preserving ID without modifier", branchId);
            m_AcquiredBranchIds.push_back(branchId);
        }
    }
}

void RunProgressionComponent::OnDestroy() {
    ENGINE_TRACE_FUNC();
    if (m_DraftOverlay.IsOpen()) {
        ENGINE_DEBUG("RunProgression::OnDestroy: Closing active draft overlay");
        CloseDraft();
    }
}

void RunProgressionComponent::OpenDraft(Engine::Scene& scene) {
    ENGINE_TRACE_FUNC();
    ++m_Level;
    RollThreeDistinctCards();
    m_DraftOverlay.Cards = m_CurrentCards;
    m_DraftOverlay.OnCardSelected = [this](size_t cardIdx) {
        SelectCard(cardIdx);
    };
    m_DraftOverlay.Open(scene);
    ENGINE_INFO("RunProgression: Leveled up to {}! Opened draft overlay with {} cards",
        m_Level, m_CurrentCards.size());

    Engine::SoundPlayParams levelParams;
    levelParams.Bus = Engine::AudioBus::UI;
    levelParams.PitchMin = 1.0f;
    levelParams.PitchMax = 1.0f;
    Sandbox::PlaySfxCue("assets/audio/sfx_level_up.wav", levelParams);
}

void RunProgressionComponent::CloseDraft() {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    m_DraftOverlay.Close(go ? go->GetScene() : nullptr);
    ENGINE_DEBUG("RunProgression: Closed draft overlay");
}

void RunProgressionComponent::RollThreeDistinctCards() {
    ENGINE_TRACE_FUNC();
    m_CurrentCards.clear();
    std::vector<Engine::BranchDefinition> pool = BuildCandidatePool();
    if (pool.empty()) {
        ENGINE_WARN("RunProgression::RollThreeDistinctCards: Candidate branch pool is empty");
    }

    for (int pick = 0; pick < 3 && !pool.empty(); ++pick) {
        float totalWeight = 0.0f;
        for (const auto& def : pool) {
            totalWeight += GetRarityWeight(def.Rarity);
        }
        float roll = NextFloat01() * totalWeight;
        size_t chosenIdx = 0;
        for (size_t i = 0; i < pool.size(); ++i) {
            roll -= GetRarityWeight(pool[i].Rarity);
            if (roll <= 0.0f) {
                chosenIdx = i;
                break;
            }
        }
        m_CurrentCards.push_back(pool[chosenIdx]);
        pool.erase(pool.begin() + static_cast<ptrdiff_t>(chosenIdx));
    }
    ENGINE_DEBUG("RunProgression: Rolled {} distinct branch cards", m_CurrentCards.size());
}

std::vector<Engine::BranchDefinition> RunProgressionComponent::BuildCandidatePool() {
    ENGINE_TRACE_FUNC();
    if (Engine::GameplayData::IsInitialized()) {
        const auto& all = Engine::GameplayData::Branches().GetAll();
        if (all.size() >= 3u) {
            ENGINE_DEBUG("RunProgression: Using {} branch definitions from GameplayData", all.size());
            return all;
        }
    }
    ENGINE_WARN("RunProgression: GameplayData branches unavailable/insufficient; using built-in fallback pool");
    return {
        { "branch_blade_dance", "Blade Dance", "Faster weapon swings.", "Common", {}, "AttackRate", 0.15f, "" },
        { "branch_thick_bark", "Thick Bark", "+25 Max Health.", "Common", {}, "MaxHealth", 25.0f, "" },
        { "branch_ignited_edges", "Ignited Edges", "Melee hits ignite enemies.", "Rare", {}, "BurnDamageOnHit", 6.0f, "" },
        { "branch_cleaving_momentum", "Cleaving Momentum", "+25 deg Swing Arc.", "Rare", {}, "SwingArcDeg", 25.0f, "" },
        { "branch_solar_flare", "Solar Flare", "Stoking blinds nearby enemies.", "Epic", {}, "BlindDuration", 2.0f, "" },
        { "branch_eternal_beacon", "Eternal Beacon", "Torch regenerates fuel.", "Legendary", {}, "BeaconRegenRate", 1.5f, "" }
    };
}

TorchComponent* RunProgressionComponent::ResolveTorch(Engine::GameObject& player) noexcept {
    return TorchComponent::FindOnEntityOrChildren(&player);
}

float RunProgressionComponent::NextFloat01() noexcept {
    return m_Rng.NextFloat01();
}

} // namespace Sandbox
