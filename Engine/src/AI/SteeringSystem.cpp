#include "Engine/AI/SteeringSystem.h"
#include "Engine/Physics/PhysicsQueries.h"
#include "Engine/Physics/Components/PhysicsComponents.h"
#include "Engine/Physics/PhysicsLayer.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Terrain/TerrainFireGrid.h"
#include "Engine/Terrain/Tilemap/Tilemap.h"
#include "Engine/Utils/Logger.h"

#include <box2d/box2d.h>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace Engine {

namespace {

// Compute static 12-slot polar unit vectors (every 30 degrees = pi / 6)
std::array<glm::vec2, SteeringSystem::SlotCount> BuildSlotDirections() noexcept {
    std::array<glm::vec2, SteeringSystem::SlotCount> dirs{};
    for (size_t i = 0; i < SteeringSystem::SlotCount; ++i) {
        const float angleRad = static_cast<float>(i) * (std::numbers::pi_v<float> / 6.0f);
        dirs[i] = glm::vec2(std::cos(angleRad), std::sin(angleRad));
    }
    ENGINE_CORE_TRACE("SteeringSystem: Built {} polar context slot directions", SteeringSystem::SlotCount);
    return dirs;
}

} // namespace

const std::array<glm::vec2, SteeringSystem::SlotCount>& SteeringSystem::GetSlotDirections() noexcept {
    static const auto s_Directions = BuildSlotDirections();
    return s_Directions;
}

glm::vec2 SteeringSystem::ComputeContextSteeringXZ(
    const Scene& scene,
    const GameObject* agent,
    const glm::vec2& targetXZ,
    std::span<const glm::vec2> neighborPositionsXZ,
    const SteeringParams& params) {
    glm::vec2 agentPosXZ{ 0.0f };
    float agentRadius = 0.35f;

    if (agent && agent->GetTransform()) {
        const glm::vec3 wp = agent->GetTransform()->GetWorldPosition();
        agentPosXZ = { wp.x, wp.z };
        if (const auto* cc = agent->GetComponent<CircleCollider2D>()) {
            const glm::vec3 scale = agent->GetTransform()->GetWorldScale();
            agentRadius = cc->Radius * std::max(std::abs(scale.x), std::abs(scale.z));
        }
    } else if (agent) {
        ENGINE_CORE_WARN("SteeringSystem::ComputeContextSteeringXZ: Agent missing Transform component; using origin fallback");
    }

    return ComputeContextSteeringXZ(scene, agentPosXZ, agentRadius, targetXZ,
                                    neighborPositionsXZ, params, agent);
}

glm::vec2 SteeringSystem::ComputeContextSteeringXZ(
    const Scene& scene,
    const glm::vec2& agentPositionXZ,
    float agentRadius,
    const glm::vec2& targetXZ,
    std::span<const glm::vec2> neighborPositionsXZ,
    const SteeringParams& params,
    const GameObject* agentEntity) {
    return EvaluateContextMap(scene, agentPositionXZ, agentRadius, targetXZ,
                              neighborPositionsXZ, params, agentEntity,
                              nullptr, nullptr, nullptr);
}

