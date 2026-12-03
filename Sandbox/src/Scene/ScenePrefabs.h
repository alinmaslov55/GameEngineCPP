#ifndef SANDBOX_SCENE_PREFABS_H
#define SANDBOX_SCENE_PREFABS_H

#include <glm/glm.hpp>

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox {

struct AtmosphereConfig {
    const char* LightName = "MoonLight";
    glm::vec3 LightPosition = { 0.0f, 12.0f, 0.0f };
    float ElevationDegrees = 36.0f;
    float AzimuthDegrees = -35.0f;
    glm::vec3 SunColor = { 0.42f, 0.50f, 0.78f };
    float SunIntensity = 0.25f;
    glm::vec3 AmbientColor = { 0.14f, 0.18f, 0.30f };
    float AmbientIntensity = 0.22f;
    bool CastShadows = true;
    float ShadowSoftness = 1.45f;
    bool AddPostProcess = true;
    bool AddWindZone = true;
};

struct PlayerPrefabConfig {
    glm::vec3 Position = { 0.0f, 0.0f, 2.5f };
    glm::vec3 Scale = { 1.25f, 1.35f, 1.0f };
    float TorchIntensity = 2.25f;
    bool UseTerrainFriction = true;
    bool AttachCamera = true;
    bool AttachSockets = true;
};

/// @brief Shared entity prefab builders for AlphaRun, SanctuaryHub, and DemoScene.
class ScenePrefabs {
public:
    static void EnsureChildSocket(Engine::Scene& scene, Engine::GameObject& parent, const char* socketName);

    static void ConfigurePlayerVisualsAndCamera(Engine::Scene& scene,
                                                Engine::GameObject& player,
                                                float torchIntensity = 2.25f,
                                                bool attachCamera = true,
                                                bool attachSockets = true);

    static Engine::GameObject* CreateAtmosphere(Engine::Scene& scene, const AtmosphereConfig& cfg = {});

    static Engine::GameObject* CreateDefaultPlayer(Engine::Scene& scene, const PlayerPrefabConfig& cfg = {});
};

} // namespace Sandbox

#endif // SANDBOX_SCENE_PREFABS_H
