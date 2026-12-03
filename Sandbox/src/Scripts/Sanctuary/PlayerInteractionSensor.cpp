#include "Scripts/Sanctuary/PlayerInteractionSensor.h"

#include "Scripts/Sanctuary/SanctuaryStationComponent.h"
#include "Scripts/Utils/SceneContext.h"

#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <glm/glm.hpp>

namespace Sandbox {

NearestInteractableResult PlayerInteractionSensor::FindNearest(Engine::Scene& scene,
                                                               const glm::vec2& playerPos,
                                                               Engine::GameObject* player) {
    NearestInteractableResult best;
    const auto& stations = SceneContext::GetStations(scene);
    if (stations.empty()) {
        return best;
    }

    if (!player) {
        player = SceneContext::GetPlayer(scene);
    }

    for (SanctuaryStationComponent* station : stations) {
        if (!station || !station->IsEnabled() || station->Kind == SanctuaryStationKind::TitleOverlay) {
            continue;
        }
        auto* obj = station->GetGameObject();
        if (!obj || obj->IsPendingDestroy() || !obj->IsActiveInHierarchy()) {
            continue;
        }
        if (player && !station->CanInteract(scene, *player)) {
            continue;
        }
        const glm::vec3 pos3 = obj->GetTransform()->GetWorldPosition();
        const glm::vec2 diff(pos3.x - playerPos.x, pos3.z - playerPos.y);
        const float distSq = glm::dot(diff, diff);
        const float radiusSq = station->InteractRadius * station->InteractRadius;
        if (distSq <= radiusSq && distSq < best.DistanceSq) {
            best.DistanceSq = distSq;
            best.Station = station;
            best.PromptText = station->GetPromptText();
        }
    }
    return best;
}

} // namespace Sandbox
