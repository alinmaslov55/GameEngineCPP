#ifndef SANDBOX_STRUCTURE_PLACER_COMPONENT_H
#define SANDBOX_STRUCTURE_PLACER_COMPONENT_H

#include <Engine/Scene/ECS/Component.h>
#include <Engine/UI/Widgets/UIRadialWheelComponent.h>
#include <glm/vec3.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>

namespace Engine {
class GameObject;
class Prefab;
class Scene;
} // namespace Engine

namespace Sandbox {

class StructurePlacerComponent final : public Engine::Component {
public:
    float PlacementDistance = 2.2f;
    float ClearanceRadius = 0.55f;

    void Awake() override;

    [[nodiscard]] int GetWoodCost(Engine::RadialWheelItem item) const;
    [[nodiscard]] glm::vec3 ComputePlacementPosition() const;
    [[nodiscard]] bool IsPlacementClear(const glm::vec3& worldPos) const;
    Engine::GameObject* TryPlaceStructure(Engine::RadialWheelItem item);
    Engine::GameObject* RestoreStructureAt(Engine::RadialWheelItem item,
                                             const glm::vec3& worldPos,
                                             float currentHealth);

    void Update(float deltaTime) override;

    [[nodiscard]] static size_t GetCachedPrefabCount() noexcept;
    static void ClearPrefabCache() noexcept;

private:
    static std::unordered_map<std::string, std::shared_ptr<Engine::Prefab>>& GetPrefabCache();
    [[nodiscard]] static Engine::UIRadialWheelComponent* FindRadialWheel(Engine::Scene& scene) noexcept;

    Engine::GameObject* InstantiateStructure(Engine::Scene& scene,
                                             Engine::RadialWheelItem item,
                                             const glm::vec3& worldPos) const;
};

} // namespace Sandbox

#endif // SANDBOX_STRUCTURE_PLACER_COMPONENT_H
