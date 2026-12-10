#include "Scripts/Deployables/StructurePlacerComponent.h"

#include "Scripts/Combat/CombatMath.h"
#include "Scripts/Deployables/DeployableRegistry.h"
#include "Scripts/Deployables/DeployableStructureComponent.h"
#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Player/PlayerController.h"
#include "Scripts/Player/PlayerStatsComponent.h"
#include "Scripts/Utils/SceneContext.h"

#include <Engine/Core/Input/Input.h>
#include <Engine/Core/Assets/ResourceManager.h>
#include <Engine/Data/GameplayData.h>
#include <Engine/Data/GameplayDefinitions.h>
#include <Engine/Physics/PhysicsLayer.h>
#include <Engine/Physics/PhysicsQueries.h>
#include <Engine/Renderer/SpriteRenderer.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Prefab.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <filesystem>
#include <utility>
#include <vector>

namespace Sandbox {

void StructurePlacerComponent::Awake() {
    Engine::Input::BindActionIfUnbound("DropWheel", {
        .PrimaryKey = SDL_SCANCODE_TAB,
        .SecondaryKey = SDL_SCANCODE_UNKNOWN,
        .MouseButton = 0,
        .PadButton = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
        .PadTriggerAxis = SDL_GAMEPAD_AXIS_INVALID
    });
}

int StructurePlacerComponent::GetWoodCost(Engine::RadialWheelItem item) const {
    return Sandbox::DeployableRegistry::ResolveWoodCost(item);
}

glm::vec3 StructurePlacerComponent::ComputePlacementPosition() const {
    auto* go = GetGameObject();
    if (!go) {
        return glm::vec3(0.0f);
    }
    const glm::vec3 origin = go->GetTransform()->GetWorldPosition();
    glm::vec2 aim{ 0.0f, 1.0f };
    if (auto* pc = go->GetComponent<PlayerController>()) {
        aim = pc->GetAimDirectionXZ();
    }
    aim = Sandbox::CombatMath::SafeNormalizeXZ(aim, { 0.0f, 1.0f });
    return { origin.x + aim.x * PlacementDistance, 0.0f, origin.z + aim.y * PlacementDistance };
}

bool StructurePlacerComponent::IsPlacementClear(const glm::vec3& worldPos) const {
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene) {
        return false;
    }
    std::vector<Engine::GameObject*> hits;
    const uint64_t mask = Engine::PhysicsLayer::Environment | Engine::PhysicsLayer::LowObstacle;
    Engine::PhysicsQueries::OverlapCircleXZ(*scene, { worldPos.x, worldPos.z }, ClearanceRadius, mask, hits);
    for (Engine::GameObject* hit : hits) {
        if (hit && hit != go && !hit->IsPendingDestroy()) {
            return false;
        }
    }
    return true;
}

Engine::GameObject* StructurePlacerComponent::TryPlaceStructure(Engine::RadialWheelItem item) {
    if (item == Engine::RadialWheelItem::None) {
        return nullptr;
    }
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    auto* stats = go ? go->GetComponent<PlayerStatsComponent>() : nullptr;
    if (!go || !scene || !stats) {
        return nullptr;
    }

    const int cost = GetWoodCost(item);
    if (stats->Wood < cost) {
        return nullptr;
    }

    const glm::vec3 placePos = ComputePlacementPosition();
    if (!IsPlacementClear(placePos)) {
        if (Engine::Input::GetActiveDeviceMode() == Engine::InputDeviceMode::Gamepad) {
            Engine::Input::TriggerGamepadRumble(0.0f, 0.25f, 60u);
        }
        return nullptr;
    }

    stats->Wood -= cost;
    Engine::GameObject* spawned = InstantiateStructure(*scene, item, placePos);
    if (!spawned) {
        stats->Wood += cost;
        return nullptr;
    }

    auto* deployable = spawned->GetComponent<DeployableStructureComponent>();
    if (!deployable) {
        deployable = spawned->AddComponent<DeployableStructureComponent>();
    }
    deployable->SetKind(item);
    return spawned;
}

