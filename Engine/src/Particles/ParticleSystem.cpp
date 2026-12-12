#include "Engine/Particles/ParticleSystem.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Utils/Logger.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <glm/gtc/constants.hpp>
#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif
#include <glm/gtx/compatibility.hpp>

namespace Engine {

namespace {

// Fast 32-bit Xorshift PRNG (lock-free, zero syscalls)
inline uint32_t FastRandomUint(uint32_t& state) noexcept {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

// Returns float in [-1.0, 1.0]
inline float FastRandomFloat(uint32_t& state) noexcept {
    return static_cast<float>(FastRandomUint(state)) * (1.0f / 4294967296.0f) * 2.0f - 1.0f;
}

} // namespace

ParticleSystem::ParticleSystem(uint32_t maxParticles)
    : m_PoolIndex(0) {
    ENGINE_CORE_TRACE_FUNC();
    static std::atomic<uint32_t> s_RngSalt{ 0x1337c0de };
    m_RngState = s_RngSalt.fetch_add(0x9e3779b9u, std::memory_order_relaxed) ^ static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this));
    if (m_RngState == 0u) {
        m_RngState = 0x853c49e6u;
    }
    m_ParticlePool.resize(maxParticles);
    if (maxParticles == 0u) {
        ENGINE_CORE_WARN("ParticleSystem created with pool size 0; emitted particles will be dropped");
    } else {
        ENGINE_CORE_DEBUG("ParticleSystem created with pool size of {} particles", maxParticles);
    }
}

void ParticleSystem::Emit(const ParticleProps& particleProps) {
    if (m_ParticlePool.empty()) {
        ENGINE_CORE_WARN("ParticleSystem::Emit called on an empty particle pool");
        return;
    }
    if (!std::isfinite(particleProps.position.x) ||
        !std::isfinite(particleProps.position.y) ||
        !std::isfinite(particleProps.position.z)) {
        ENGINE_CORE_WARN("ParticleSystem::Emit ignored non-finite position ({}, {}, {})",
                         particleProps.position.x, particleProps.position.y, particleProps.position.z);
        return;
    }

    uint32_t targetIndex = 0;
    if (m_ActiveParticleCount < m_ParticlePool.size()) {
        targetIndex = m_ActiveParticleCount++;
    } else {
        // Pool saturated, advance ring index across full capacity
        targetIndex = m_PoolIndex;
        m_PoolIndex = (m_PoolIndex + 1) % static_cast<uint32_t>(m_ParticlePool.size());
    }

    auto sanitize = [](float v, float fallback = 0.0f) noexcept {
        return std::isfinite(v) ? v : fallback;
    };

    Particle& particle = m_ParticlePool[targetIndex];
    particle.active = true;
    particle.position = particleProps.position;
    particle.rotation = particleProps.randomRotation
        ? (FastRandomFloat(m_RngState) * 2.0f * glm::pi<float>())
        : sanitize(particleProps.rotation);

    // Add randomness to velocity
    particle.velocity = glm::vec3(
        sanitize(particleProps.velocity.x),
        sanitize(particleProps.velocity.y),
        sanitize(particleProps.velocity.z)
    );
    particle.velocity.x += sanitize(particleProps.velocityVariation.x) * FastRandomFloat(m_RngState);
    particle.velocity.y += sanitize(particleProps.velocityVariation.y) * FastRandomFloat(m_RngState);
    particle.velocity.z += sanitize(particleProps.velocityVariation.z) * FastRandomFloat(m_RngState);

    particle.colorBegin = particleProps.colorBegin;
    particle.colorEnd = particleProps.colorEnd;

    const float safeSizeBegin = sanitize(particleProps.sizeBegin, 0.1f);
    const float safeSizeVar = sanitize(particleProps.sizeVariation, 0.0f);
    const float safeSizeEnd = sanitize(particleProps.sizeEnd, 0.0f);
    const float safeLifeTime = sanitize(particleProps.lifeTime, 0.05f);

    particle.sizeBegin = std::max(0.01f, safeSizeBegin + safeSizeVar * FastRandomFloat(m_RngState));
    particle.sizeEnd = std::max(0.0f, safeSizeEnd);

    particle.lifeTime = std::max(0.05f, safeLifeTime);
    particle.lifeRemaining = particle.lifeTime;

    if (Flipbook.Enabled && Flipbook.RandomStartFrame) {
        const uint32_t maxGridFrames = std::max(1u, Flipbook.Columns) * std::max(1u, Flipbook.Rows);
        const uint32_t totalFrames = std::clamp(Flipbook.TotalFrames, 1u, maxGridFrames);
        particle.flipbookStartFrame = FastRandomUint(m_RngState) % totalFrames;
    } else {
        particle.flipbookStartFrame = 0u;
    }

    ExpandBoundsForParticle(particle);
}

