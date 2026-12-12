#include "Scene/AlphaRunScene.h"
#include "Scene/ScenePrefabs.h"
#include "Scene/StartMenuScene.h"
#include "Scripts/Progression/RunTransitionService.h"
#include "Scripts/Utils/AudioCueHelper.h"

#include "Engine/Audio/AudioClip.h"
#include "Engine/Audio/AudioManager.h"
#include "Engine/Audio/MusicDirector.h"
#include "Engine/Audio/AudioSource.h"
#include "Engine/Core/Assets/ResourceManager.h"
#include "Engine/Data/GameplayData.h"
#include "Engine/Particles/ParticleSystem.h"
#include "Engine/Physics/Components/PhysicsComponents.h"
#include "Engine/Renderer/SpriteRenderer.h"
#include "Engine/Renderer/Textures/Texture.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/FoliageWindComponents.h"
#include "Engine/Scene/Components/LightComponents.h"
#include "Engine/Scene/Components/PostProcessComponent.h"
#include "Engine/Scene/Components/SquashStretchComponent.h"
#include "Engine/Scene/ECS/EntityTag.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/Serialization/SceneSerializer.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Terrain/Streaming/TerrainChunkManager.h"
#include <Engine/Utils/Logger.h>
#include "Scripts/UI/AlphaHUDController.h"
#include "Scripts/UI/PauseControllerComponent.h"
#include "Scripts/World/ArenaStreamingDriver.h"
#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Player/PlayerController.h"
#include "Scripts/Player/PlayerStatsComponent.h"
#include "Scripts/Runes/RuneCasterComponent.h"
#include "Scripts/Progression/RunProgressionComponent.h"
#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/UI/RunSummaryController.h"
#include "Scripts/Sanctuary/SanctuaryStationComponent.h"
#include "Scripts/Deployables/StructurePlacerComponent.h"
#include "Scripts/World/TorchComponent.h"
#include "Scripts/Enemies/WaveDirectorComponent.h"
#include "Scripts/Weapons/WeaponController.h"