Engine::GameObject* StructurePlacerComponent::RestoreStructureAt(Engine::RadialWheelItem item,
                                                                 const glm::vec3& worldPos,
                                                                 float currentHealth) {
    if (item == Engine::RadialWheelItem::None) {
        return nullptr;
    }
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene) {
        return nullptr;
    }
    Engine::GameObject* spawned = InstantiateStructure(*scene, item, worldPos);
    if (!spawned) {
        return nullptr;
    }
    auto* deployable = spawned->GetComponent<DeployableStructureComponent>();
    if (!deployable) {
        deployable = spawned->AddComponent<DeployableStructureComponent>();
    }
    deployable->SetKind(item);
    if (auto* health = spawned->GetComponent<HealthComponent>()) {
        health->CurrentHP = std::clamp(currentHealth, 1.0f, std::max(1.0f, health->MaxHP));
    }
    return spawned;
}

void StructurePlacerComponent::Update(float /*deltaTime*/) {
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!go || !scene) {
        return;
    }

    auto* wheel = FindRadialWheel(*scene);
    if (wheel) {
        if (auto* stats = go->GetComponent<PlayerStatsComponent>()) {
            wheel->AvailableWood = static_cast<uint32_t>(std::max(0, stats->Wood));
        }
        if (Engine::Input::IsActionJustPressed("DropWheel") && !wheel->IsOpen) {
            wheel->OnConfirmDrop = [this](int /*wedge*/, Engine::RadialWheelItem item) {
                TryPlaceStructure(item);
            };
            wheel->Open();
        } else if (wheel->IsOpen && !Engine::Input::IsActionPressed("DropWheel")) {
            if (wheel->ActiveWedge >= 0) {
                wheel->ConfirmSelection(wheel->ActiveWedge);
            } else {
                wheel->Close();
            }
        }
    }

    for (const auto& entry : Sandbox::DeployableRegistry::All()) {
        if (entry.Hotkey != SDL_SCANCODE_UNKNOWN && Engine::Input::IsKeyJustPressed(entry.Hotkey)) {
            TryPlaceStructure(entry.Item);
            break;
        }
    }
}

size_t StructurePlacerComponent::GetCachedPrefabCount() noexcept {
    return GetPrefabCache().size();
}

void StructurePlacerComponent::ClearPrefabCache() noexcept {
    GetPrefabCache().clear();
}

std::unordered_map<std::string, std::shared_ptr<Engine::Prefab>>& StructurePlacerComponent::GetPrefabCache() {
    static std::unordered_map<std::string, std::shared_ptr<Engine::Prefab>> cache;
    return cache;
}

Engine::UIRadialWheelComponent* StructurePlacerComponent::FindRadialWheel(Engine::Scene& scene) noexcept {
    return Sandbox::SceneContext::GetRadialWheel<Engine::UIRadialWheelComponent>(scene);
}

Engine::GameObject* StructurePlacerComponent::InstantiateStructure(Engine::Scene& scene,
                                                                   Engine::RadialWheelItem item,
                                                                   const glm::vec3& worldPos) const {
    const auto* desc = Sandbox::DeployableRegistry::Find(item);
    std::string prefabRelPath;
    if (desc && Engine::GameplayData::IsInitialized()) {
        if (const auto* def = Engine::GameplayData::Drops().Find(desc->DropId)) {
            prefabRelPath = def->PrefabPath;
        }
    }
    if (prefabRelPath.empty() && desc && desc->FallbackPrefabPath) {
        prefabRelPath = desc->FallbackPrefabPath;
    }

    if (!prefabRelPath.empty()) {
        const std::string cacheKey = (desc && desc->DropId) ? std::string(desc->DropId) : prefabRelPath;
        auto& cache = GetPrefabCache();
        auto it = cache.find(cacheKey);
        if (it == cache.end()) {
            std::error_code ec;
            std::string resolved = Engine::ResourceManager::ResolvePath(prefabRelPath);
            if (!std::filesystem::exists(resolved, ec)) {
                resolved = Engine::ResourceManager::ResolvePath("assets/" + prefabRelPath);
            }
            if (std::filesystem::exists(resolved, ec)) {
                if (auto loaded = Engine::Prefab::LoadFromFile(resolved)) {
                    it = cache.emplace(cacheKey, std::move(loaded)).first;
                }
            }
        }
        if (it != cache.end() && it->second) {
            if (auto* inst = scene.InstantiatePrefab(*it->second, worldPos)) {
                return inst;
            }
        }
    }

    const char* fallbackName = desc ? desc->DisplayName : "DeployableStructure";
    auto* fallbackGo = scene.CreateGameObject(fallbackName);
    fallbackGo->GetTransform()->position = worldPos;
    fallbackGo->AddComponent<Engine::SpriteRenderer>()->SetBillboardMode(Engine::SpriteRenderer::BillboardMode::ViewPlane);
    return fallbackGo;
}

} // namespace Sandbox