void ParticleSystem::EmitBurst(const ParticleProps& props, uint32_t count) {
    if (count == 0) {
        return;
    }
    if (m_ParticlePool.empty()) {
        ENGINE_CORE_WARN("ParticleSystem::EmitBurst called on an empty particle pool");
        return;
    }
    if (!std::isfinite(props.position.x) ||
        !std::isfinite(props.position.y) ||
        !std::isfinite(props.position.z)) {
        ENGINE_CORE_WARN("ParticleSystem::EmitBurst({}) ignored non-finite position ({}, {}, {})",
                         count, props.position.x, props.position.y, props.position.z);
        return;
    }
    for (uint32_t i = 0; i < count; ++i) {
        Emit(props);
    }
}

void ParticleSystem::Update(float deltaTime) {
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f) {
        ENGINE_CORE_WARN("ParticleSystem::Update ignored invalid deltaTime={}", deltaTime);
        return;
    }
    if (deltaTime == 0.0f) {
        return;
    }

    if (AutoEmit && !std::isfinite(EmitRate)) {
        ENGINE_CORE_WARN("ParticleSystem::Update: Non-finite EmitRate ({})", EmitRate);
    } else if (AutoEmit && EmitRate > 0.0f) {
        m_EmitAccumulator = std::min(m_EmitAccumulator + deltaTime * EmitRate, 32.0f);
        glm::vec3 basePos{ 0.0f };
        if (auto* owner = GetGameObject()) {
            if (auto* transform = owner->GetTransform()) {
                basePos = transform->GetWorldPosition();
            }
        }
        while (m_EmitAccumulator >= 1.0f) {
            ParticleProps props = TemplateProps;
            props.position = basePos + SpawnOffset + glm::vec3(
                0.12f * FastRandomFloat(m_RngState),
                0.06f * FastRandomFloat(m_RngState),
                0.12f * FastRandomFloat(m_RngState)
            );
            Emit(props);
            m_EmitAccumulator -= 1.0f;
        }
    }

    const float dragDamping = (LinearDrag > 0.0f) ? (1.0f / (1.0f + LinearDrag * deltaTime)) : 1.0f;
    const float clampedRestitution = std::clamp(GroundBounceRestitution, 0.0f, 1.0f);
    const float groundRestThreshold = std::max(0.75f, std::abs(GravityY) * deltaTime * 1.5f);
    constexpr float kGroundFriction = 8.0f;
    const float groundFrictionDamping = 1.0f / (1.0f + kGroundFriction * deltaTime);

    // Active particles are contiguously stored in [0 .. m_ActiveParticleCount - 1]
    for (uint32_t i = 0; i < m_ActiveParticleCount; ) {
        Particle& particle = m_ParticlePool[i];
        particle.lifeRemaining -= deltaTime;

        if (particle.lifeRemaining <= 0.0f) {
            particle.active = false;
            const uint32_t lastActiveIndex = m_ActiveParticleCount - 1;
            if (m_ActiveParticleCount > 1 && i != lastActiveIndex) {
                m_ParticlePool[i] = m_ParticlePool[lastActiveIndex];
            }
            m_ParticlePool[lastActiveIndex].active = false;
            --m_ActiveParticleCount;
            // Re-evaluate the swapped element at index i
        } else {
            if (GravityY != 0.0f) {
                particle.velocity.y += GravityY * deltaTime;
            }
            if (LinearDrag > 0.0f) {
                particle.velocity *= dragDamping;
            }
            particle.position += particle.velocity * deltaTime;

            if (CollideGroundY && particle.position.y <= GroundPlaneY) {
                particle.position.y = GroundPlaneY;
                if (particle.velocity.y < 0.0f) {
                    particle.velocity.y = -particle.velocity.y * clampedRestitution;
                    if (std::abs(particle.velocity.y) < groundRestThreshold) {
                        particle.velocity.y = 0.0f;
                    }
                    particle.velocity.x *= groundFrictionDamping;
                    particle.velocity.z *= groundFrictionDamping;
                } else if (particle.velocity.y == 0.0f) {
                    // Firmly resting on ground; apply horizontal friction decay
                    particle.velocity.x *= groundFrictionDamping;
                    particle.velocity.z *= groundFrictionDamping;
                }
            }
            ++i;
        }
    }

    RecomputeBounds();
}

