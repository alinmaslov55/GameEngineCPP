#include "Scene/ScenePrefabs.h"

#include <Engine/Audio/AudioClip.h>
#include <Engine/Audio/AudioSource.h>
#include <Engine/Core/Assets/ResourceManager.h>
#include <Engine/Particles/ParticleSystem.h>
#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Renderer/SpriteRenderer.h>
#include <Engine/Renderer/Textures/Texture.h>
#include <Engine/Scene/Components/CameraComponent.h>
#include <Engine/Scene/Components/FoliageWindComponents.h>
#include <Engine/Scene/Components/LightComponents.h>
#include <Engine/Scene/Components/PostProcessComponent.h>
#include <Engine/Scene/Components/SquashStretchComponent.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>

namespace Sandbox {

void ScenePrefabs::EnsureChildSocket(Engine::Scene& scene, Engine::GameObject& parent, const char* socketName) {
    ENGINE_TRACE_FUNC();
    for (Engine::Transform* child : parent.GetTransform()->GetChildren()) {
        if (child && child->GetGameObject() && child->GetGameObject()->GetName() == socketName) {
            return;
        }
    }
    Engine::GameObject* socketGo = scene.CreateGameObject(socketName);
    socketGo->GetTransform()->SetParent(parent.GetTransform(), false);
    ENGINE_DEBUG("ScenePrefabs: Created child socket '{}' on '{}'", socketName, parent.GetName());
}

void ScenePrefabs::ConfigurePlayerVisualsAndCamera(Engine::Scene& scene,
                                                   Engine::GameObject& player,
                                                   float torchIntensity,
                                                   bool attachCamera,
                                                   bool attachSockets) {
    ENGINE_TRACE_FUNC();
    if (!player.GetComponent<Engine::SpriteRenderer>()) {
        auto heroTex = Engine::ResourceManager::Load<Engine::Texture>("assets/diorama/hero_lamb.png");
        if (!heroTex || !heroTex->IsLoaded()) {
            ENGINE_WARN("ScenePrefabs: Failed to load hero sprite texture 'assets/diorama/hero_lamb.png'");
        }
        auto* playerSprite = player.AddComponent<Engine::SpriteRenderer>();
        playerSprite->SetTexture(heroTex);
        playerSprite->SetBillboardMode(Engine::SpriteRenderer::BillboardMode::ViewPlane);
        playerSprite->SetAlphaCutoff(0.18f);
    }

    if (!player.GetComponent<Engine::PointLightComponent>()) {
        auto* heroTorch = player.AddComponent<Engine::PointLightComponent>();
        heroTorch->Color = { 1.0f, 0.58f, 0.22f };
        heroTorch->Intensity = torchIntensity;
        heroTorch->Radius = 7.5f;
        heroTorch->Falloff = 1.7f;
        heroTorch->HeightOffset = 0.90f;
        heroTorch->Priority = Engine::LightPriority::Critical_HeroTorch;
        heroTorch->Semantic = Engine::LightSemantic::SafeLifeline;
        heroTorch->CastShadows = true;
        heroTorch->ShadowSoftness = 1.6f;
        heroTorch->ShadowBias = 0.0025f;
        heroTorch->Flicker = true;
        heroTorch->FlickerSpeed = 8.5f;
        heroTorch->FlickerAmount = 0.14f;
    }

    if (!player.GetComponent<Engine::SquashStretchComponent>()) {
        player.AddComponent<Engine::SquashStretchComponent>();
    }

    if (attachCamera && !player.GetComponent<Engine::CameraComponent>()) {
        auto* camComp = player.AddComponent<Engine::CameraComponent>();
        camComp->FOV = 32.0f;
        camComp->Distance = 15.0f;
        camComp->Pitch = 40.0f;
        camComp->SmoothFollow = true;
        camComp->ResetToTarget(player.GetTransform()->position);
    }

    if (attachSockets) {
        EnsureChildSocket(scene, player, "TorchSocket");
        EnsureChildSocket(scene, player, "WeaponSocket");
    }
    ENGINE_DEBUG("ScenePrefabs: Configured player visuals/camera on '{}' (torchIntensity={:.2f}, attachCamera={}, attachSockets={})",
                 player.GetName(), torchIntensity, attachCamera, attachSockets);
}

Engine::GameObject* ScenePrefabs::CreateAtmosphere(Engine::Scene& scene, const AtmosphereConfig& cfg) {
    ENGINE_TRACE_FUNC();
    Engine::GameObject* lightObj = scene.CreateGameObject(cfg.LightName);
    lightObj->GetTransform()->position = cfg.LightPosition;
    auto* dirLight = lightObj->AddComponent<Engine::DirectionalLightComponent>();
    dirLight->ElevationDegrees = cfg.ElevationDegrees;
    dirLight->AzimuthDegrees = cfg.AzimuthDegrees;
    dirLight->SunColor = cfg.SunColor;
    dirLight->SunIntensity = cfg.SunIntensity;
    dirLight->AmbientColor = cfg.AmbientColor;
    dirLight->AmbientIntensity = cfg.AmbientIntensity;
    dirLight->CastShadows = cfg.CastShadows;
    dirLight->ShadowSoftness = cfg.ShadowSoftness;

    if (cfg.AddPostProcess) {
        Engine::GameObject* postProcessObject = scene.CreateGameObject("Post Process Volume");
        auto* postProcess = postProcessObject->AddComponent<Engine::PostProcessComponent>();
        postProcess->ApplyPreset(Engine::PostProcessComponent::Preset::CultStorybook);
    }

    if (cfg.AddWindZone) {
        Engine::GameObject* windObject = scene.CreateGameObject("Wind Zone");
        auto* windZone = windObject->AddComponent<Engine::WindComponent>();
        windZone->ApplyPreset(Engine::WindComponent::Preset::GentleMeadowBreeze);
    }

    ENGINE_DEBUG("ScenePrefabs: Created atmosphere '{}' (elev={:.1f}, azim={:.1f}, sunIntensity={:.2f}, postProcess={}, windZone={})",
                 cfg.LightName, cfg.ElevationDegrees, cfg.AzimuthDegrees, cfg.SunIntensity, cfg.AddPostProcess, cfg.AddWindZone);
    return lightObj;
}

Engine::GameObject* ScenePrefabs::CreateDefaultPlayer(Engine::Scene& scene, const PlayerPrefabConfig& cfg) {
    ENGINE_TRACE_FUNC();
    Engine::GameObject* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->GetTransform()->position = cfg.Position;
    player->GetTransform()->scale = cfg.Scale;

    player->AddComponent<Engine::ParticleSystem>(500);

    auto* playerRb = player->AddComponent<Engine::Rigidbody2D>();
    playerRb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    playerRb->UseGravityY = true;
    playerRb->GroundLevelY = 0.0f;
    playerRb->UseTerrainFriction = cfg.UseTerrainFriction;

    auto* playerCollider = player->AddComponent<Engine::BoxCollider2D>();
    playerCollider->size = { 0.55f, 0.45f };
    playerCollider->Friction = 0.0f;

    auto* playerAudio = player->AddComponent<Engine::AudioSource>();
    auto jumpClip = Engine::ResourceManager::Load<Engine::AudioClip>("jump.wav");
    if (!jumpClip) {
        ENGINE_WARN("ScenePrefabs: Failed to load player jump audio clip 'jump.wav'");
    }
    playerAudio->SetClip(jumpClip);

    ConfigurePlayerVisualsAndCamera(scene, *player, cfg.TorchIntensity, cfg.AttachCamera, cfg.AttachSockets);
    ENGINE_DEBUG("ScenePrefabs: Created default Player at ({:.2f}, {:.2f}, {:.2f}), useTerrainFriction={}",
                 cfg.Position.x, cfg.Position.y, cfg.Position.z, cfg.UseTerrainFriction);
    return player;
}

} // namespace Sandbox
