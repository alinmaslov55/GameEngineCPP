#include "Scene/StartMenuScene.h"

#include "Scene/ScenePrefabs.h"
#include "Scripts/Progression/RunTransitionService.h"
#include "Scripts/UI/Overlays/SimulationPauseStack.h"
#include "Scripts/UI/UIWidgetBuilder.h"
#include "Scripts/Utils/AudioCueHelper.h"

#include <Engine/Audio/AudioManager.h>
#include <Engine/Audio/MusicDirector.h>
#include <Engine/Core/Assets/ResourceManager.h>
#include <Engine/Data/GameplayData.h>
#include <Engine/Data/SaveManager.h>
#include <Engine/Particles/ParticleSystem.h>
#include <Engine/Renderer/SpriteRenderer.h>
#include <Engine/Renderer/Textures/Texture.h>
#include <Engine/Scene/Components/CameraComponent.h>
#include <Engine/Scene/Components/LightComponents.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Terrain/Streaming/TerrainChunkManager.h>
#include <Engine/UI/Widgets/UILabel.h>
#include <Engine/Utils/Logger.h>

#include <array>
#include <filesystem>

namespace Sandbox {

namespace {

void ConfigureStartMenuTerrainLayers(Engine::TerrainChunkManager& chunkMgr) {
    ENGINE_TRACE_FUNC();
    chunkMgr.SetLayerTexturePath(0, "assets/diorama/grass_seamless.png");
    chunkMgr.SetLayerTilingScale(0, 0.42f);
    chunkMgr.SetLayerGlossiness(0, 0.12f);

    chunkMgr.SetLayerTexturePath(1, "assets/diorama/dirt_seamless.png");
    chunkMgr.SetLayerTilingScale(1, 0.45f);
    chunkMgr.SetLayerGlossiness(1, 0.08f);

    chunkMgr.SetLayerTexturePath(2, "assets/diorama/tar_seamless.png");
    chunkMgr.SetLayerTilingScale(2, 0.50f);
    chunkMgr.SetLayerGlossiness(2, 0.85f);

    chunkMgr.SetLayerTexturePath(3, "assets/diorama/chalk_seamless.png");
    chunkMgr.SetLayerTilingScale(3, 0.48f);
    chunkMgr.SetLayerGlossiness(3, 0.25f);

    chunkMgr.SetLayerTexturePath(4, "assets/diorama/cobble_seamless.png");
    chunkMgr.SetLayerTilingScale(4, 0.48f);
    chunkMgr.SetLayerGlossiness(4, 0.35f);

    chunkMgr.SetBlendSharpness(0.68f);
    chunkMgr.SetEdgeDarkening(0.18f);
}

void SpawnDioramaProp(Engine::Scene& scene,
                      const char* name,
                      const std::shared_ptr<Engine::Texture>& texture,
                      const glm::vec3& position,
                      const glm::vec3& scale,
                      Engine::SpriteRenderer::BillboardMode billboardMode,
                      float windSwayWeight = 0.0f) {
    if (!texture || !texture->IsLoaded()) {
        ENGINE_WARN("StartMenuScene: Spawning prop '{}' with unloaded/null texture", name ? name : "<unnamed>");
    }
    Engine::GameObject* prop = scene.CreateGameObject(name);
    prop->GetTransform()->position = position;
    prop->GetTransform()->scale = scale;

    auto* sprite = prop->AddComponent<Engine::SpriteRenderer>();
    sprite->SetTexture(texture);
    sprite->SetBillboardMode(billboardMode);
    sprite->SetAlphaCutoff(0.18f);
    sprite->SetWindSwayWeight(windSwayWeight);
}

struct StartMenuTransitionRegistrar {
    StartMenuTransitionRegistrar() {
        StartMenuScene::EnsureFactoryRegistered();
    }
};
static StartMenuTransitionRegistrar s_StartMenuTransitionRegistrar;

} // namespace

void StartMenuScene::EnsureFactoryRegistered() {
    if (!RunTransitionService::HasStartMenuFactory()) {
        RunTransitionService::RegisterStartMenuFactory([]() {
            return StartMenuScene::Create();
        });
    }
}

bool StartMenuScene::IsStartMenuScene(const Engine::Scene& scene) {
    return scene.GetName() == "StartMenu";
}

std::shared_ptr<Engine::Scene> StartMenuScene::Create() {
    ENGINE_TRACE_FUNC();
    EnsureFactoryRegistered();
    UI::SimulationPauseStack::Reset();
    Sandbox::RegisterUIButtonSounds();
    ENGINE_INFO("StartMenuScene: Creating StartMenu diorama scene...");

    if (!Engine::GameplayData::IsInitialized()) {
        std::filesystem::path dataDir = Engine::ResourceManager::GetAssetRoot() / "assets" / "data";
        if (!std::filesystem::exists(dataDir)) {
            ENGINE_WARN("StartMenuScene: Data directory '{}' missing; falling back to 'Sandbox/assets/data'", dataDir.string());
            dataDir = "Sandbox/assets/data";
        }
        if (std::filesystem::exists(dataDir)) {
            ENGINE_DEBUG("StartMenuScene: Initializing GameplayData from '{}'", dataDir.string());
            Engine::GameplayData::Init(dataDir.string());
        } else {
            ENGINE_WARN("StartMenuScene: GameplayData directory '{}' not found; skipping init", dataDir.string());
        }
    }

    // Load & apply persistent user settings before rendering frame 1
    Engine::UserSettingsData userSettings;
    if (Engine::SaveManager::LoadUserSettings(userSettings)) {
        ENGINE_DEBUG("StartMenuScene: Loaded and applied user settings");
    } else {
        ENGINE_DEBUG("StartMenuScene: No saved user settings found; applying defaults");
    }
    Engine::SaveManager::ApplyUserSettings(userSettings);

    auto scene = std::make_shared<Engine::Scene>("StartMenu");

    auto& cam = scene->GetCamera();
    cam.SetFOVDegrees(30.0f);
    cam.SetPitchDegrees(32.0f);
    cam.SetYawDegrees(0.0f);
    cam.SetDistance(12.5f);
    cam.SetFocalPoint({ 0.0f, 0.0f, 0.2f });

    // 1. Atmospheric twilight dusk lighting, HDR storybook post-process, and meadow breeze wind
    AtmosphereConfig menuAtmos;
    menuAtmos.LightName = "MenuMoonLight";
    menuAtmos.LightPosition = { 0.0f, 11.0f, 0.0f };
    menuAtmos.ElevationDegrees = 34.0f;
    menuAtmos.AzimuthDegrees = -32.0f;
    menuAtmos.SunColor = { 0.48f, 0.56f, 0.82f };
    menuAtmos.SunIntensity = 0.52f;
    menuAtmos.AmbientColor = { 0.16f, 0.20f, 0.34f };
    menuAtmos.AmbientIntensity = 0.28f;
    menuAtmos.CastShadows = true;
    menuAtmos.ShadowSoftness = 1.55f;
    menuAtmos.AddPostProcess = true;
    menuAtmos.AddWindZone = true;
    ScenePrefabs::CreateAtmosphere(*scene, menuAtmos);

    // 2. Sanctuary cobblestone clearing terrain (static window centered at origin)
    Engine::GameObject* terrainObject = scene->CreateGameObject("StartMenuTerrain");
    auto* chunkMgr = terrainObject->AddComponent<Engine::TerrainChunkManager>(16.0f, 65u, 2, 3);
    chunkMgr->AutoStreamWithCamera = false;
    ConfigureStartMenuTerrainLayers(*chunkMgr);

    Engine::WorldGenConfig worldConfig;
    worldConfig.Enabled = true;
    worldConfig.SpawnSceneEntities = false;
    worldConfig.Seed = 101ULL;
    worldConfig.OriginSafeRadius = 10.0f;
    chunkMgr->ConfigureProceduralWorld(worldConfig);
    chunkMgr->UpdateStreaming({ 0.0f, 0.0f, 0.0f });
    chunkMgr->FlushPendingGenerations();
    chunkMgr->DrainReadyPayloads();

    // 3. Dedicated non-playable focal Camera entity (no PlayerController in StartMenuScene)
    Engine::GameObject* menuCamGo = scene->CreateGameObject("MenuCamera");
    menuCamGo->GetTransform()->position = { 0.0f, 0.0f, 0.2f };
    auto* menuCamComp = menuCamGo->AddComponent<Engine::CameraComponent>();
    menuCamComp->FOV = 30.0f;
    menuCamComp->Distance = 12.5f;
    menuCamComp->Pitch = 32.0f;
    menuCamComp->Yaw = 0.0f;
    menuCamComp->SmoothFollow = false;
    menuCamComp->ResetToTarget(menuCamGo->GetTransform()->position);
    menuCamComp->ApplySettings();

    // 4. Center Sanctuary Brazier with flickering PointLight and rising ash embers
    auto brazierTex = Engine::ResourceManager::Load<Engine::Texture>("assets/diorama/ritual_brazier.png");
    auto emberTex = Engine::ResourceManager::Load<Engine::Texture>("assets/diorama/ash_ember.png");

    Engine::GameObject* brazier = scene->CreateGameObject("MenuBrazier");
    brazier->SetTag(Engine::EntityTag::SafeZoneBrazier);
    brazier->GetTransform()->position = { 0.0f, 0.0f, -0.4f };
    brazier->GetTransform()->scale = { 1.45f, 1.65f, 1.0f };

    auto* brazierSprite = brazier->AddComponent<Engine::SpriteRenderer>();
    brazierSprite->SetTexture(brazierTex);
    brazierSprite->SetBillboardMode(Engine::SpriteRenderer::BillboardMode::ViewPlane);
    brazierSprite->SetAlphaCutoff(0.18f);
    brazierSprite->SetEmissive(0.55f);

    auto* brazierLight = brazier->AddComponent<Engine::PointLightComponent>();
    brazierLight->Color = { 1.0f, 0.58f, 0.22f };
    brazierLight->Intensity = 2.65f;
    brazierLight->Radius = 9.0f;
    brazierLight->Falloff = 1.6f;
    brazierLight->HeightOffset = 0.90f;
    brazierLight->Priority = Engine::LightPriority::Critical_HeroTorch;
    brazierLight->Semantic = Engine::LightSemantic::SafeLifeline;
    brazierLight->CastShadows = true;
    brazierLight->ShadowSoftness = 1.6f;
    brazierLight->ShadowBias = 0.0025f;
    brazierLight->Flicker = true;
    brazierLight->FlickerSpeed = 8.5f;
    brazierLight->FlickerAmount = 0.14f;

    auto* emberFx = brazier->AddComponent<Engine::ParticleSystem>(240);
    emberFx->ParticleTexture = emberTex;
    emberFx->AutoEmit = true;
    emberFx->EmitRate = 18.0f;
    emberFx->SpawnOffset = { 0.0f, 0.85f, 0.0f };
    emberFx->EmissiveParticles = true;
    emberFx->TemplateProps.velocity = { 0.0f, 1.25f, 0.0f };
    emberFx->TemplateProps.velocityVariation = { 0.45f, 0.40f, 0.45f };
    emberFx->TemplateProps.sizeBegin = 0.16f;
    emberFx->TemplateProps.sizeEnd = 0.02f;
    emberFx->TemplateProps.lifeTime = 1.65f;

    // 5. Perimeter swaying pines, shrines, banners, and grass tufts
    auto pineTex = Engine::ResourceManager::Load<Engine::Texture>("assets/diorama/pine_tree.png");
    auto shrineTex = Engine::ResourceManager::Load<Engine::Texture>("assets/diorama/cult_shrine.png");
    auto bannerTex = Engine::ResourceManager::Load<Engine::Texture>("assets/diorama/cult_banner.png");
    auto grassTex = Engine::ResourceManager::Load<Engine::Texture>("assets/diorama/tall_grass_tuft.png");

    static const std::array<glm::vec3, 8> kPinePositions = {
        glm::vec3{ -5.8f, 0.0f, -4.6f },
        glm::vec3{ -3.1f, 0.0f, -5.8f },
        glm::vec3{  0.2f, 0.0f, -6.2f },
        glm::vec3{  3.3f, 0.0f, -5.7f },
        glm::vec3{  5.9f, 0.0f, -4.4f },
        glm::vec3{ -6.5f, 0.0f, -1.6f },
        glm::vec3{  6.6f, 0.0f, -1.4f },
        glm::vec3{ -5.4f, 0.0f,  2.1f }
    };
    for (size_t i = 0; i < kPinePositions.size(); ++i) {
        const float heightScale = (i % 2 == 0) ? 3.2f : 2.8f;
        SpawnDioramaProp(*scene, "MenuPine", pineTex, kPinePositions[i],
                         { heightScale * 0.72f, heightScale, 1.0f },
                         Engine::SpriteRenderer::BillboardMode::CylindricalY, 0.85f);
    }

    SpawnDioramaProp(*scene, "MenuShrineLeft", shrineTex, { -3.2f, 0.0f, -2.5f },
                     { 1.45f, 1.95f, 1.0f }, Engine::SpriteRenderer::BillboardMode::ViewPlane, 0.0f);
    SpawnDioramaProp(*scene, "MenuShrineRight", shrineTex, { 3.2f, 0.0f, -2.5f },
                     { 1.45f, 1.95f, 1.0f }, Engine::SpriteRenderer::BillboardMode::ViewPlane, 0.0f);
    SpawnDioramaProp(*scene, "MenuBannerLeft", bannerTex, { -1.85f, 0.0f, -1.8f },
                     { 0.95f, 1.85f, 1.0f }, Engine::SpriteRenderer::BillboardMode::ViewPlane, 0.55f);
    SpawnDioramaProp(*scene, "MenuBannerRight", bannerTex, { 1.85f, 0.0f, -1.8f },
                     { 0.95f, 1.85f, 1.0f }, Engine::SpriteRenderer::BillboardMode::ViewPlane, 0.55f);

    static const std::array<glm::vec3, 6> kGrassPositions = {
        glm::vec3{ -2.7f, 0.0f, -0.7f },
        glm::vec3{  2.8f, 0.0f, -0.8f },
        glm::vec3{ -4.1f, 0.0f,  0.9f },
        glm::vec3{  4.0f, 0.0f,  1.1f },
        glm::vec3{ -1.4f, 0.0f, -3.6f },
        glm::vec3{  1.5f, 0.0f, -3.5f }
    };
    for (const auto& pos : kGrassPositions) {
        SpawnDioramaProp(*scene, "MenuGrass", grassTex, pos, { 0.85f, 0.85f, 1.0f },
                         Engine::SpriteRenderer::BillboardMode::ViewPlane, 1.0f);
    }

    // 6. Sanctuary music track
    if (Engine::AudioManager::IsInitialized()) {
        Engine::MusicDirector::PlaySingleTrack("assets/audio/mus_sanctuary_hub.ogg", 1.2f);
    } else {
        ENGINE_WARN("StartMenuScene: AudioManager not initialized; skipping sanctuary menu music");
    }

    // 7. Start Menu UI overlay host (reusing SanctuaryStationComponent::Kind::StartMenu)
    Engine::GameObject* uiHost = scene->CreateGameObject("StartMenuHost");
    uiHost->AddComponent<StartMenuControllerComponent>(SanctuaryStationKind::StartMenu);

    // 8. Corner version badge (bottom-right inside safe area)
    Engine::GameObject* badgeGo = scene->CreateGameObject("MenuVersionBadge");
    if (auto* badgeLbl = UI::WidgetBuilder::MakeLabel(
            *badgeGo, "v0.1 Alpha", 0.60f, Engine::TextAlignH::Right, Engine::TextAlignV::Middle)) {
        badgeLbl->rectTransform.Anchor = Engine::UIAnchor::BottomRight;
        badgeLbl->rectTransform.PortraitAnchorOverride = Engine::UIAnchor::BottomRight;
        badgeLbl->rectTransform.UsePortraitOverride = true;
        badgeLbl->rectTransform.Pivot = { 1.0f, 0.0f };
        badgeLbl->rectTransform.AnchoredOffset = { -18.0f, 14.0f };
        badgeLbl->rectTransform.Size = { 180.0f, 28.0f };
        badgeLbl->rectTransform.ZOrder = 225;
        badgeLbl->dropShadow = true;
        badgeLbl->color = { 0.78f, 0.76f, 0.84f, 0.85f };
    }

    ENGINE_INFO("StartMenuScene: Created StartMenu scene ({} entities)", scene->GetGameObjects().size());
    return scene;
}

} // namespace Sandbox