void ParticleSystem::ExpandBoundsForParticle(const Particle& particle) noexcept {
    const float halfSize = std::max(particle.sizeBegin, particle.sizeEnd) * 0.5f + 0.1f;
    const glm::vec3 pMin = particle.position - glm::vec3(halfSize);
    const glm::vec3 pMax = particle.position + glm::vec3(halfSize);
    if (!m_HasValidBounds) {
        m_BoundsMin = pMin;
        m_BoundsMax = pMax;
        m_HasValidBounds = true;
    } else {
        m_BoundsMin = glm::min(m_BoundsMin, pMin);
        m_BoundsMax = glm::max(m_BoundsMax, pMax);
    }
    m_BoundsCenter = 0.5f * (m_BoundsMin + m_BoundsMax);
    m_BoundsRadius = std::max(0.1f, glm::length(0.5f * (m_BoundsMax - m_BoundsMin)));
}

void ParticleSystem::RecomputeBounds() noexcept {
    if (m_ActiveParticleCount == 0) {
        m_HasValidBounds = false;
        m_BoundsMin = glm::vec3(0.0f);
        m_BoundsMax = glm::vec3(0.0f);
        m_BoundsCenter = glm::vec3(0.0f);
        m_BoundsRadius = 0.0f;
        return;
    }

    const Particle& first = m_ParticlePool[0];
    const float firstHalf = std::max(first.sizeBegin, first.sizeEnd) * 0.5f + 0.1f;
    glm::vec3 minP = first.position - glm::vec3(firstHalf);
    glm::vec3 maxP = first.position + glm::vec3(firstHalf);

    for (uint32_t i = 1; i < m_ActiveParticleCount; ++i) {
        const Particle& p = m_ParticlePool[i];
        const float half = std::max(p.sizeBegin, p.sizeEnd) * 0.5f + 0.1f;
        minP = glm::min(minP, p.position - glm::vec3(half));
        maxP = glm::max(maxP, p.position + glm::vec3(half));
    }

    m_BoundsMin = minP;
    m_BoundsMax = maxP;
    m_BoundsCenter = 0.5f * (minP + maxP);
    m_BoundsRadius = std::max(0.1f, glm::length(0.5f * (maxP - minP)));
    m_HasValidBounds = true;
}

void ParticleSystem::Reset() noexcept {
    ENGINE_CORE_TRACE_FUNC();
    if (m_ActiveParticleCount > 0u) {
        ENGINE_CORE_DEBUG("ParticleSystem::Reset: Clearing {} active particles", m_ActiveParticleCount);
    }
    for (uint32_t i = 0; i < m_ActiveParticleCount; ++i) {
        m_ParticlePool[i].active = false;
        m_ParticlePool[i].lifeRemaining = 0.0f;
        m_ParticlePool[i].flipbookStartFrame = 0u;
    }
    m_ActiveParticleCount = 0;
    m_PoolIndex = 0;
    m_EmitAccumulator = 0.0f;
    m_HasValidBounds = false;
    m_BoundsMin = glm::vec3(0.0f);
    m_BoundsMax = glm::vec3(0.0f);
    m_BoundsCenter = glm::vec3(0.0f);
    m_BoundsRadius = 0.0f;
}

void ParticleSystem::OnPoolAcquire() {
    ENGINE_CORE_TRACE_FUNC();
    Reset();
}