namespace Sandbox {

namespace {

void ConfigureArenaTerrainLayers(Engine::TerrainChunkManager& chunkMgr) {
    ENGINE_TRACE_FUNC();
    // Pass paths directly without allocating redundant standalone 2D GPU textures (packed into Texture2DArray)
    // Layer 0: Blackwood Thickets (mossy forest floor)
    chunkMgr.SetLayerTexturePath(0, "assets/diorama/grass_seamless.png");
    chunkMgr.SetLayerTilingScale(0, 0.42f);
    chunkMgr.SetLayerGlossiness(0, 0.12f);

    // Layer 1: Ash Barrens (dry soot)
    chunkMgr.SetLayerTexturePath(1, "assets/diorama/dirt_seamless.png");
    chunkMgr.SetLayerTilingScale(1, 0.45f);
    chunkMgr.SetLayerGlossiness(1, 0.08f);

    // Layer 2: Tar Bogs (glossy black flammable pools)
    chunkMgr.SetLayerTexturePath(2, "assets/diorama/tar_seamless.png");
    chunkMgr.SetLayerTilingScale(2, 0.50f);
    chunkMgr.SetLayerGlossiness(2, 0.85f);

    // Layer 3: Chalk Highlands (slippery pale limestone)
    chunkMgr.SetLayerTexturePath(3, "assets/diorama/chalk_seamless.png");
    chunkMgr.SetLayerTilingScale(3, 0.48f);
    chunkMgr.SetLayerGlossiness(3, 0.25f);

    // Layer 4: Sanctuary Cobble (origin safe clearing & POI plazas)
    chunkMgr.SetLayerTexturePath(4, "assets/diorama/cobble_seamless.png");
    chunkMgr.SetLayerTilingScale(4, 0.48f);
    chunkMgr.SetLayerGlossiness(4, 0.35f);

    chunkMgr.SetBlendSharpness(0.68f);
    chunkMgr.SetEdgeDarkening(0.18f);
}

void EnsureTransitionFactoriesRegistered() {
    StartMenuScene::EnsureFactoryRegistered();
    if (!RunTransitionService::HasFactories()) {
        RunTransitionService::RegisterFactories(
            [](uint64_t seed) {
                auto runScene = AlphaRunScene::Create(seed);
                AlphaRunScene::BindRuntimeGameplayScripts(runScene);
                return runScene;
            },
            []() {
                return AlphaRunScene::CreateSanctuaryHubScene();
            });
    }
}

struct AlphaTransitionRegistrar {
    AlphaTransitionRegistrar() { EnsureTransitionFactoriesRegistered(); }
};
static AlphaTransitionRegistrar s_AlphaTransitionRegistrar;

} // namespace

std::shared_ptr<Engine::Scene> AlphaRunScene::Create(uint64_t seed) {
    ENGINE_TRACE_FUNC();
    EnsureTransitionFactoriesRegistered();
    RegisterUIButtonSounds();
    ENGINE_INFO("AlphaRunScene: Creating AlphaRun scene (seed={})", seed);
    RunSessionManager::Get().ActiveRunSeed = seed;
    auto scene = std::make_shared<Engine::Scene>("AlphaRun");

    auto& cam = scene->GetCamera();
    cam.SetFOVDegrees(32.0f);
    cam.SetPitchDegrees(40.0f);
    cam.SetYawDegrees(0.0f);
    cam.SetDistance(15.0f);
    cam.SetFocalPoint({ 0.0f, 0.0f, 1.5f });

    // 1. Nighttime Cool-Indigo Moonlight + HDR Post-Processing & Night Breeze
    AtmosphereConfig nightAtmos;
    nightAtmos.LightName = "MoonLight";
    nightAtmos.LightPosition = { 0.0f, 12.0f, 0.0f };
    nightAtmos.ElevationDegrees = 36.0f;
    nightAtmos.AzimuthDegrees = -35.0f;
    nightAtmos.SunColor = { 0.42f, 0.50f, 0.78f };
    nightAtmos.SunIntensity = kNightMoonIntensity;
    nightAtmos.AmbientColor = { 0.14f, 0.18f, 0.30f };
    nightAtmos.AmbientIntensity = 0.22f;
    nightAtmos.CastShadows = true;
    nightAtmos.ShadowSoftness = 1.45f;
    ScenePrefabs::CreateAtmosphere(*scene, nightAtmos);

    // 3. Infinite Procedural Biome Terrain (TER-01/02/03)
    Engine::GameObject* terrainObject = scene->CreateGameObject("Terrain");
    auto* chunkMgr = terrainObject->AddComponent<Engine::TerrainChunkManager>(16.0f, 65u, 3, 6);
    chunkMgr->AutoStreamWithCamera = true;
    ConfigureArenaTerrainLayers(*chunkMgr);

    Engine::WorldGenConfig worldConfig;
    worldConfig.Enabled = true;
    worldConfig.SpawnSceneEntities = true;
    worldConfig.Seed = seed;
    worldConfig.OriginSafeRadius = kOriginSafeRadiusMeters;
    worldConfig.PoiApronRadius = 3.5f;
    worldConfig.PoiSuperCellChunks = 3;
    chunkMgr->ConfigureProceduralWorld(worldConfig);

    // Pre-populate the initial 7x7 chunk window around the origin clearing
    chunkMgr->UpdateStreaming({ 0.0f, 0.0f, 0.0f });
    chunkMgr->FlushPendingGenerations();
    chunkMgr->DrainReadyPayloads();
    ENGINE_DEBUG("AlphaRunScene: Pre-populated initial terrain chunks (safeRadius={:.1f}m, activeChunks={})",
                 kOriginSafeRadiusMeters, chunkMgr->GetActiveChunkCount());

    // 4. Central Sanctuary Brazier at (0, 0, 0) lighting the 8.0m Cobblestone clearing
    auto brazierTex = Engine::ResourceManager::Load<Engine::Texture>("assets/diorama/ritual_brazier.png");
    if (!brazierTex || !brazierTex->IsLoaded()) {
        ENGINE_WARN("AlphaRunScene: Failed to load brazier texture 'assets/diorama/ritual_brazier.png'");
    }
    Engine::GameObject* brazier = scene->CreateGameObject("Sanctuary Brazier");
    brazier->SetTag(Engine::EntityTag::SafeZoneBrazier);
    brazier->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    brazier->GetTransform()->scale = { 1.35f, 1.55f, 1.0f };
    auto* brazierSprite = brazier->AddComponent<Engine::SpriteRenderer>();
    brazierSprite->SetTexture(brazierTex);
    brazierSprite->SetBillboardMode(Engine::SpriteRenderer::BillboardMode::ViewPlane);
    brazierSprite->SetAlphaCutoff(0.18f);
    brazierSprite->SetEmissive(0.45f);

    auto* brazierCollider = brazier->AddComponent<Engine::BoxCollider2D>();
    brazierCollider->size = { 0.85f, 0.55f };

    auto* brazierLight = brazier->AddComponent<Engine::PointLightComponent>();
    brazierLight->Color = { 1.0f, 0.56f, 0.20f };
    brazierLight->Intensity = 2.4f;
    brazierLight->Radius = 8.5f;
    brazierLight->Falloff = 1.6f;
    brazierLight->HeightOffset = 0.85f;
    brazierLight->Priority = Engine::LightPriority::High_Tactical;
    brazierLight->Semantic = Engine::LightSemantic::SafeLifeline;
    brazierLight->CastShadows = true;
    brazierLight->ShadowSoftness = 1.6f;
    brazierLight->ShadowBias = 0.0025f;
    brazierLight->Flicker = true;
    brazierLight->FlickerSpeed = 7.5f;
    brazierLight->FlickerAmount = 0.16f;

    // 5. Player ("Hero Lamb") inside the 8.0m safe clearing with 360° shadow-casting Torch
    PlayerPrefabConfig playerCfg;
    playerCfg.Position = { 0.0f, 0.0f, 2.5f };
    playerCfg.UseTerrainFriction = true;
    ScenePrefabs::CreateDefaultPlayer(*scene, playerCfg);

    auto* pauseGo = scene->CreateGameObject("PauseController");
    pauseGo->AddComponent<PauseControllerComponent>();

    ENGINE_INFO("AlphaRunScene: Created scene '{}' ({} entities)",
                scene->GetName(), scene->GetGameObjects().size());
    return scene;
}

void AlphaRunScene::BindRuntimeGameplayScripts(const std::shared_ptr<Engine::Scene>& runtimeScene) {
    ENGINE_TRACE_FUNC();
    EnsureTransitionFactoriesRegistered();
    if (!runtimeScene) {
        ENGINE_WARN("AlphaRunScene::BindRuntimeGameplayScripts called with null scene");
        return;
    }

    if (!Engine::GameplayData::IsInitialized()) {
        ENGINE_INFO("AlphaRunScene: Initializing GameplayData from 'Sandbox/assets/data'");
        Engine::GameplayData::Init("Sandbox/assets/data");
    }

    bool hasWaveDirector = false;
    bool hasAlphaHUD = false;
    bool hasPauseController = false;
    bool foundPlayer = false;
    {
        Engine::Scene::ScopedIterationGuard iterGuard(*runtimeScene);
        for (const auto& goPtr : runtimeScene->GetGameObjects()) {
            if (!goPtr) {
                continue;
            }
            if (goPtr->GetComponent<WaveDirectorComponent>()) {
                hasWaveDirector = true;
            }
            if (goPtr->GetComponent<AlphaHUDController>()) {
                hasAlphaHUD = true;
            }
            if (goPtr->GetComponent<PauseControllerComponent>()) {
                hasPauseController = true;
            }
            if (goPtr->GetName() == "Terrain") {
                if (auto* chunkMgr = goPtr->GetComponent<Engine::TerrainChunkManager>()) {
                    chunkMgr->AutoStreamWithCamera = false;
                }
            }
            if (goPtr->GetName() == "Player") {
                foundPlayer = true;
                if (auto* rb = goPtr->GetComponent<Engine::Rigidbody2D>()) {
                    rb->UseTerrainFriction = true;
                }
                if (!goPtr->GetComponent<PlayerController>()) {
                    goPtr->AddComponent<PlayerController>();
                }
                auto* stats = goPtr->GetComponent<PlayerStatsComponent>();
                if (!stats) {
                    stats = goPtr->AddComponent<PlayerStatsComponent>();
                }
                auto* health = goPtr->GetComponent<HealthComponent>();
                if (!health) {
                    health = goPtr->AddComponent<HealthComponent>();
                    health->DestroyOnDeath = false;
                    health->InvulnOnHitDuration = 0.25f;
                    health->ResetHealth(stats->MaxHP);
                }
                Engine::GameObject* playerPtr = goPtr.get();
                health->OnDamaged = [playerPtr](const DamageEvent&, float) {
                    if (auto* pStats = playerPtr->GetComponent<PlayerStatsComponent>()) {
                        if (auto* pHealth = playerPtr->GetComponent<HealthComponent>()) {
                            pStats->HP = pHealth->CurrentHP;
                            pStats->MaxHP = pHealth->MaxHP;
                        }
                    }
                };
                if (!goPtr->GetComponent<WeaponController>()) {
                    goPtr->AddComponent<WeaponController>();
                }
                if (!goPtr->GetComponent<RuneCasterComponent>()) {
                    goPtr->AddComponent<RuneCasterComponent>();
                }
                if (!goPtr->GetComponent<StructurePlacerComponent>()) {
                    goPtr->AddComponent<StructurePlacerComponent>();
                }
                if (!goPtr->GetComponent<RunProgressionComponent>()) {
                    goPtr->AddComponent<RunProgressionComponent>();
                }
                if (!goPtr->GetComponent<Engine::CameraComponent>()) {
                    auto* camComp = goPtr->AddComponent<Engine::CameraComponent>();
                    camComp->FOV = 32.0f;
                    camComp->Distance = 15.0f;
                    camComp->Pitch = 40.0f;
                    camComp->SmoothFollow = true;
                    camComp->ResetToTarget(goPtr->GetTransform()->GetWorldPosition());
                }
                if (!goPtr->GetComponent<ArenaStreamingDriver>()) {
                    goPtr->AddComponent<ArenaStreamingDriver>();
                }

                ScenePrefabs::EnsureChildSocket(*runtimeScene, *goPtr, "TorchSocket");
                ScenePrefabs::EnsureChildSocket(*runtimeScene, *goPtr, "WeaponSocket");
                for (Engine::Transform* child : goPtr->GetTransform()->GetChildren()) {
                    if (child && child->GetGameObject() && child->GetGameObject()->GetName() == "TorchSocket") {
                        if (!child->GetGameObject()->GetComponent<TorchComponent>()) {
                            child->GetGameObject()->AddComponent<TorchComponent>();
                        }
                        break;
                    }
                }

                RunSessionManager::Get().ApplyRootUpgradesToPlayer(*goPtr);
                ENGINE_DEBUG("AlphaRunScene: Bound gameplay scripts and sockets to Player");
            }
        }
    }

    if (!foundPlayer) {
        ENGINE_WARN("AlphaRunScene: No 'Player' entity found while binding runtime scripts for '{}'",
                    runtimeScene->GetName());
    }
    if (!hasWaveDirector) {
        auto* directorGo = runtimeScene->CreateGameObject("WaveDirector");
        directorGo->AddComponent<WaveDirectorComponent>();
    }
    if (!hasAlphaHUD) {
        auto* hudGo = runtimeScene->CreateGameObject("AlphaHUD");
        hudGo->AddComponent<AlphaHUDController>();
    }
    if (!hasPauseController) {
        auto* pauseGo = runtimeScene->CreateGameObject("PauseController");
        pauseGo->AddComponent<PauseControllerComponent>();
    }

    BindHarvestableProps(*runtimeScene);
    if (Engine::AudioManager::IsInitialized()) {
        Engine::MusicDirector::PlaySynchronizedStems({
            "assets/audio/mus_run_dread.ogg",
            "assets/audio/mus_run_combat.ogg",
            "assets/audio/mus_run_frenzy.ogg"
        }, 1.2f);
    } else {
        ENGINE_WARN("AlphaRunScene: AudioManager not initialized; skipping synchronized run music stems");
    }
    ENGINE_INFO("AlphaRunScene: Bound runtime gameplay scripts for '{}' (waveDirectorAdded={}, hudAdded={}, pauseAdded={})",
                runtimeScene->GetName(), !hasWaveDirector, !hasAlphaHUD, !hasPauseController);
}

std::shared_ptr<Engine::Scene> AlphaRunScene::CreateSanctuaryHubScene() {
    ENGINE_TRACE_FUNC();
    EnsureTransitionFactoriesRegistered();
    RegisterUIButtonSounds();
    auto hub = std::make_shared<Engine::Scene>("SanctuaryHub");
    if (!Engine::GameplayData::IsInitialized()) {
        ENGINE_INFO("AlphaRunScene: Initializing GameplayData from 'Sandbox/assets/data'");
        Engine::GameplayData::Init("Sandbox/assets/data");
    }
    auto& session = RunSessionManager::Get();
    ENGINE_INFO("AlphaRunScene: Creating SanctuaryHub scene (slot={})", session.SlotIndex);
    session.LoadOrCreateProfile(session.SlotIndex);

    auto& cam = hub->GetCamera();
    cam.SetFOVDegrees(32.0f);
    cam.SetPitchDegrees(40.0f);
    cam.SetYawDegrees(0.0f);
    cam.SetDistance(15.0f);
    cam.SetFocalPoint({ 0.0f, 0.0f, 1.5f });

    AtmosphereConfig hubAtmos;
    hubAtmos.LightName = "SanctuarySun";
    hubAtmos.LightPosition = { 0.0f, 10.0f, 0.0f };
    hubAtmos.SunColor = { 1.0f, 0.90f, 0.72f };
    hubAtmos.SunIntensity = 0.85f;
    hubAtmos.AmbientColor = { 0.34f, 0.38f, 0.56f };
    hubAtmos.AmbientIntensity = 0.50f;
    ScenePrefabs::CreateAtmosphere(*hub, hubAtmos);

    PlayerPrefabConfig hubPlayerCfg;
    hubPlayerCfg.Position = { 0.0f, 0.0f, 2.5f };
    hubPlayerCfg.UseTerrainFriction = false;
    Engine::GameObject* player = ScenePrefabs::CreateDefaultPlayer(*hub, hubPlayerCfg);
    player->AddComponent<PlayerController>();
    player->AddComponent<PlayerStatsComponent>();
    player->AddComponent<WeaponController>();
    player->AddComponent<RuneCasterComponent>();

    auto addStation = [&](const char* name, SanctuaryStationKind kind, glm::vec3 pos) {
        auto* stGo = hub->CreateGameObject(name);
        stGo->GetTransform()->position = pos;
        auto* st = stGo->AddComponent<SanctuaryStationComponent>();
        st->Kind = kind;
        return stGo;
    };

    addStation("Weapon Rack", SanctuaryStationKind::WeaponRack, { -3.5f, 0.0f, 0.5f });
    addStation("Rune Pedestal", SanctuaryStationKind::RunePedestal, { 3.5f, 0.0f, 0.5f });
    addStation("Root Altar", SanctuaryStationKind::RootAltar, { 0.0f, 0.0f, -1.5f });
    addStation("Northern Umbral Gate", SanctuaryStationKind::UmbralGate, { 0.0f, 0.0f, -5.5f });

    auto* titleGo = hub->CreateGameObject("TitleOverlay");
    titleGo->AddComponent<TitleOverlayComponent>()->Kind = SanctuaryStationKind::TitleOverlay;

    auto* hubPauseGo = hub->CreateGameObject("PauseController");
    hubPauseGo->AddComponent<PauseControllerComponent>();

    if (Engine::AudioManager::IsInitialized()) {
        Engine::MusicDirector::PlaySingleTrack("assets/audio/mus_sanctuary_hub.ogg", 1.2f);
    } else {
        ENGINE_WARN("AlphaRunScene: AudioManager not initialized; skipping SanctuaryHub music");
    }

    if (session.ConsumeReturningToSanctuaryFlag()) {
        ENGINE_DEBUG("AlphaRunScene: Returning to Sanctuary; triggering milestone autosave");
        session.AutosaveMilestone(hub.get());
    }

    ENGINE_INFO("AlphaRunScene: Created SanctuaryHub scene ({} entities)", hub->GetGameObjects().size());
    return hub;
}

void AlphaRunScene::BindSanctuaryHubScripts(const std::shared_ptr<Engine::Scene>& runtimeScene) {
    ENGINE_TRACE_FUNC();
    EnsureTransitionFactoriesRegistered();
    if (!runtimeScene) {
        ENGINE_WARN("AlphaRunScene::BindSanctuaryHubScripts called with null scene");
        return;
    }
    if (!Engine::GameplayData::IsInitialized()) {
        ENGINE_INFO("AlphaRunScene: Initializing GameplayData from 'Sandbox/assets/data'");
        Engine::GameplayData::Init("Sandbox/assets/data");
    }
    bool hasPauseController = false;
    bool foundPlayer = false;
    {
        Engine::Scene::ScopedIterationGuard iterGuard(*runtimeScene);
        for (const auto& goPtr : runtimeScene->GetGameObjects()) {
            if (!goPtr) {
                continue;
            }
            if (goPtr->GetComponent<PauseControllerComponent>()) {
                hasPauseController = true;
            }
            if (goPtr->GetName() != "Player") {
                continue;
            }
            foundPlayer = true;
            if (!goPtr->GetComponent<PlayerController>()) goPtr->AddComponent<PlayerController>();
            if (!goPtr->GetComponent<PlayerStatsComponent>()) goPtr->AddComponent<PlayerStatsComponent>();
            if (!goPtr->GetComponent<WeaponController>()) goPtr->AddComponent<WeaponController>();
            if (!goPtr->GetComponent<RuneCasterComponent>()) goPtr->AddComponent<RuneCasterComponent>();
            ScenePrefabs::ConfigurePlayerVisualsAndCamera(*runtimeScene, *goPtr);
        }
    }
    if (!foundPlayer) {
        ENGINE_WARN("AlphaRunScene: No 'Player' entity found while binding SanctuaryHub scripts for '{}'",
                    runtimeScene->GetName());
    }
    if (!hasPauseController) {
        auto* pauseGo = runtimeScene->CreateGameObject("PauseController");
        pauseGo->AddComponent<PauseControllerComponent>();
    }
    if (Engine::AudioManager::IsInitialized()) {
        Engine::MusicDirector::PlaySingleTrack("assets/audio/mus_sanctuary_hub.ogg", 1.2f);
    } else {
        ENGINE_WARN("AlphaRunScene: AudioManager not initialized; skipping SanctuaryHub music");
    }

    auto& session = RunSessionManager::Get();
    if (session.ConsumeReturningToSanctuaryFlag()) {
        ENGINE_DEBUG("AlphaRunScene: Returning to Sanctuary; triggering milestone autosave");
        session.AutosaveMilestone(runtimeScene.get());
    }
    ENGINE_INFO("AlphaRunScene: Bound SanctuaryHub scripts for '{}' (pauseAdded={})",
                runtimeScene->GetName(), !hasPauseController);
}

bool AlphaRunScene::IsSanctuaryHubScene(const Engine::Scene& scene) {
    if (scene.GetName() == "SanctuaryHub") {
        return true;
    }
    for (const auto& go : scene.GetGameObjects()) {
        if (go && go->GetComponent<SanctuaryStationComponent>()) {
            return true;
        }
    }
    return false;
}

bool AlphaRunScene::IsAlphaScene(const Engine::Scene& scene) {
    if (IsSanctuaryHubScene(scene)) {
        return false;
    }
    const std::string& name = scene.GetName();
    if (name == "AlphaRun" || name == "AlphaTest") {
        return true;
    }
    for (const auto& go : scene.GetGameObjects()) {
        if (go && (go->GetName() == "Sanctuary Brazier" || go->GetName() == "WaveDirector")) {
            return true;
        }
    }
    return false;
}

bool AlphaRunScene::SaveAlphaTestScene(const std::string& filepath, uint64_t seed) {
    ENGINE_TRACE_FUNC();
    auto scene = Create(seed);
    if (!scene) {
        ENGINE_ERROR("AlphaRunScene::SaveAlphaTestScene failed to create scene (seed={})", seed);
        return false;
    }
    scene->SetName("AlphaTest");
    Engine::SceneSerializer serializer(scene);
    const bool ok = serializer.Serialize(filepath);
    if (ok) {
        ENGINE_INFO("AlphaRunScene: Saved AlphaTest scene to '{}' (seed={})", filepath, seed);
    } else {
        ENGINE_ERROR("AlphaRunScene: Failed to serialize AlphaTest scene to '{}'", filepath);
    }
    return ok;
}

} // namespace Sandbox
