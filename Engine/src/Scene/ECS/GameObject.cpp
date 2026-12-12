#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/EntityPoolManager.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/PointLightComponent.h"
#include "Engine/Terrain/Streaming/TerrainChunkManager.h"
#include "Engine/Terrain/TerrainComponent.h"
#include "Engine/Terrain/Tilemap/Tilemap.h"
#include "Engine/Physics/Components/PhysicsComponents.h"
#include "Engine/Physics/PhysicsWorld2D.h"
#include "Engine/Physics/Collision2DInfo.h"
#include "Engine/Utils/Logger.h"

#include <algorithm>
#include <array>

namespace Engine {

GameObject::GameObject(std::string_view name)
    : Object(name) {
    ENGINE_CORE_DEBUG("GameObject '{}' created (UUID: {})", GetName(), GetUUID());
    InitInlineTransform();
}

GameObject::GameObject(uint64_t uuid, std::string_view name)
    : Object(uuid, name) {
    ENGINE_CORE_DEBUG("GameObject '{}' created with UUID: {}", GetName(), GetUUID());
    InitInlineTransform();
}

void GameObject::InitInlineTransform() noexcept {
    const uint16_t typeID = Detail::GetComponentTypeID<Transform>();
    m_Transform.m_GameObject = this;
    m_Transform.m_TypeID = typeID;
    m_ComponentMask |= ComponentMask256::FromBit(typeID);
}

Transform* GameObject::GetTransform() noexcept {
    return &m_Transform;
}

const Transform* GameObject::GetTransform() const noexcept {
    return &m_Transform;
}

Scene* GameObject::GetScene() const noexcept {
    return m_Scene;
}

bool GameObject::HasFixedUpdate() const noexcept {
    return m_FixedUpdateComponentCount > 0;
}

ComponentMask256 GameObject::GetComponentMask() const noexcept {
    return m_ComponentMask;
}

EntityTag GameObject::GetTag() const noexcept {
    return m_Tag;
}

bool GameObject::HasTag(EntityTag tag) const noexcept {
    return m_Tag == tag;
}

void GameObject::SetLayer(uint32_t layerMask) noexcept {
    m_LayerMask = layerMask;
}

uint32_t GameObject::GetLayer() const noexcept {
    return m_LayerMask;
}

bool GameObject::IsInLayer(uint32_t layerMask) const noexcept {
    return (m_LayerMask & layerMask) != 0;
}

void GameObject::SetActive(bool active) noexcept {
    if (m_Active == active) return;
    const bool wasActiveInHier = m_ActiveInHierarchy;
    m_Active = active;
    const bool isActiveInHier = ComputeActiveInHierarchy();
    ENGINE_CORE_TRACE("GameObject '{}' (UUID={}): SetActive({}) (activeInHierarchy={} -> {})",
                      GetName(), GetUUID(), active, wasActiveInHier, isActiveInHier);
    if (wasActiveInHier != isActiveInHier) {
        NotifyHierarchyActiveChanged();
    }
}

bool GameObject::IsIteratingComponents() const noexcept {
    return m_ComponentIterationDepth > 0;
}

GameObject::ScopedComponentIterationGuard::ScopedComponentIterationGuard(GameObject& go) noexcept
    : m_Go(go) {
    ++m_Go.m_ComponentIterationDepth;
}

GameObject::ScopedComponentIterationGuard::~ScopedComponentIterationGuard() {
    if (m_Go.m_ComponentIterationDepth > 0) {
        --m_Go.m_ComponentIterationDepth;
        if (m_Go.m_ComponentIterationDepth == 0 && m_Go.m_PendingRemovalCount > 0) {
            m_Go.FlushPendingComponentRemovals();
        }
    }
}

void GameObject::NotifyHierarchyActiveChanged() noexcept {
    const bool activeInHier = ComputeActiveInHierarchy();
    m_ActiveInHierarchy = activeInHier;
    {
        ScopedComponentIterationGuard guard(*this);
        for (size_t i = 0; i < m_Components.size(); ++i) {
            auto* comp = m_Components[i].get();
            if (!comp || comp->IsPendingRemoval()) continue;
            if (comp->IsEnabled()) {
                if (activeInHier) {
                    comp->OnEnable();
                } else {
                    comp->OnDisable();
                }
            }
        }
    }
    NotifyStaticSpatialColliderStateChanged(true);
    SyncSceneHierarchyCaches();
    SyncAllComponentPhaseRegistrations();
    if (Transform* firstChild = m_Transform.GetFirstChild()) {
        std::array<Transform*, 16> stackChildren{};
        size_t count = 0;
        for (Transform* c = firstChild; c != nullptr; c = c->GetNextSibling()) {
            if (count < stackChildren.size()) {
                stackChildren[count++] = c;
            } else {
                break;
            }
        }
        if (count < stackChildren.size() || !stackChildren[15]->GetNextSibling()) {
            for (size_t i = 0; i < count; ++i) {
                if (stackChildren[i]) {
                    if (auto* childGo = stackChildren[i]->GetGameObject()) {
                        if (childGo->IsActive() && !childGo->IsPendingDestroy()) {
                            childGo->NotifyHierarchyActiveChanged();
                        }
                    }
                }
            }
        } else {
            const auto childrenCopy = m_Transform.GetChildren();
            for (auto* child : childrenCopy) {
                if (child) {
                    if (auto* childGo = child->GetGameObject()) {
                        if (childGo->IsActive() && !childGo->IsPendingDestroy()) {
                            childGo->NotifyHierarchyActiveChanged();
                        }
                    }
                }
            }
        }
    }
}

bool GameObject::IsActive() const noexcept {
    return m_Active;
}

void GameObject::SetPoolId(uint32_t poolId) noexcept {
    m_PoolId = poolId;
}

uint32_t GameObject::GetPoolId() const noexcept {
    return m_PoolId;
}

bool GameObject::IsPooled() const noexcept {
    return m_PoolId != kInvalidPoolId;
}

bool GameObject::IsInFreeList() const noexcept {
    return m_InFreeList;
}

void GameObject::SetInFreeList(bool inFreeList) noexcept {
    m_InFreeList = inFreeList;
}

bool GameObject::IsActiveInHierarchy() const noexcept {
    return m_ActiveInHierarchy;
}

bool GameObject::ComputeActiveInHierarchy() const noexcept {
    if (!m_Active || IsPendingDestroy()) {
        return false;
    }
    if (m_Transform.GetParent()) {
        if (const auto* parentGo = m_Transform.GetParent()->GetGameObject()) {
            return parentGo->ComputeActiveInHierarchy();
        }
    }
    return true;
}

EntityLifecycle GameObject::GetLifecycleState() const noexcept {
    return m_LifecycleState;
}

bool GameObject::IsPendingSpawn() const noexcept {
    return m_LifecycleState == EntityLifecycle::PendingSpawn;
}

bool GameObject::IsAlive() const noexcept {
    return m_LifecycleState == EntityLifecycle::Alive;
}

bool GameObject::IsPendingDestroy() const noexcept {
    return m_LifecycleState == EntityLifecycle::PendingDestroy || m_LifecycleState == EntityLifecycle::Destroyed;
}

bool GameObject::IsDestroyed() const noexcept {
    return m_LifecycleState == EntityLifecycle::Destroyed;
}

void GameObject::ProcessPendingStarts() {
    if (!IsActiveInHierarchy()) return;
    ScopedComponentIterationGuard guard(*this);
    for (size_t i = 0; i < m_Components.size(); ++i) {
        if (!IsActiveInHierarchy()) break;
        auto* component = m_Components[i].get();
        if (!component || !component->IsEnabled() || component->IsPendingRemoval()) continue;
        if (!component->HasStarted()) {
            component->SetStarted(true);
            if (component->HasOverriddenStart()) {
                component->Start();
                SyncComponentPhaseRegistration(component);
            }
        }
    }
}

void GameObject::Update(float deltaTime) {
    if (!IsActiveInHierarchy()) return;
    ScopedComponentIterationGuard guard(*this);
    for (size_t i = 0; i < m_Components.size(); ++i) {
        if (!IsActiveInHierarchy()) break;
        auto* component = m_Components[i].get();
        if (!component || !component->IsEnabled() || component->IsPendingRemoval()) continue;
        if (!component->HasStarted()) {
            component->SetStarted(true);
            if (component->HasOverriddenStart()) {
                component->Start();
                SyncComponentPhaseRegistration(component);
            }
        }
        if (!IsActiveInHierarchy()) break;
        if (component->IsEnabled() && !component->IsPendingRemoval() && component->HasOverriddenUpdate()) {
            component->Update(deltaTime);
        }
    }
}

void GameObject::FixedUpdate(float fixedDeltaTime) {
    if (!IsActiveInHierarchy()) return;
    ScopedComponentIterationGuard guard(*this);
    for (size_t i = 0; i < m_Components.size(); ++i) {
        if (!IsActiveInHierarchy()) break;
        auto* component = m_Components[i].get();
        if (!component || !component->IsEnabled() || component->IsPendingRemoval()) continue;
        if (!component->HasStarted()) {
            component->SetStarted(true);
            if (component->HasOverriddenStart()) {
                component->Start();
                SyncComponentPhaseRegistration(component);
            }
        }
        if (!IsActiveInHierarchy()) break;
        if (component->IsEnabled() && !component->IsPendingRemoval() && component->HasOverriddenFixedUpdate()) {
            component->FixedUpdate(fixedDeltaTime);
        }
    }
}

void GameObject::LateUpdate(float deltaTime) {
    if (!IsActiveInHierarchy()) return;
    ScopedComponentIterationGuard guard(*this);
    for (size_t i = 0; i < m_Components.size(); ++i) {
        if (!IsActiveInHierarchy()) break;
        auto* component = m_Components[i].get();
        if (!component || !component->IsEnabled() || component->IsPendingRemoval() || !component->HasOverriddenLateUpdate()) continue;
        component->LateUpdate(deltaTime);
    }
}

bool GameObject::IsPhysicsDirtyQueued() const noexcept {
    return m_PhysicsDirtyQueued;
}

void GameObject::SetPhysicsDirtyQueued(bool queued) noexcept {
    m_PhysicsDirtyQueued = queued;
}

uint32_t GameObject::GetComponentRevision() const noexcept {
    return m_ComponentRevision;
}

bool GameObject::RemoveComponent(Component* instance) {
    ENGINE_CORE_TRACE_FUNC();
    if (!instance) {
        ENGINE_CORE_WARN("GameObject '{}': RemoveComponent called with null component", GetName());
        return false;
    }
    if (instance == &m_Transform) {
        ENGINE_CORE_WARN("GameObject '{}': Cannot remove inline Transform component", GetName());
        return false;
    }
    if (instance->IsPendingRemoval()) {
        return false;
    }

    auto foundIt = std::find_if(m_Components.begin(), m_Components.end(),
        [instance](const std::unique_ptr<Component>& ptr) { return ptr.get() == instance; });
    if (foundIt == m_Components.end()) {
        ENGINE_CORE_WARN("GameObject '{}': RemoveComponent failed, component not owned by entity", GetName());
        return false;
    }

    Component* comp = foundIt->get();
    ScopedComponentIterationGuard guard(*this);

    const uint16_t removedExactID = comp->GetTypeID();
    const uint16_t removedBaseID = comp->GetBaseTypeID();
    const bool hasOverriddenFixedUpdate = comp->HasOverriddenFixedUpdate();

    comp->m_Flags |= Component::kFlagPendingRemoval;
    ++m_PendingRemovalCount;
    ++m_ComponentRevision;
    const bool wasEnabledAndActive = comp->IsEnabled() && IsActiveInHierarchy();
    comp->m_Flags &= static_cast<uint8_t>(~Component::kFlagEnabled);
    UnregisterComponentPhases(comp);

    if (wasEnabledAndActive) {
        comp->OnDisable();
    }

    bool hasMoreOfExact = false;
    bool hasMoreOfBase = false;
    for (const auto& other : m_Components) {
        Component* otherPtr = other.get();
        if (!otherPtr || otherPtr == comp || otherPtr == &m_Transform || otherPtr->IsPendingRemoval()) continue;
        if (otherPtr->GetTypeID() == removedExactID) {
            hasMoreOfExact = true;
        }
        if (removedBaseID != Component::kInvalidTypeID &&
            (otherPtr->GetTypeID() == removedBaseID || otherPtr->GetBaseTypeID() == removedBaseID)) {
            hasMoreOfBase = true;
        }
    }

    if (!hasMoreOfExact && removedExactID != Component::kInvalidTypeID) {
        m_ComponentMask &= ~ComponentMask256::FromBit(removedExactID);
    }
    if (!hasMoreOfBase && removedBaseID != Component::kInvalidTypeID) {
        m_ComponentMask &= ~ComponentMask256::FromBit(removedBaseID);
    }

    const uint16_t rigidbodyID = Detail::GetComponentTypeID<Rigidbody2D>();
    const uint16_t tilemapID = Detail::GetComponentTypeID<Tilemap>();
    const uint16_t colliderBaseID = Detail::GetComponentTypeID<Collider2D>();
    const bool isTilemap = (removedExactID == tilemapID);
    const bool isRigidbody = (removedExactID == rigidbodyID);
    const bool isCollider = (removedExactID == colliderBaseID) || (removedBaseID == colliderBaseID);
    if (isRigidbody || isTilemap || isCollider) {
        NotifyPhysicsComponentRemoved(isTilemap, isRigidbody, comp);
    }

    if (hasOverriddenFixedUpdate) {
        if (m_FixedUpdateComponentCount > 0) {
            --m_FixedUpdateComponentCount;
            if (m_FixedUpdateComponentCount == 0) {
                UnregisterFixedUpdate();
            }
        }
    }

    if (removedExactID == Detail::GetComponentTypeID<TerrainChunkManager>() ||
        removedExactID == Detail::GetComponentTypeID<TerrainComponent>()) {
        InvalidateSceneTerrainCache();
    }

    const uint16_t pointLightID = Detail::GetComponentTypeID<PointLightComponent>();
    if (removedExactID == pointLightID) {
        bool hasMorePointLights = false;
        for (const auto& other : m_Components) {
            const Component* otherPtr = other.get();
            if (otherPtr && otherPtr != comp && otherPtr != &m_Transform &&
                !otherPtr->IsPendingRemoval() && otherPtr->GetTypeID() == pointLightID) {
                hasMorePointLights = true;
                break;
            }
        }
        if (!hasMorePointLights) {
            UnregisterPointLight();
        }
    }

    ENGINE_CORE_DEBUG("GameObject '{}': Removed component instance", GetName());
    return true;
}

bool GameObject::HasDynamicRigidbody() const noexcept {
    const auto* rb = GetComponent<Rigidbody2D>();
    return rb && rb->Type == Rigidbody2D::BodyType::Dynamic;
}

bool GameObject::HasStaticSpatialCollider() const noexcept {
    if (HasComponent<Tilemap>()) {
        return true;
    }
    if (!HasComponent<Collider2D>()) {
        return false;
    }
    return !HasDynamicRigidbody();
}

void GameObject::NotifyStaticSpatialColliderStateChanged(bool forceOnDeactivate) const noexcept {
    if (m_Scene && IsAlive() && (forceOnDeactivate || IsActiveInHierarchy()) && HasStaticSpatialCollider()) {
        m_Scene->InvalidateSpatialGrid();
    }
}

void GameObject::SetPoolKey(std::string_view key) {
    if (key.empty()) {
        m_PoolId = kInvalidPoolId;
        return;
    }
    if (m_Scene) {
        m_PoolId = m_Scene->GetPoolManager().GetOrCreateHandle(key);
        ENGINE_CORE_DEBUG("GameObject '{}' (UUID={}): SetPoolKey('{}') -> poolId={}",
                          GetName(), GetUUID(), key, m_PoolId);
    } else {
        ENGINE_CORE_WARN("GameObject '{}' (UUID={}): SetPoolKey('{}') ignored without an active Scene",
                         GetName(), GetUUID(), key);
    }
}

std::string_view GameObject::GetPoolKey() const noexcept {
    if (m_Scene && m_PoolId != kInvalidPoolId) {
        return m_Scene->GetPoolManager().GetPoolKey(m_PoolId);
    }
    return {};
}

void GameObject::NotifyPhysicsComponentAdded() {
    if (!m_Scene) {
        return;
    }
    m_Scene->AssertMainThreadAffinity("GameObject::NotifyPhysicsComponentAdded");
    ENGINE_CORE_TRACE("GameObject '{}' (UUID {}): NotifyPhysicsComponentAdded (runtime={})",
                      GetName(), GetUUID(), m_Scene->IsRuntimeRunning());
    if (m_Scene->IsRuntimeRunning()) {
        m_Scene->RegisterRuntimeBody(this);
        m_Scene->MarkPhysicsDirty(this);
    }
    NotifyStaticSpatialColliderStateChanged();
}

void GameObject::NotifyPhysicsComponentRemoved(bool removedIsTilemap, bool removedIsRigidbody, Component* removedComp) {
    if (!m_Scene) {
        return;
    }
    m_Scene->AssertMainThreadAffinity("GameObject::NotifyPhysicsComponentRemoved");
    ENGINE_CORE_TRACE("GameObject '{}' (UUID {}): NotifyPhysicsComponentRemoved (tilemap={}, rb={})",
                      GetName(), GetUUID(), removedIsTilemap, removedIsRigidbody);
    if (m_Scene->IsRuntimeRunning()) {
        auto& physicsWorld = m_Scene->GetPhysicsWorld();
        if (removedComp) {
            if (removedIsRigidbody) {
                physicsWorld.UnregisterRigidbody(this, static_cast<Rigidbody2D*>(removedComp));
            } else if (removedIsTilemap) {
                auto* tilemap = static_cast<Tilemap*>(removedComp);
                physicsWorld.UnregisterTilemap(tilemap->RuntimeBody);
                tilemap->RuntimeBody.Reset();
            } else {
                physicsWorld.UnregisterCollider(this, static_cast<Collider2D*>(removedComp));
            }
        }

        if (HasComponent<Rigidbody2D>() || HasComponent<Collider2D>() || HasComponent<Tilemap>()) {
            m_Scene->MarkPhysicsDirty(this);
        } else {
            m_Scene->UnregisterRuntimeBody(this);
        }
    }
    if (IsAlive()) {
        const bool affectsStaticGrid = removedIsTilemap ||
            (removedIsRigidbody ? (HasComponent<Collider2D>() && !HasDynamicRigidbody())
                                : !HasDynamicRigidbody());
        if (affectsStaticGrid) {
            m_Scene->InvalidateSpatialGrid();
        }
    }
}

void GameObject::FlushPendingComponentRemovals() {
    if (m_ComponentIterationDepth > 0 || m_PendingRemovalCount == 0) return;

    size_t totalRemoved = 0;
    while (m_PendingRemovalCount > 0) {
        std::vector<std::unique_ptr<Component>> batchToDestroy;
        batchToDestroy.reserve(m_PendingRemovalCount);
        for (auto& ptr : m_Components) {
            if (ptr && ptr->IsPendingRemoval()) {
                batchToDestroy.push_back(std::move(ptr));
            }
        }
        std::erase_if(m_Components, [](const std::unique_ptr<Component>& p) noexcept { return !p; });
        m_PendingRemovalCount = 0;

        if (batchToDestroy.empty()) {
            break;
        }

        totalRemoved += batchToDestroy.size();
        ++m_ComponentIterationDepth;
        for (auto& comp : batchToDestroy) {
            if (comp) {
                comp->OnDestroy();
            }
        }
        --m_ComponentIterationDepth;
    }

    if (totalRemoved > 0) {
        ENGINE_CORE_DEBUG("GameObject '{}' (UUID {}): Flushed {} pending component removal(s)",
                          GetName(), GetUUID(), totalRemoved);
    }
}

void GameObject::DispatchCollisionEnter2D(const Collision2DInfo& info) {
    if (!IsActiveInHierarchy()) return;
    ScopedComponentIterationGuard guard(*this);
    for (size_t i = 0; i < m_Components.size(); ++i) {
        if (!IsActiveInHierarchy()) break;
        auto* comp = m_Components[i].get();
        if (comp && comp->IsEnabled() && !comp->IsPendingRemoval()) {
            comp->OnCollisionEnter2D(info);
        }
    }
}

void GameObject::DispatchCollisionExit2D(GameObject* other) {
    if (!IsActiveInHierarchy()) return;
    ScopedComponentIterationGuard guard(*this);
    for (size_t i = 0; i < m_Components.size(); ++i) {
        if (!IsActiveInHierarchy()) break;
        auto* comp = m_Components[i].get();
        if (comp && comp->IsEnabled() && !comp->IsPendingRemoval()) {
            comp->OnCollisionExit2D(other);
        }
    }
}

void GameObject::DispatchTriggerEnter2D(GameObject* other) {
    if (!IsActiveInHierarchy()) return;
    ScopedComponentIterationGuard guard(*this);
    for (size_t i = 0; i < m_Components.size(); ++i) {
        if (!IsActiveInHierarchy()) break;
        auto* comp = m_Components[i].get();
        if (comp && comp->IsEnabled() && !comp->IsPendingRemoval()) {
            comp->OnTriggerEnter2D(other);
        }
    }
}

void GameObject::DispatchTriggerExit2D(GameObject* other) {
    if (!IsActiveInHierarchy()) return;
    ScopedComponentIterationGuard guard(*this);
    for (size_t i = 0; i < m_Components.size(); ++i) {
        if (!IsActiveInHierarchy()) break;
        auto* comp = m_Components[i].get();
        if (comp && comp->IsEnabled() && !comp->IsPendingRemoval()) {
            comp->OnTriggerExit2D(other);
        }
    }
}

void GameObject::OnPoolAcquire() {
    ENGINE_CORE_TRACE("GameObject '{}' (UUID={}): OnPoolAcquire ({} component(s))",
                      GetName(), GetUUID(), m_Components.size());
    ScopedComponentIterationGuard guard(*this);
    for (size_t i = 0; i < m_Components.size(); ++i) {
        auto* comp = m_Components[i].get();
        if (comp && !comp->IsPendingRemoval()) {
            comp->OnPoolAcquire();
        }
    }
}

void GameObject::OnPoolRelease() {
    ENGINE_CORE_TRACE("GameObject '{}' (UUID={}): OnPoolRelease ({} component(s))",
                      GetName(), GetUUID(), m_Components.size());
    ScopedComponentIterationGuard guard(*this);
    for (size_t i = 0; i < m_Components.size(); ++i) {
        auto* comp = m_Components[i].get();
        if (comp && !comp->IsPendingRemoval()) {
            comp->OnPoolRelease();
        }
    }
}

void GameObject::SetTag(EntityTag tag) noexcept {
    if (m_Tag == tag) {
        return;
    }
    if (m_Scene) {
        m_Scene->RemoveFromTagBucket(this);
    }
    m_Tag = tag;
    if (m_Scene) {
        m_Scene->SyncTagBucket(this);
    }
    ENGINE_CORE_TRACE("GameObject '{}' (UUID={}): Tag changed to '{}'",
                      GetName(), GetUUID(), EntityTagToString(tag));
}

void GameObject::SyncSceneHierarchyCaches() noexcept {
    if (!m_Scene) {
        return;
    }
    m_Scene->SyncTagBucket(this);
    if (HasComponent<CameraComponent>()) {
        m_Scene->InvalidateCameraCache();
    }
    if (HasComponent<TerrainChunkManager>() || HasComponent<TerrainComponent>()) {
        m_Scene->InvalidateTerrainCache();
    }
}

void GameObject::SyncComponentPhaseRegistration(Component* comp) noexcept {
    if (m_Scene && comp) {
        m_Scene->SyncComponentPhases(comp);
    }
}

void GameObject::SyncAllComponentPhaseRegistrations() noexcept {
    if (!m_Scene) {
        return;
    }
    for (const auto& comp : m_Components) {
        if (comp) {
            m_Scene->SyncComponentPhases(comp.get());
        }
    }
}

void GameObject::UnregisterComponentPhases(Component* comp) noexcept {
    if (m_Scene && comp) {
        m_Scene->UnregisterComponentPhases(comp);
    }
}

void GameObject::MarkPendingDestroyHierarchyState() noexcept {
    m_ActiveInHierarchy = false;
    if (m_Scene) {
        for (const auto& comp : m_Components) {
            if (comp) {
                m_Scene->UnregisterComponentPhases(comp.get());
            }
        }
    }
}

void GameObject::SetScene(Scene* scene) noexcept {
    if (m_Scene == scene) return;
    ENGINE_CORE_TRACE("GameObject '{}' (UUID={}): Scene changed ({} -> {})",
                      GetName(), GetUUID(),
                      m_Scene ? m_Scene->GetName() : "<none>",
                      scene ? scene->GetName() : "<none>");
    const bool hasPointLight = (m_ComponentMask & Detail::GetComponentTypeMask<PointLightComponent>()) != 0;
    if (m_Scene) {
        for (const auto& comp : m_Components) {
            if (comp) {
                m_Scene->UnregisterComponentPhases(comp.get());
            }
        }
        m_Scene->RemoveFromTagBucket(this);
        if (HasFixedUpdate()) {
            m_Scene->UnregisterFixedUpdateEntity(this);
        }
        if (hasPointLight) {
            m_Scene->UnregisterPointLightEntity(this);
        }
    }
    m_Scene = scene;
    if (m_Scene) {
        m_Scene->SyncTagBucket(this);
        if (HasFixedUpdate()) {
            m_Scene->RegisterFixedUpdateEntity(this);
        }
        if (hasPointLight) {
            m_Scene->RegisterPointLightEntity(this);
        }
        SyncAllComponentPhaseRegistrations();
    }
}

void GameObject::RegisterFixedUpdate() {
    if (m_Scene) {
        m_Scene->RegisterFixedUpdateEntity(this);
    }
}

void GameObject::UnregisterFixedUpdate() {
    if (m_Scene) {
        m_Scene->UnregisterFixedUpdateEntity(this);
    }
}

void GameObject::RegisterPointLight() {
    if (m_Scene) {
        m_Scene->RegisterPointLightEntity(this);
    }
}

void GameObject::UnregisterPointLight() {
    if (m_Scene) {
        m_Scene->UnregisterPointLightEntity(this);
    }
}

void GameObject::InvalidateSceneTerrainCache() {
    if (m_Scene) {
        m_Scene->InvalidateTerrainCache();
    }
}

} // namespace Engine