void ParticleSystem::OnPoolRelease() {
    ENGINE_CORE_TRACE_FUNC();
    Reset();
}

void ParticleSystem::SetRandomSeed(uint32_t seed) noexcept {
    m_RngState = (seed == 0u ? 0x853c49e6u : seed);
}

const std::vector<ParticleSystem::Particle>& ParticleSystem::GetParticles() const noexcept {
    return m_ParticlePool;
}

uint32_t ParticleSystem::GetActiveParticleCount() const noexcept {
    return m_ActiveParticleCount;
}

bool ParticleSystem::HasValidBounds() const noexcept {
    return m_HasValidBounds;
}

const glm::vec3& ParticleSystem::GetBoundsMin() const noexcept {
    return m_BoundsMin;
}

const glm::vec3& ParticleSystem::GetBoundsMax() const noexcept {
    return m_BoundsMax;
}

const glm::vec3& ParticleSystem::GetBoundsCenter() const noexcept {
    return m_BoundsCenter;
}

float ParticleSystem::GetBoundsRadius() const noexcept {
    return m_BoundsRadius;
}

uint32_t ParticleSystem::ComputeFlipbookFrameIndex(
    const Particle& particle,
    const FlipbookConfig& flipbook) noexcept {
    if (!flipbook.Enabled) {
        return 0u;
    }

    const uint32_t cols = std::max(1u, flipbook.Columns);
    const uint32_t rows = std::max(1u, flipbook.Rows);
    const uint32_t maxGridFrames = cols * rows;
    const uint32_t totalFrames = std::clamp(flipbook.TotalFrames, 1u, maxGridFrames);

    if (totalFrames <= 1u) {
        return 0u;
    }

    const float lifeTime = std::max(particle.lifeTime, 1e-5f);
    const float ageNorm = std::clamp(1.0f - (particle.lifeRemaining / lifeTime), 0.0f, 1.0f);
    const float cycles = std::max(0.0f, flipbook.CyclesOverLifetime);
    const float rawFrame = ageNorm * static_cast<float>(totalFrames) * cycles;
    const uint32_t frameOffset = static_cast<uint32_t>(std::floor(rawFrame));

    if (cycles <= 1.0f) {
        const uint32_t clampedOffset = std::min(frameOffset, totalFrames - 1u);
        return (particle.flipbookStartFrame + clampedOffset) % totalFrames;
    }

    return (particle.flipbookStartFrame + frameOffset) % totalFrames;
}

void ParticleSystem::ComputeFlipbookUVs(
    uint32_t frameIndex,
    const FlipbookConfig& flipbook,
    std::span<glm::vec2, 4> outUVs) noexcept {
    if (!flipbook.Enabled) {
        outUVs[0] = { 0.0f, 0.0f };
        outUVs[1] = { 1.0f, 0.0f };
        outUVs[2] = { 1.0f, 1.0f };
        outUVs[3] = { 0.0f, 1.0f };
        return;
    }

    const uint32_t cols = std::max(1u, flipbook.Columns);
    const uint32_t rows = std::max(1u, flipbook.Rows);
    const uint32_t maxGridFrames = cols * rows;
    const uint32_t totalFrames = std::clamp(flipbook.TotalFrames, 1u, maxGridFrames);
    const uint32_t clampedFrame = std::min(frameIndex, totalFrames - 1u);

    const uint32_t col = clampedFrame % cols;
    const uint32_t rowFromTop = clampedFrame / cols;

    const float invCols = 1.0f / static_cast<float>(cols);
    const float invRows = 1.0f / static_cast<float>(rows);

    const float uMin = static_cast<float>(col) * invCols;
    const float uMax = static_cast<float>(col + 1u) * invCols;
    // OpenGL images are vertically flipped on load (row 0 = top of texture -> v = 1.0)
    const float vMax = 1.0f - static_cast<float>(rowFromTop) * invRows;
    const float vMin = 1.0f - static_cast<float>(rowFromTop + 1u) * invRows;

    outUVs[0] = { uMin, vMin };
    outUVs[1] = { uMax, vMin };
    outUVs[2] = { uMax, vMax };
    outUVs[3] = { uMin, vMax };
}

} // namespace Engine