glm::vec2 SteeringSystem::EvaluateContextMap(
    const Scene& scene,
    const glm::vec2& agentPositionXZ,
    float agentRadius,
    const glm::vec2& targetXZ,
    std::span<const glm::vec2> neighborPositionsXZ,
    const SteeringParams& params,
    const GameObject* agentEntity,
    std::array<float, SlotCount>* outInterest,
    std::array<float, SlotCount>* outDanger,
    std::array<float, SlotCount>* outContext) {
    if (!std::isfinite(agentPositionXZ.x) || !std::isfinite(agentPositionXZ.y) ||
        !std::isfinite(targetXZ.x) || !std::isfinite(targetXZ.y) ||
        !std::isfinite(params.MaxSpeed) || params.MaxSpeed <= 0.0f) {
        if (!std::isfinite(agentPositionXZ.x) || !std::isfinite(agentPositionXZ.y) ||
            !std::isfinite(targetXZ.x) || !std::isfinite(targetXZ.y) ||
            !std::isfinite(params.MaxSpeed)) {
            ENGINE_CORE_WARN("SteeringSystem::EvaluateContextMap: Non-finite steering input (pos=({}, {}), target=({}, {}), maxSpeed={})",
                             agentPositionXZ.x, agentPositionXZ.y, targetXZ.x, targetXZ.y, params.MaxSpeed);
        }
        if (outInterest) outInterest->fill(0.0f);
        if (outDanger) outDanger->fill(0.0f);
        if (outContext) outContext->fill(0.0f);
        return glm::vec2(0.0f);
    }
    if (!std::isfinite(agentRadius) || agentRadius < 0.0f) {
        ENGINE_CORE_WARN("SteeringSystem::EvaluateContextMap: Invalid agentRadius ({}), falling back to 0.35", agentRadius);
        agentRadius = 0.35f;
    }

    auto sanitizeNonNeg = [](float v, float fallback = 0.0f) noexcept -> float {
        return (std::isfinite(v) && v >= 0.0f) ? v : fallback;
    };
    const float safeOrbitRadius = sanitizeNonNeg(params.TargetOrbitRadius, 0.0f);
    const float safeArrivalRadius = sanitizeNonNeg(params.ArrivalRadius, 0.0f);
    const float safeAvoidanceWeight = sanitizeNonNeg(params.AvoidanceWeight, 0.0f);
    const float safeFireAvoidanceWeight = sanitizeNonNeg(params.FireAvoidanceWeight, 0.0f);
    const float safeSeparationRadius = sanitizeNonNeg(params.SeparationRadius, 0.0f);
    const float safeSeparationWeight = sanitizeNonNeg(params.SeparationWeight, 0.0f);
    const float whiskerLen = std::isfinite(params.ObstacleWhiskerLength)
        ? std::clamp(params.ObstacleWhiskerLength, 0.1f, 50.0f)
        : 2.0f;

    const auto& dirs = GetSlotDirections();

    std::array<float, SlotCount> interest{};
    std::array<float, SlotCount> danger{};
    std::array<float, SlotCount> context{};

    const glm::vec2 toTarget = targetXZ - agentPositionXZ;
    const float distToTarget = glm::length(toTarget);

    // 1. Populate Interest Map
    if (safeOrbitRadius <= 0.0f) {
        // Direct seek towards target
        glm::vec2 desiredDir{ 0.0f };
        if (distToTarget > 1e-4f) {
            desiredDir = toTarget / distToTarget;
        }
        const float arrivalFactor = (safeArrivalRadius > 0.0f)
            ? std::clamp(distToTarget / safeArrivalRadius, 0.25f, 1.0f)
            : 1.0f;
        for (size_t i = 0; i < SlotCount; ++i) {
            interest[i] = std::max(0.0f, glm::dot(dirs[i], desiredDir)) * arrivalFactor;
        }
    } else {
        // Wisp Orbiting behavior: tangent to circle with radial correction
        const float R = safeOrbitRadius;
        glm::vec2 fromTarget = agentPositionXZ - targetXZ;
        float distFromTarget = glm::length(fromTarget);
        if (distFromTarget < 1e-4f) {
            fromTarget = glm::vec2(1.0f, 0.0f);
            distFromTarget = 1.0f;
        }
        const glm::vec2 radialUnit = fromTarget / distFromTarget;
        // Tangent vector
        const glm::vec2 tangent = params.OrbitClockwise
            ? glm::vec2(radialUnit.y, -radialUnit.x)
            : glm::vec2(-radialUnit.y, radialUnit.x);

        // Radial correction: if outside R, pull towards target; if inside R, push away
        const float radiusError = R - distFromTarget;
        const glm::vec2 radialCorrection = (radiusError >= 0.0f) ? radialUnit : -radialUnit;
        const float correctionStrength = std::clamp(std::abs(radiusError) / R, 0.0f, 2.0f);

        glm::vec2 desiredDir = tangent + radialCorrection * (correctionStrength * 1.25f);
        const float lenDesired = glm::length(desiredDir);
        if (lenDesired > 1e-4f) {
            desiredDir /= lenDesired;
        } else {
            desiredDir = tangent;
        }

        for (size_t i = 0; i < SlotCount; ++i) {
            interest[i] = std::max(0.0f, glm::dot(dirs[i], desiredDir));
        }
    }

    // 2. Populate Danger Map
    const uint64_t mask = (params.ObstacleCollisionMask != 0)
        ? params.ObstacleCollisionMask
        : (PhysicsLayer::Environment | PhysicsLayer::LowObstacle);

    const float startOffset = std::max(0.0f, agentRadius) + 0.05f;
    auto projectObstaclePoint = [&](const glm::vec2& closestPt, const glm::vec2& fallbackDir) noexcept {
        const glm::vec2 toObs = closestPt - agentPositionXZ;
        const float distSq = glm::dot(toObs, toObs);
        const float dist = std::sqrt(distSq);
        const float hitDist = std::max(0.0f, dist - startOffset);
        if (hitDist >= whiskerLen) {
            return;
        }
        const float closeness = std::clamp(1.0f - (hitDist / whiskerLen), 0.0f, 1.0f);
        const float obsDanger = closeness * safeAvoidanceWeight;
        const glm::vec2 dirToObs = (dist > 1e-4f) ? (toObs / dist) : fallbackDir;
        if (glm::dot(dirToObs, dirToObs) < 1e-6f) {
            for (size_t i = 0; i < SlotCount; ++i) {
                danger[i] += 0.5f * obsDanger;
            }
            return;
        }
        for (size_t i = 0; i < SlotCount; ++i) {
            const float dotVal = glm::dot(dirs[i], dirToObs);
            if (dotVal >= 0.88f) {
                danger[i] += obsDanger;
            } else if (dotVal >= 0.60f) {
                danger[i] += 0.5f * obsDanger;
            } else if (dotVal >= 0.48f && closeness > 0.55f) {
                danger[i] += 0.4f * obsDanger;
            }
        }
    };

    // 2a. Static colliders & obstacles (single circle overlap + analytical slot projection)
    if (safeAvoidanceWeight > 0.0f) {
        const float queryRadius = startOffset + whiskerLen;
        bool handledByBox2D = false;

        if (scene.IsRuntimeRunning()) {
            const b2WorldId worldId = b2LoadWorldId(scene.GetPhysicsWorldId());
            if (b2World_IsValid(worldId)) {
                handledByBox2D = true;
                struct SteeringOverlapCtx {
                    const GameObject* AgentEntity = nullptr;
                    b2Vec2 Origin{ 0.0f, 0.0f };
                    decltype(projectObstaclePoint)* ProjectFn = nullptr;
                };
                SteeringOverlapCtx ctx{ agentEntity, { agentPositionXZ.x, agentPositionXZ.y }, &projectObstaclePoint };

                b2Vec2 center{ agentPositionXZ.x, agentPositionXZ.y };
                const b2ShapeProxy proxy = b2MakeProxy(&center, 1, queryRadius);
                b2QueryFilter filter = b2DefaultQueryFilter();
                filter.categoryBits = PhysicsLayer::All;
                filter.maskBits = mask;

                b2World_OverlapShape(worldId, &proxy, filter, [](b2ShapeId shapeId, void* userData) -> bool {
                    if (!b2Shape_IsValid(shapeId) || b2Shape_IsSensor(shapeId)) {
                        return true;
                    }
                    const b2BodyId bodyId = b2Shape_GetBody(shapeId);
                    if (!b2Body_IsValid(bodyId)) {
                        return true;
                    }
                    const auto* ctxPtr = static_cast<const SteeringOverlapCtx*>(userData);
                    const auto* go = static_cast<const GameObject*>(b2Body_GetUserData(bodyId));
                    if (!go || go == ctxPtr->AgentEntity || go->IsPendingDestroy() || !go->IsActiveInHierarchy()) {
                        return true;
                    }
                    const b2Vec2 cp = b2Shape_GetClosestPoint(shapeId, ctxPtr->Origin);
                    const b2Vec2 bp = b2Body_GetPosition(bodyId);
                    glm::vec2 fallbackDir{ bp.x - ctxPtr->Origin.x, bp.y - ctxPtr->Origin.y };
                    const float fLen = glm::length(fallbackDir);
                    if (fLen > 1e-4f) {
                        fallbackDir /= fLen;
                    } else {
                        fallbackDir = glm::vec2(0.0f);
                    }
                    (*ctxPtr->ProjectFn)(glm::vec2(cp.x, cp.y), fallbackDir);
                    return true;
                }, &ctx);
            }
        }

        if (!handledByBox2D) {
            thread_local std::vector<GameObject*> t_OverlapHits;
            PhysicsQueries::OverlapCircleXZ(scene, agentPositionXZ, queryRadius, mask, t_OverlapHits);

            auto rotateXZ = [](glm::vec2 v, float c, float s) noexcept -> glm::vec2 {
                return { v.x * c + v.y * s, -v.x * s + v.y * c };
            };
            auto invRotateXZ = [](glm::vec2 v, float c, float s) noexcept -> glm::vec2 {
                return { v.x * c - v.y * s, v.x * s + v.y * c };
            };

            for (const GameObject* obs : t_OverlapHits) {
                if (!obs || obs == agentEntity || obs->IsPendingDestroy() || !obs->IsActiveInHierarchy()) {
                    continue;
                }
                const auto* tr = obs->GetTransform();
                if (!tr) continue;
                const glm::vec3 wp = tr->GetWorldPosition();
                const glm::vec3 ws = tr->GetWorldScale();
                const float yawRad = glm::radians(tr->GetWorldRotation().y);
                const float cosY = std::cos(yawRad);
                const float sinY = std::sin(yawRad);
                const glm::vec2 posXZ{ wp.x, wp.z };
                const glm::vec2 scaleXZ{ std::abs(ws.x), std::abs(ws.z) };
                glm::vec2 fallbackDir = posXZ - agentPositionXZ;
                if (const float fl = glm::length(fallbackDir); fl > 1e-4f) {
                    fallbackDir /= fl;
                } else {
                    fallbackDir = glm::vec2(0.0f);
                }

                obs->ForEachComponent<CircleCollider2D>([&](const CircleCollider2D* cc) {
                    if (!cc->IsEnabled() || cc->IsSensor || (cc->CategoryBits & mask) == 0) return;
                    const float effR = cc->Radius * std::max(scaleXZ.x, scaleXZ.y);
                    const glm::vec2 c = posXZ + rotateXZ(cc->OffsetXZ * scaleXZ, cosY, sinY);
                    const glm::vec2 d = agentPositionXZ - c;
                    const float len = glm::length(d);
                    const glm::vec2 cp = (len > effR && len > 1e-5f) ? (c + (d / len) * effR) : agentPositionXZ;
                    projectObstaclePoint(cp, fallbackDir);
                });

                const glm::vec2 localAgent = invRotateXZ(agentPositionXZ - posXZ, cosY, sinY);
                obs->ForEachComponent<BoxCollider2D>([&](const BoxCollider2D* bc) {
                    if (!bc->IsEnabled() || bc->IsSensor || (bc->CategoryBits & mask) == 0) return;
                    const glm::vec2 bMin = bc->offset * scaleXZ - bc->size * scaleXZ * 0.5f;
                    const glm::vec2 bMax = bc->offset * scaleXZ + bc->size * scaleXZ * 0.5f;
                    const glm::vec2 localClosest = glm::clamp(localAgent, bMin, bMax);
                    const glm::vec2 worldClosest = posXZ + rotateXZ(localClosest, cosY, sinY);
                    projectObstaclePoint(worldClosest, fallbackDir);
                });

                obs->ForEachComponent<CapsuleCollider2D>([&](const CapsuleCollider2D* cap) {
                    if (!cap->IsEnabled() || cap->IsSensor || (cap->CategoryBits & mask) == 0) return;
                    const glm::vec2 a = posXZ + rotateXZ(cap->Center1 * scaleXZ, cosY, sinY);
                    const glm::vec2 b = posXZ + rotateXZ(cap->Center2 * scaleXZ, cosY, sinY);
                    const float effR = cap->Radius * std::max(scaleXZ.x, scaleXZ.y);
                    const glm::vec2 ab = b - a;
                    const float abLenSq = glm::dot(ab, ab);
                    const float tParam = (abLenSq > 1e-6f) ? glm::clamp(glm::dot(agentPositionXZ - a, ab) / abLenSq, 0.0f, 1.0f) : 0.0f;
                    const glm::vec2 segClosest = a + tParam * ab;
                    const glm::vec2 d = agentPositionXZ - segClosest;
                    const float len = glm::length(d);
                    const glm::vec2 cp = (len > effR && len > 1e-5f) ? (segClosest + (d / len) * effR) : agentPositionXZ;
                    projectObstaclePoint(cp, fallbackDir);
                });

                if (const auto* tm = obs->GetComponent<Tilemap>(); tm && tm->IsEnabled() && (PhysicsLayer::Environment & mask) != 0) {
                    const uint32_t width = tm->GetWidth();
                    const uint32_t height = tm->GetHeight();
                    if (width > 0 && height > 0) {
                        const float safeScaleX = std::max(0.001f, scaleXZ.x);
                        const float safeScaleZ = std::max(0.001f, scaleXZ.y);
                        const float halfW = 0.5f * safeScaleX;
                        const float halfD = 0.5f * safeScaleZ;
                        const int32_t minGx = std::max(0, static_cast<int32_t>(std::floor((agentPositionXZ.x - queryRadius - posXZ.x + halfW) / safeScaleX)));
                        const int32_t maxGx = std::min(static_cast<int32_t>(width) - 1, static_cast<int32_t>(std::floor((agentPositionXZ.x + queryRadius - posXZ.x + halfW) / safeScaleX)));
                        const int32_t minGz = std::max(0, static_cast<int32_t>(std::floor((agentPositionXZ.y - queryRadius - posXZ.y + halfD) / safeScaleZ)));
                        const int32_t maxGz = std::min(static_cast<int32_t>(height) - 1, static_cast<int32_t>(std::floor((agentPositionXZ.y + queryRadius - posXZ.y + halfD) / safeScaleZ)));
                        for (int32_t gz = minGz; gz <= maxGz; ++gz) {
                            for (int32_t gx = minGx; gx <= maxGx; ++gx) {
                                if (tm->GetTile(static_cast<uint32_t>(gx), static_cast<uint32_t>(gz)).walkable) continue;
                                const glm::vec2 tileCenter{ posXZ.x + static_cast<float>(gx) * safeScaleX,
                                                            posXZ.y + static_cast<float>(gz) * safeScaleZ };
                                const glm::vec2 bMin = tileCenter - glm::vec2(halfW, halfD);
                                const glm::vec2 bMax = tileCenter + glm::vec2(halfW, halfD);
                                const glm::vec2 cp = glm::clamp(agentPositionXZ, bMin, bMax);
                                projectObstaclePoint(cp, fallbackDir);
                            }
                        }
                    }
                }
            }
        }
    }

    // 2b. Burning Tar Cells - guard with active fire count and iterate local FireCellCoord bounds once
    if (safeFireAvoidanceWeight > 0.0f) {
        if (const TerrainFireGrid* fireGrid = scene.GetActiveFireGrid();
            fireGrid && fireGrid->GetActiveFireCount() > 0) {
            const float fireRadius = std::max(0.0f, agentRadius) + whiskerLen;
            const float fireRadiusSq = fireRadius * fireRadius;
            const FireCellCoord minCoord = TerrainFireGrid::WorldToCoord(
                agentPositionXZ.x - fireRadius, agentPositionXZ.y - fireRadius);
            const FireCellCoord maxCoord = TerrainFireGrid::WorldToCoord(
                agentPositionXZ.x + fireRadius, agentPositionXZ.y + fireRadius);
            const auto& activeCells = fireGrid->GetActiveCells();
            for (int32_t fz = minCoord.z; fz <= maxCoord.z; ++fz) {
                for (int32_t fx = minCoord.x; fx <= maxCoord.x; ++fx) {
                    const FireCellCoord coord{ fx, fz };
                    if (activeCells.find(coord) == activeCells.end()) {
                        continue;
                    }
                    const glm::vec2 cellCenter = TerrainFireGrid::CoordToWorldCenter(coord);
                    const glm::vec2 toFire = cellCenter - agentPositionXZ;
                    const float distSq = glm::dot(toFire, toFire);
                    if (distSq > fireRadiusSq || distSq < 1e-6f) {
                        continue;
                    }
                    const float dist = std::sqrt(distSq);
                    const glm::vec2 dirToFire = toFire / dist;
                    for (size_t i = 0; i < SlotCount; ++i) {
                        const float dotVal = glm::dot(dirs[i], dirToFire);
                        if (dotVal > 0.35f) {
                            danger[i] += safeFireAvoidanceWeight * dotVal;
                        }
                    }
                }
            }
        }
    }

    // 2c. Neighbor Separation (reject by distSq before sqrt)
    if (safeSeparationRadius > 0.0f && safeSeparationWeight > 0.0f) {
        const float sepRadiusSq = safeSeparationRadius * safeSeparationRadius;
        for (const auto& nbPos : neighborPositionsXZ) {
            if (!std::isfinite(nbPos.x) || !std::isfinite(nbPos.y)) {
                continue;
            }
            const glm::vec2 toNeighbor = nbPos - agentPositionXZ;
            const float distSq = glm::dot(toNeighbor, toNeighbor);
            if (distSq > 1e-8f && distSq < sepRadiusSq) {
                const float nbDist = std::sqrt(distSq);
                const float sepRatio = 1.0f - (nbDist / safeSeparationRadius);
                const float sepWeight = (sepRatio * 1.5f + sepRatio * sepRatio * 2.5f) * safeSeparationWeight;
                const glm::vec2 dirToNeighbor = toNeighbor / nbDist;

                for (size_t i = 0; i < SlotCount; ++i) {
                    const float dotVal = glm::dot(dirs[i], dirToNeighbor);
                    if (dotVal > 0.0f) {
                        danger[i] += sepWeight * dotVal;
                    }
                }
            }
        }
    }

    // 3. Mask Context
    size_t bestSlot = 0;
    float maxContext = -1.0f;

    for (size_t i = 0; i < SlotCount; ++i) {
        context[i] = std::max(0.0f, interest[i] - danger[i]);
        if (context[i] > maxContext) {
            maxContext = context[i];
            bestSlot = i;
        }
    }

    // Copy diagnostic maps if requested
    if (outInterest) *outInterest = interest;
    if (outDanger) *outDanger = danger;
    if (outContext) *outContext = context;

    // 4. Resolve Steering Direction
    glm::vec2 steerDir{ 0.0f };
    const bool escapingDanger = (maxContext <= 1e-4f);

    if (escapingDanger) {
        if (params.TargetOrbitRadius <= 0.0f && distToTarget <= 1e-4f) {
            bool hasDanger = false;
            for (float d : danger) {
                if (d > 1e-4f) {
                    hasDanger = true;
                    break;
                }
            }
            if (!hasDanger) {
                return glm::vec2(0.0f);
            }
        }
        // Fallback: All interest slots are blocked by danger.
        // Pick the slot with minimum danger to escape or hold.
        size_t minDangerSlot = 0;
        float minDanger = danger[0];
        for (size_t i = 1; i < SlotCount; ++i) {
            if (danger[i] < minDanger) {
                minDanger = danger[i];
                minDangerSlot = i;
            }
        }
        if (minDanger >= 20.0f) {
            // Completely trapped
            return glm::vec2(0.0f);
        }
        steerDir = dirs[minDangerSlot];
    } else {
        // Blend adjacent positive slots in the winning cluster around bestSlot
        const size_t prevIdx = (bestSlot + SlotCount - 1) % SlotCount;
        const size_t nextIdx = (bestSlot + 1) % SlotCount;

        glm::vec2 blended = dirs[bestSlot] * context[bestSlot];
        if (context[prevIdx] > 0.0f) {
            blended += dirs[prevIdx] * context[prevIdx];
        }
        if (context[nextIdx] > 0.0f) {
            blended += dirs[nextIdx] * context[nextIdx];
        }

        const float len = glm::length(blended);
        if (len > 1e-4f) {
            steerDir = blended / len;
        } else {
            steerDir = dirs[bestSlot];
        }
    }

    // 5. Speed & Arrival Damping (skip arrival damping when escaping danger so cornered agents move at full speed)
    float speed = params.MaxSpeed;
    if (!escapingDanger && safeOrbitRadius <= 0.0f && safeArrivalRadius > 0.0f) {
        if (distToTarget < safeArrivalRadius) {
            const float t = std::clamp(distToTarget / safeArrivalRadius, 0.0f, 1.0f);
            speed *= t;
        }
    }

    return steerDir * speed;
}

} // namespace Engine
