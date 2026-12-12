#include "Scripts/Player/PlayerController.h"

#include "Scripts/Combat/CombatMath.h"
#include "Scripts/Player/PlayerStatsComponent.h"
#include "Scripts/Weapons/WeaponController.h"

#include <Engine/Animation/Animator.h>
#include <Engine/Audio/AudioSource.h>
#include <Engine/Core/Input/Input.h>
#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Physics/PhysicsLayer.h>
#include <Engine/Physics/PhysicsQueries.h>
#include <Engine/Renderer/SpriteRenderer.h>
#include <Engine/Scene/Components/CameraComponent.h>
#include <Engine/Scene/Components/FoliageWindComponents.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneManager.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>

#include <algorithm>
#include <cmath>

namespace Sandbox {

void PlayerController::Awake() {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("PlayerController initialized (GAM-01 Brawler Mode)");
    Engine::Input::BindActionIfUnbound("Dodge", {
        .PrimaryKey = SDL_SCANCODE_SPACE,
        .SecondaryKey = SDL_SCANCODE_LSHIFT,
        .MouseButton = 0,
        .PadButton = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
        .SecondaryPadButton = SDL_GAMEPAD_BUTTON_SOUTH,
        .PadTriggerAxis = SDL_GAMEPAD_AXIS_INVALID
    });

    if (auto* go = GetGameObject()) {
        if (auto* rb = go->GetComponent<Engine::Rigidbody2D>()) {
            rb->UseTerrainFriction = true;
        }
    }

    m_DustProps.colorBegin = { 0.82f, 0.78f, 0.68f, 0.85f };
    m_DustProps.colorEnd = { 0.82f, 0.78f, 0.68f, 0.0f };
    m_DustProps.sizeBegin = 0.16f;
    m_DustProps.sizeEnd = 0.38f;
    m_DustProps.lifeTime = 0.45f;
    m_DustProps.velocity = { 0.0f, 0.55f, 0.0f };
    m_DustProps.velocityVariation = { 0.45f, 0.2f, 0.45f };
}

glm::vec3 PlayerController::GetMovementInput() const {
    if (Engine::Input::IsGameplayInputBlocked()) {
        return glm::vec3(0.0f);
    }
    const glm::vec2 moveInput = Engine::Input::GetMoveVector(0.20f);
    const float inputLenSq = moveInput.x * moveInput.x + moveInput.y * moveInput.y;
    if (inputLenSq <= 1e-5f) {
        return glm::vec3(0.0f);
    }

    glm::vec3 forwardXZ = { 0.0f, 0.0f, -1.0f };
    glm::vec3 rightXZ   = { 1.0f, 0.0f,  0.0f };
    ResolveCameraBasis(rightXZ, forwardXZ);

    const glm::vec3 movement = forwardXZ * moveInput.y + rightXZ * moveInput.x;
    const glm::vec2 moveXZ = Sandbox::CombatMath::SafeNormalizeXZ({ movement.x, movement.z }, { 0.0f, 0.0f });
    if (moveXZ.x == 0.0f && moveXZ.y == 0.0f) {
        return glm::vec3(0.0f);
    }

    const float analogMagnitude = std::min(1.0f, std::sqrt(inputLenSq));
    return glm::vec3(moveXZ.x, 0.0f, moveXZ.y) * analogMagnitude;
}

bool PlayerController::TriggerDodgeRoll(const glm::vec2& directionXZ) {
    ENGINE_TRACE_FUNC();
    if (m_DodgeTimer > 0.0f || m_DodgeCooldownTimer > 0.0f) {
        ENGINE_DEBUG("PlayerController: Dodge rejected (dodgeTimer={:.2f}s, cooldown={:.2f}s)",
            m_DodgeTimer, m_DodgeCooldownTimer);
        return false;
    }

    const glm::vec2 dir = Sandbox::CombatMath::SafeNormalizeXZ(directionXZ, m_LastFacingXZ);

    m_DodgeDirXZ = dir;
    m_LastFacingXZ = dir;
    m_DodgeTimer = dodgeDuration;
    m_DodgeCooldownTimer = dodgeCooldown;
    m_DodgeBufferTimer = 0.0f;
    m_InvulnTimer = dodgeDuration;

    auto* go = GetGameObject();
    if (go) {
        if (auto* wc = go->GetComponent<WeaponController>()) {
            wc->CancelForDodge();
        }
        if (auto* sr = go->GetComponent<Engine::SpriteRenderer>()) {
            if (m_DodgeDirXZ.x < -0.05f) {
                sr->SetFlipX(true);
            } else if (m_DodgeDirXZ.x > 0.05f) {
                sr->SetFlipX(false);
            }
        }
    }
    auto* transform = go ? go->GetTransform() : nullptr;
    auto* rb = go ? go->GetComponent<Engine::Rigidbody2D>() : nullptr;
    if (rb && rb->Type == Engine::Rigidbody2D::BodyType::Dynamic) {
        rb->SetLinearDampingRuntime(dodgeLinearDamping);
        rb->SetVelocityXZ(m_DodgeDirXZ * (dodgeSpeed * 1.15f));
        if (rb->UseGravityY && (!transform || rb->IsGrounded(transform->position.y))) {
            rb->LaunchVertical(dodgeHopVelocity);
        }
    } else if (transform && transform->position.y <= 1e-4f && m_FallbackVerticalVelocity <= 0.0f) {
        m_FallbackVerticalVelocity = dodgeHopVelocity;
    }

    if (go) {
        if (auto* ss = go->GetComponent<Engine::SquashStretchComponent>()) {
            ss->TriggerImpulse(ss->JumpLaunchStretch * 0.85f, (m_DodgeDirXZ.x >= 0.0f ? -10.0f : 10.0f));
        }
        if (auto* ps = go->GetComponent<Engine::ParticleSystem>()) {
            if (transform) {
                Engine::ParticleProps burstProps = m_DustProps;
                burstProps.position = transform->GetWorldPosition();
                burstProps.position.y += 0.08f;
                ps->EmitBurst(burstProps, 6u);
            }
        }
        if (auto* audio = go->GetComponent<Engine::AudioSource>()) {
            audio->Play();
        }
        if (auto* cam = go->GetComponent<Engine::CameraComponent>()) {
            cam->AddTrauma(0.12f, -m_DodgeDirXZ * 0.15f);
        }
        if (Engine::Input::GetActiveDeviceMode() == Engine::InputDeviceMode::Gamepad) {
            Engine::Input::TriggerGamepadRumble(0.18f, 0.10f, 45u);
        }
    }
    ENGINE_DEBUG("PlayerController: Dodge roll launched dir=({:.2f}, {:.2f}), duration={:.2f}s",
        m_DodgeDirXZ.x, m_DodgeDirXZ.y, dodgeDuration);
    return true;
}

void PlayerController::TriggerImpactFeedback(float trauma01, const glm::vec2& directionalKickXZ) {
    ENGINE_TRACE_FUNC();
    if (auto* go = GetGameObject()) {
        if (auto* cam = go->GetComponent<Engine::CameraComponent>()) {
            cam->AddTrauma(trauma01, directionalKickXZ);
            ENGINE_DEBUG("PlayerController: Triggered impact trauma={:.2f}, kick=({:.2f}, {:.2f})",
                trauma01, directionalKickXZ.x, directionalKickXZ.y);
        }
    }
}

bool PlayerController::IsDodging() const noexcept {
    return m_DodgeTimer > 0.0f;
}

bool PlayerController::IsInvulnerable() const noexcept {
    return m_InvulnTimer > 0.0f;
}

float PlayerController::GetDodgeCooldownRemaining() const noexcept {
    return std::max(0.0f, m_DodgeCooldownTimer);
}

const glm::vec2& PlayerController::GetAimDirectionXZ() const noexcept {
    return m_AimDirectionXZ;
}

const glm::vec2& PlayerController::GetLastFacingXZ() const noexcept {
    return m_LastFacingXZ;
}

float PlayerController::GetEffectiveMoveSpeed() const noexcept {
    return m_EffectiveMoveSpeed;
}

void PlayerController::FixedUpdate(float fixedDt) {
    auto* go = GetGameObject();
    auto* rb = go ? go->GetComponent<Engine::Rigidbody2D>() : nullptr;
    auto* transform = go ? go->GetTransform() : nullptr;
    if (!rb || rb->Type != Engine::Rigidbody2D::BodyType::Dynamic || !rb->RuntimeBody.IsValid()) {
        return;
    }

    // Sample underlying terrain surface for footwork speed & damping modulation
    float speedMultiplier = 1.0f;
    float surfaceDamping = rb->LinearDamping;
    if (auto* scene = go->GetScene(); scene && transform) {
        const glm::vec3 worldPos = transform->GetWorldPosition();
        const auto sample = scene->SampleSurfaceAtXZ(worldPos.x, worldPos.z);
        if (std::isfinite(sample.MaxSpeedMultiplier) && sample.MaxSpeedMultiplier > 0.0f) {
            speedMultiplier = sample.MaxSpeedMultiplier;
        }
        if (std::isfinite(sample.LinearDamping) && sample.LinearDamping >= 0.0f) {
            surfaceDamping = sample.LinearDamping;
        }
    }
    if (auto* stats = go->GetComponent<PlayerStatsComponent>()) {
        const float effectiveMove = stats->GetEffectiveMoveSpeedMultiplier();
        if (std::isfinite(effectiveMove) && effectiveMove > 0.0f) {
            speedMultiplier *= effectiveMove;
        }
    }
    if (auto* wc = go->GetComponent<WeaponController>()) {
        speedMultiplier *= wc->GetMovementSpeedMultiplier();
    }
    m_EffectiveMoveSpeed = moveSpeed * speedMultiplier;

    if (m_DodgeTimer > 0.0f) {
        rb->SetLinearDampingRuntime(dodgeLinearDamping);
        const float progress = std::clamp(1.0f - (m_DodgeTimer / std::max(1e-4f, dodgeDuration)), 0.0f, 1.0f);
        const float curveScale = 1.15f - 0.50f * (progress * progress);
        const float targetDodgeSpeed = dodgeSpeed * curveScale;

        // Preserve perpendicular tangent velocity from Box2D wall contacts so diagonal dodges slide smoothly
        const glm::vec2 curVel = rb->GetVelocityXZ();
        const float alongSpeed = glm::dot(curVel, m_DodgeDirXZ);
        const glm::vec2 tangentVel = curVel - m_DodgeDirXZ * alongSpeed;
        rb->SetVelocityXZ(m_DodgeDirXZ * targetDodgeSpeed + tangentVel * 0.85f);
        return;
    }

    if (transform && rb->IsGrounded(transform->position.y)) {
        rb->SetLinearDampingRuntime(surfaceDamping);
    }

    const glm::vec3 movement = GetMovementInput();
    const bool isMoving = (movement.x * movement.x + movement.z * movement.z) > 1e-5f;

    const glm::vec2 curVel = rb->GetVelocityXZ();
    const glm::vec2 targetVel = isMoving
        ? glm::vec2(movement.x * m_EffectiveMoveSpeed, movement.z * m_EffectiveMoveSpeed)
        : glm::vec2(0.0f, 0.0f);

    // Bounded acceleration preserves Box2D knockback impulses while giving crisp braking & counter-steering
    float maxAccel = isMoving ? 28.0f : 35.0f;
    if (isMoving && glm::dot(curVel, targetVel) < -1e-4f) {
        // Preserve high-speed knockback impulses above effective move speed; snap-turn normal locomotion
        const float curSpeedSq = glm::dot(curVel, curVel);
        const float maxMoveSq = m_EffectiveMoveSpeed * m_EffectiveMoveSpeed;
        if (curSpeedSq <= maxMoveSq * 1.15f) {
            maxAccel = 60.0f;
        }
    }
    const float maxDeltaV = maxAccel * std::max(0.0f, fixedDt);
    const glm::vec2 dv = targetVel - curVel;
    const float dvLen = glm::length(dv);
    if (dvLen > 1e-5f) {
        const glm::vec2 newVel = (dvLen <= maxDeltaV) ? targetVel : (curVel + (dv / dvLen) * maxDeltaV);
        rb->SetVelocityXZ(newVel.x, newVel.y);
    }
}

void PlayerController::Update(float deltaTime) {
    auto* go = GetGameObject();
    auto* transform = go ? go->GetTransform() : nullptr;
    if (!transform || !std::isfinite(deltaTime) || deltaTime <= 0.0f) return;

    Engine::Input::AdvanceDeviceIdleTimers(deltaTime);

    auto* animator = go->GetComponent<Engine::Animator>();
    auto* rb = go->GetComponent<Engine::Rigidbody2D>();

    if (m_DodgeTimer > 0.0f) {
        m_DodgeTimer = std::max(0.0f, m_DodgeTimer - deltaTime);
        if (m_DodgeTimer == 0.0f) {
            ENGINE_DEBUG("PlayerController: Dodge roll ended (cooldown remaining={:.2f}s)", m_DodgeCooldownTimer);
        }
    }
    if (m_DodgeCooldownTimer > 0.0f) {
        m_DodgeCooldownTimer = std::max(0.0f, m_DodgeCooldownTimer - deltaTime);
    }
    if (m_DodgeBufferTimer > 0.0f) {
        m_DodgeBufferTimer = std::max(0.0f, m_DodgeBufferTimer - deltaTime);
    }
    if (m_InvulnTimer > 0.0f) {
        m_InvulnTimer = std::max(0.0f, m_InvulnTimer - deltaTime);
    }

    const glm::vec3 movement = GetMovementInput();
    const bool isMoving = (movement.x * movement.x + movement.z * movement.z) > 1e-5f;
    if (isMoving) {
        m_LastFacingXZ = glm::normalize(glm::vec2(movement.x, movement.z));
    }

    // Dodge Roll (Space / Left Shift / Gamepad A) with 120ms input buffer
    if (!Engine::Input::IsGameplayInputBlocked() && Engine::Input::IsActionJustPressed("Dodge")) {
        const glm::vec2 dashDir = isMoving
            ? glm::normalize(glm::vec2(movement.x, movement.z))
            : m_AimDirectionXZ;
        if (!TriggerDodgeRoll(dashDir)) {
            m_DodgeBufferTimer = dodgeBufferWindow;
            m_BufferedDodgeDirXZ = dashDir;
            ENGINE_DEBUG("PlayerController: Buffered dodge input dir=({:.2f}, {:.2f})", dashDir.x, dashDir.y);
        }
    } else if (m_DodgeBufferTimer > 0.0f && m_DodgeTimer <= 0.0f && m_DodgeCooldownTimer <= 0.0f) {
        const glm::vec2 execDir = isMoving
            ? glm::normalize(glm::vec2(movement.x, movement.z))
            : m_BufferedDodgeDirXZ;
        ENGINE_DEBUG("PlayerController: Executing buffered dodge roll");
        TriggerDodgeRoll(execDir);
    }

    // Fallback vertical integration if no dynamic Rigidbody2D handles vertical physics
    if (!rb || rb->Type != Engine::Rigidbody2D::BodyType::Dynamic || !rb->UseGravityY) {
        if (transform->position.y > 0.0f || m_FallbackVerticalVelocity != 0.0f) {
            m_FallbackVerticalVelocity += -22.0f * deltaTime;
            transform->position.y += m_FallbackVerticalVelocity * deltaTime;
            if (transform->position.y <= 0.0f) {
                transform->position.y = 0.0f;
                m_FallbackVerticalVelocity = 0.0f;
                ENGINE_DEBUG("PlayerController: Fallback vertical landing at y=0");
            }
        }
    }

    auto* camComp = go->GetComponent<Engine::CameraComponent>();
    // 360-degree Aim Resolution, Sprite FlipX & Child Socket Orientation
    UpdateAimAndSockets(transform, camComp, deltaTime);

    // CameraComponent look-ahead & pack-density dynamic zoom (throttled to ~8 Hz)
    if (camComp) {
        float lookAheadWeight = 1.0f;
        if (!IsDodging() && Engine::Input::GetActiveDeviceMode() == Engine::InputDeviceMode::KeyboardMouse) {
            glm::vec2 hitXZ{ 0.0f };
            const glm::vec3 worldPos = transform->GetWorldPosition();
            const glm::vec2 posXZ{ worldPos.x, worldPos.z };
            if (Engine::Input::GetMouseGroundHitXZ(camComp->Camera, 0.0f, hitXZ)) {
                const float dist = glm::length(hitXZ - posXZ);
                const float t = std::clamp((dist - 1.0f) / 6.0f, 0.0f, 1.0f);
                lookAheadWeight = t * t * (3.0f - 2.0f * t);
            }
        } else if (!IsDodging() && Engine::Input::GetActiveDeviceMode() == Engine::InputDeviceMode::Gamepad) {
            const float rsMag = glm::length(Engine::Input::GetGamepadStick(true, 0.20f, 0.92f, 1.0f));
            const float lsMag = glm::length(Engine::Input::GetGamepadStick(false, 0.15f, 0.92f, 1.0f));
            lookAheadWeight = (rsMag > 1e-4f) ? rsMag : (0.45f * lsMag);
        }
        camComp->SetAimDirectionXZ(m_AimDirectionXZ * lookAheadWeight);
        m_PackZoomTimer += deltaTime;
        if (!m_PackZoomInitialized || m_PackZoomTimer >= 0.125f) {
            m_PackZoomInitialized = true;
            m_PackZoomTimer = 0.0f;
            if (auto* scene = go->GetScene()) {
                m_NearbyEnemiesScratch.clear();
                const glm::vec3 wp = transform->GetWorldPosition();
                Engine::PhysicsQueries::OverlapCircleXZ(
                    *scene,
                    { wp.x, wp.z },
                    packZoomRadius,
                    Engine::PhysicsLayer::Enemy,
                    m_NearbyEnemiesScratch
                );
                m_CachedPackZoom01 = std::clamp(
                    static_cast<float>(m_NearbyEnemiesScratch.size()) / std::max(1.0f, packZoomMaxEnemies),
                    0.0f, 1.0f);
            }
        }
        camComp->SetDynamicZoomFactor(m_CachedPackZoom01);
    }

    const bool hasDynamicBody = (rb && rb->Type == Engine::Rigidbody2D::BodyType::Dynamic && rb->RuntimeBody.IsValid());
    const bool isGrounded = hasDynamicBody ? rb->IsGrounded(transform->position.y) : (transform->position.y <= 1e-4f);

    if (m_DodgeTimer > 0.0f) {
        if (!hasDynamicBody) {
            transform->Translate(glm::vec3(m_DodgeDirXZ.x, 0.0f, m_DodgeDirXZ.y) * dodgeSpeed * deltaTime);
        }
        if (animator) animator->PlayState("Walk", m_AimDirectionXZ);
    } else if (isMoving) {
        if (!hasDynamicBody) {
            transform->Translate(movement * m_EffectiveMoveSpeed * deltaTime);
        }
        if (animator) animator->PlayState("Walk", m_AimDirectionXZ);

        m_DustTimer += deltaTime;
        if (isGrounded && m_DustTimer >= 0.08f) {
            m_DustTimer = 0.0f;
            if (auto* particleSystem = go->GetComponent<Engine::ParticleSystem>()) {
                m_DustProps.position = transform->GetWorldPosition();
                m_DustProps.position.y += 0.08f;
                particleSystem->Emit(m_DustProps);
            }
        }
    } else {
        m_DustTimer = 0.0f;
        if (animator) animator->PlayState("Idle", m_AimDirectionXZ);
    }
}

void PlayerController::ResolveCameraBasis(glm::vec3& outRightXZ, glm::vec3& outForwardXZ) const {
    if (const auto* go = GetGameObject()) {
        if (const auto* selfCam = go->GetComponent<Engine::CameraComponent>(); selfCam && selfCam->IsEnabled()) {
            outRightXZ = selfCam->Camera.GetRightXZ();
            outForwardXZ = selfCam->Camera.GetForwardXZ();
            return;
        }
        if (const auto* scene = go->GetScene()) {
            const auto& cam = scene->GetActiveCamera();
            outRightXZ = cam.GetRightXZ();
            outForwardXZ = cam.GetForwardXZ();
            return;
        }
    }
    if (auto activeScene = Engine::SceneManager::GetActiveScene()) {
        const auto& cam = activeScene->GetActiveCamera();
        outRightXZ = cam.GetRightXZ();
        outForwardXZ = cam.GetForwardXZ();
    }
}

Engine::Transform* PlayerController::FindChildByName(Engine::Transform* parent, std::string_view name) const noexcept {
    if (!parent) return nullptr;
    for (Engine::Transform* child = parent->GetFirstChild(); child != nullptr; child = child->GetNextSibling()) {
        if (child->GetGameObject() && child->GetGameObject()->GetName() == name) {
            return child;
        }
    }
    return nullptr;
}

void PlayerController::UpdateAimAndSockets(Engine::Transform* transform, const Engine::CameraComponent* selfCam, float deltaTime) {
    auto* go = GetGameObject();
    const glm::vec3 worldPos = transform->GetWorldPosition();
    const glm::vec2 posXZ{ worldPos.x, worldPos.z };

    auto* wc = go ? go->GetComponent<WeaponController>() : nullptr;
    const bool facingLocked = IsDodging() || (wc && wc->IsFacingLocked());
    const auto activeMode = Engine::Input::GetActiveDeviceMode();
    const bool strafeLocked = Engine::Input::IsActionPressed("StrafeLock") ||
        (activeMode == Engine::InputDeviceMode::KeyboardOnly && Engine::Input::IsActionPressed("Attack"));

    const glm::vec2 aimFallback = (activeMode == Engine::InputDeviceMode::KeyboardOnly)
        ? m_LastFacingXZ
        : m_AimDirectionXZ;

    if (IsDodging()) {
        m_AimDirectionXZ = m_DodgeDirXZ;
    } else if (!strafeLocked) {
        glm::vec2 targetAim = m_LastFacingXZ;
        if (selfCam && selfCam->IsEnabled()) {
            targetAim = Engine::Input::ResolveAimDirectionXZ(
                selfCam->Camera, posXZ, aimFallback);
        } else if (auto* scene = go ? go->GetScene() : nullptr) {
            targetAim = Engine::Input::ResolveAimDirectionXZ(
                scene->GetActiveCamera(), posXZ, aimFallback);
        } else if (auto activeScene = Engine::SceneManager::GetActiveScene()) {
            targetAim = Engine::Input::ResolveAimDirectionXZ(
                activeScene->GetActiveCamera(), posXZ, aimFallback);
        }

        if (activeMode == Engine::InputDeviceMode::KeyboardOnly && deltaTime > 0.0f) {
            const float alpha = 1.0f - std::exp(-18.0f * deltaTime);
            m_AimDirectionXZ = Sandbox::CombatMath::SafeNormalizeXZ(
                glm::mix(m_AimDirectionXZ, targetAim, alpha), targetAim);
        } else {
            m_AimDirectionXZ = targetAim;
        }
    }

    m_AimDirectionXZ = Sandbox::CombatMath::SafeNormalizeXZ(m_AimDirectionXZ, m_LastFacingXZ);

    if (!facingLocked) {
        if (auto* sr = go->GetComponent<Engine::SpriteRenderer>()) {
            if (m_AimDirectionXZ.x < -0.08f) {
                sr->SetFlipX(true);
            } else if (m_AimDirectionXZ.x > 0.08f) {
                sr->SetFlipX(false);
            }
        }
    }

    size_t childCount = 0;
    for (Engine::Transform* c = transform->GetFirstChild(); c != nullptr; c = c->GetNextSibling()) {
        ++childCount;
    }
    if (!m_SocketsResolved || childCount != m_CachedChildCount) {
        m_TorchSocket = FindChildByName(transform, "TorchSocket");
        m_WeaponSocket = FindChildByName(transform, "WeaponSocket");
        m_CachedChildCount = childCount;
        m_SocketsResolved = true;
        ENGINE_DEBUG("PlayerController: Resolved child sockets (children={}, torch={}, weapon={})",
            childCount, m_TorchSocket != nullptr, m_WeaponSocket != nullptr);
    }

    const float aimYawDeg = glm::degrees(std::atan2(m_AimDirectionXZ.x, m_AimDirectionXZ.y));
    if (m_TorchSocket) {
        m_TorchSocket->position = {
            m_AimDirectionXZ.x * torchSocketDistance,
            torchSocketHeight,
            m_AimDirectionXZ.y * torchSocketDistance
        };
        m_TorchSocket->rotation.y = aimYawDeg;
        m_TorchSocket->SetDirty();
    }
    if (m_WeaponSocket) {
        m_WeaponSocket->position = {
            m_AimDirectionXZ.x * weaponSocketDistance,
            weaponSocketHeight,
            m_AimDirectionXZ.y * weaponSocketDistance
        };
        m_WeaponSocket->rotation.y = aimYawDeg;
        m_WeaponSocket->SetDirty();
    }
}

} // namespace Sandbox
