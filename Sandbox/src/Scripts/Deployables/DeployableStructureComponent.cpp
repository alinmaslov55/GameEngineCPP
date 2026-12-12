#include "Scripts/Deployables/DeployableStructureComponent.h"

#include "Scripts/Deployables/BarricadeBehavior.h"
#include "Scripts/Deployables/DeployableRegistry.h"
#include "Scripts/Deployables/FlarePegBehavior.h"
#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Deployables/TarSiphonBehavior.h"
#include "Scripts/Deployables/ThumperBehavior.h"

#include <Engine/Core/Assets/ResourceManager.h>
#include <Engine/Physics/Collision2DInfo.h>
#include <Engine/Renderer/SpriteRenderer.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Utils/Logger.h>

#include <cmath>

namespace Sandbox {

void DeployableStructureComponent::SetKind(Engine::RadialWheelItem kind) {
    ENGINE_TRACE_FUNC();
    if (m_Kind == kind && m_Behavior) {
        return;
    }
    m_Kind = kind;
    switch (kind) {
        case Engine::RadialWheelItem::SplinterBarricade:
            m_Behavior = std::make_unique<Sandbox::BarricadeBehavior>();
            break;
        case Engine::RadialWheelItem::FlarePeg:
            m_Behavior = std::make_unique<Sandbox::FlarePegBehavior>();
            break;
        case Engine::RadialWheelItem::Thumper:
            m_Behavior = std::make_unique<Sandbox::ThumperBehavior>();
            break;
        case Engine::RadialWheelItem::TarSiphon:
            m_Behavior = std::make_unique<Sandbox::TarSiphonBehavior>();
            break;
        default:
            ENGINE_WARN("DeployableStructureComponent::SetKind unsupported kind {}", static_cast<int>(kind));
            m_Behavior.reset();
            break;
    }
    ENGINE_DEBUG("DeployableStructureComponent set kind={} on '{}'",
                 static_cast<int>(kind), GetGameObject() ? GetGameObject()->GetName() : "<unattached>");
    ConfigureIfAttached();
}

Engine::RadialWheelItem DeployableStructureComponent::GetKind() const noexcept {
    return m_Kind;
}

void DeployableStructureComponent::Awake() {
    ENGINE_TRACE_FUNC();
    if (!m_Behavior && m_Kind != Engine::RadialWheelItem::None) {
        SetKind(m_Kind);
        return;
    }
    ConfigureIfAttached();
}

void DeployableStructureComponent::Start() {
    ENGINE_TRACE_FUNC();
    if (auto* go = GetGameObject(); go && m_Behavior) {
        m_Behavior->OnStart(*go);
    } else {
        ENGINE_WARN("DeployableStructureComponent::Start missing GameObject or behavior (kind={})",
                    static_cast<int>(m_Kind));
    }
}

void DeployableStructureComponent::Update(float deltaTime) {
    if (!std::isfinite(deltaTime)) {
        ENGINE_WARN("DeployableStructureComponent::Update received non-finite deltaTime");
        return;
    }
    if (deltaTime <= 0.0f) {
        return;
    }
    if (auto* go = GetGameObject(); go && m_Behavior) {
        m_Behavior->OnUpdate(*go, deltaTime);
    }
}

void DeployableStructureComponent::OnTriggerEnter2D(Engine::GameObject* other) {
    if (auto* go = GetGameObject(); go && m_Behavior) {
        m_Behavior->OnTriggerEnter2D(*go, other);
    }
}

void DeployableStructureComponent::OnCollisionEnter2D(const Engine::Collision2DInfo& info) {
    if (auto* go = GetGameObject(); go && m_Behavior) {
        m_Behavior->OnCollisionEnter2D(*go, info);
    }
}

void DeployableStructureComponent::ConfigureIfAttached() {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    if (!go || !m_Behavior || m_ConfiguredKind == m_Kind) {
        if (!go && m_Behavior) {
            ENGINE_DEBUG("DeployableStructureComponent::ConfigureIfAttached deferred (not yet attached)");
        }
        return;
    }
    m_ConfiguredKind = m_Kind;

    if (const auto* desc = Sandbox::DeployableRegistry::Find(m_Kind); desc && desc->TexturePath) {
        if (auto* sr = go->GetComponent<Engine::SpriteRenderer>()) {
            if (auto tex = Engine::ResourceManager::Load<Engine::Texture>(desc->TexturePath)) {
                sr->SetTexture(tex);
                sr->SetAlphaCutoff(0.18f);
            } else {
                ENGINE_WARN("DeployableStructureComponent failed to load texture '{}'", desc->TexturePath);
            }
        }
    }

    auto* health = go->GetComponent<HealthComponent>();
    if (!health) {
        health = go->AddComponent<HealthComponent>();
    }
    health->ResetHealth(Sandbox::DeployableRegistry::ResolveMaxHealth(m_Kind));
    health->DestroyOnDeath = true;

    m_Behavior->OnConfigure(*go, *health);
    ENGINE_INFO("Configured deployable '{}' (kind={}, MaxHP={:.1f})",
                go->GetName(), static_cast<int>(m_Kind), health->MaxHP);
}

} // namespace Sandbox
