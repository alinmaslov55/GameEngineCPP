#ifndef SCENE_STANDEECOMMAND_H
#define SCENE_STANDEECOMMAND_H

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace Engine {

class Transform;
class SpriteRenderer;

struct StandeeRenderCommand {
    const Transform* transform = nullptr;
    const SpriteRenderer* sprite = nullptr;
    uint32_t texID = 0;

    glm::vec3 worldPosition{ 0.0f };
    glm::vec3 worldRotation{ 0.0f };
    float scaleZ = 1.0f;

    glm::vec2 size{ 1.0f };
    float rotationZ = 0.0f;
    float windWeight = 0.0f;
    float spatialPhase = 0.0f;
    float camProximityBend = 0.0f;
    float shadowProximityBend = 0.0f;

    float alphaCutoff = 0.15f;
    float emissive = -1.0f;
    float receiverOffset = 0.48f;
    glm::vec4 color{ 1.0f };

    float viewDepth = 0.0f;
    glm::vec3 boundsCenter{ 0.0f };
    float boundsRadius = 0.0f;

    // Cutout Combat FX & Silhouette
    glm::vec4 cutoutFX{ 0.0f, 0.0f, 0.0f, 0.08f };
    bool renderSilhouette = false;
    glm::vec4 silhouetteColor{ 0.25f, 0.35f, 0.85f, 0.28f };
};

} // namespace Engine

#endif // SCENE_STANDEECOMMAND_H

