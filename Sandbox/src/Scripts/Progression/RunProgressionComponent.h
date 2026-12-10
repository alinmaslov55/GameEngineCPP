#ifndef SANDBOX_RUN_PROGRESSION_COMPONENT_H
#define SANDBOX_RUN_PROGRESSION_COMPONENT_H

#include "Scripts/UI/Overlays/BranchDraftOverlay.h"
#include "Scripts/Utils/SplitMixRng.h"

#include <Engine/Data/GameplayDefinitions.h>
#include <Engine/Scene/ECS/Component.h>

#include <cstddef>
#include <string>
#include <vector>

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox {

class TorchComponent;

class RunProgressionComponent final : public Engine::Component {
public:
    static constexpr float kWeightCommon = 60.0f;
    static constexpr float kWeightRare = 28.0f;
    static constexpr float kWeightEpic = 10.0f;
    static constexpr float kWeightLegendary = 2.0f;

    [[nodiscard]] static int ComputeThresholdForLevel(int level) noexcept;
    [[nodiscard]] static float GetRarityWeight(const std::string& rarity) noexcept;

    [[nodiscard]] int GetLevel() const noexcept;
    [[nodiscard]] int GetNextLevelThreshold() const noexcept;
    [[nodiscard]] bool IsDraftOpen() const noexcept;
    [[nodiscard]] const std::vector<Engine::BranchDefinition>& GetCurrentCards() const noexcept;
    [[nodiscard]] const std::vector<Engine::GameObject*>& GetCardButtons() const noexcept;
    [[nodiscard]] const std::vector<std::string>& GetAcquiredBranchIds() const noexcept;

    void Awake() override;
    void Update(float deltaTime) override;

    bool SelectCard(size_t cardIndex);
    void ApplyBranchCard(const Engine::BranchDefinition& card);
    void RestoreProgress(int level, const std::vector<std::string>& acquiredBranchIds);

    void OnDestroy() override;

private:
    void OpenDraft(Engine::Scene& scene);
    void CloseDraft();
    void RollThreeDistinctCards();

    [[nodiscard]] static std::vector<Engine::BranchDefinition> BuildCandidatePool();
    [[nodiscard]] static TorchComponent* ResolveTorch(Engine::GameObject& player) noexcept;

    float NextFloat01() noexcept;

    int m_Level = 0;
    Sandbox::SplitMixRng m_Rng{ 0x51C8A231ULL };
    Sandbox::UI::BranchDraftOverlay m_DraftOverlay;
    std::vector<Engine::BranchDefinition> m_CurrentCards;
    std::vector<std::string> m_AcquiredBranchIds;
};

} // namespace Sandbox

#endif // SANDBOX_RUN_PROGRESSION_COMPONENT_H
