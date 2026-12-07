#ifndef RENDERER_SCENERENDERER_H
#define RENDERER_SCENERENDERER_H

#include "Engine/Renderer/Cameras/PerspectiveCamera.h"
#include "Engine/Renderer/SceneLighting.h"
#include "Engine/Renderer/StandeeCommand.h"
#include "Engine/UI/Widgets/UIPanel.h"

#include <vector>
#include <utility>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace Engine {

class Scene;
class GameObject;
class Transform;
class DirectionalLightComponent;
class PostProcessComponent;
class WindComponent;
class SpriteRenderer;
class TerrainComponent;
class TerrainChunkManager;
class Tilemap;
class ParticleSystem;
class DecalManager;
class UIPanel;
class UILabel;
class UIMinimapComponent;
class UIRadialWheelComponent;

struct SceneRenderContext {
    const PerspectiveCamera* activeCam = nullptr;
    SceneLightingData lighting;
    const DirectionalLightComponent* dirLight = nullptr;
    const PostProcessComponent* postProcess = nullptr;
    const WindComponent* windComp = nullptr;
    DecalManager* decalManager = nullptr;
    float totalTime = 0.0f;
    float physicsAlpha = 0.0f;
    bool useHDRPostProcess = false;

    SceneWindData BuildWindUniforms(const glm::vec3& swayRightAxis) const;
};

/// @brief Dedicated 2.5D Diorama rendering pipeline subsystem managing camera viewport,
/// multi-pass rendering (ShadowMap, GroundPlane, CutoutStandees, Particles, ScreenUI),
/// and zero-allocation hot-path scratch buffers.
class SceneRenderer {
public:
    SceneRenderer();
    ~SceneRenderer() = default;

    SceneRenderer(const SceneRenderer&) = delete;
    SceneRenderer& operator=(const SceneRenderer&) = delete;
    SceneRenderer(SceneRenderer&&) noexcept = default;
    SceneRenderer& operator=(SceneRenderer&&) noexcept = default;

    void Render(Scene& scene, const PerspectiveCamera* overrideCamera = nullptr);
    void OnViewportResize(Scene& scene, uint32_t width, uint32_t height);

    [[nodiscard]] PerspectiveCamera& GetCamera() noexcept;
    [[nodiscard]] const PerspectiveCamera& GetCamera() const noexcept;
    [[nodiscard]] const PerspectiveCamera& GetActiveCamera(const Scene& scene) const;

    [[nodiscard]] float GetOrthographicSize() const noexcept;
    void SetOrthographicSize(float size) noexcept;

    [[nodiscard]] uint32_t GetViewportWidth() const noexcept;
    [[nodiscard]] uint32_t GetViewportHeight() const noexcept;

    SceneRenderContext GatherRenderContext(Scene& scene, const PerspectiveCamera* overrideCamera = nullptr);

    [[nodiscard]] size_t GetFoliageScratchCapacity() const noexcept;

    // Debug Gizmos & Hitbox API
    static void SetShowDebugGizmos(bool show) noexcept;
    [[nodiscard]] static bool IsShowingDebugGizmos() noexcept;

    static void AddDebugHitboxArc(const glm::vec3& origin, const glm::vec2& forwardXZ, float radius, float halfAngleDeg, float lifetimeSec = 0.0f);
    static void AddDebugHitboxBox(const glm::vec3& center, const glm::vec2& sizeXZ, float yawRad, float lifetimeSec = 0.0f);
    static void AddDebugHitboxCircle(const glm::vec3& center, float radius, float lifetimeSec = 0.0f);
    static void ClearDebugHitboxes();
    [[nodiscard]] static size_t GetDebugHitboxCount() noexcept;

private:
    struct PointLightCandidate {
        PointLightUniform Uniform{};
        bool CastShadows = false;
        uint8_t Priority = 0;
        float DistToFocalSq = 0.0f;
        uint32_t SubmissionOrder = 0;
    };

    struct ShadowSortKey {
        uint32_t texID = 0;
        uint32_t cmdIndex = 0;
    };

    void SortStandeesByTexID(std::vector<StandeeRenderCommand>& cmds);

    void RenderPassShadowMap(SceneRenderContext& ctx);
    void RenderPassTorchShadowMap(SceneRenderContext& ctx);
    void RenderPassGroundPlane(SceneRenderContext& ctx);
    void RenderPassCutoutStandees(SceneRenderContext& ctx);
    void RenderPassParticles(SceneRenderContext& ctx);
    void RenderPassDebugGizmos(SceneRenderContext& ctx, Scene& scene);
    void RenderPassScreenUI();

    PerspectiveCamera m_Camera;
    uint32_t m_ViewportWidth{ 1280 };
    uint32_t m_ViewportHeight{ 720 };
    float m_OrthographicSize{ 5.0f };

    // Hot-path scratch buffers to prevent per-frame dynamic heap allocations
    std::vector<StandeeRenderCommand> m_StandeeCommands;
    std::vector<StandeeRenderCommand> m_SilhouetteCommands;
    std::vector<StandeeRenderCommand> m_ShadowStandeeCommands;
    std::vector<StandeeRenderCommand> m_TorchShadowStandeeCommands;
    std::vector<StandeeRenderCommand> m_TorchQuadrantScratch;
    std::vector<PointLightCandidate> m_PointLightScratch;
    std::vector<std::pair<GameObject*, glm::vec3>> m_FoliageScratch;
    std::vector<std::pair<TerrainComponent*, Transform*>> m_TerrainScratch;
    std::vector<std::pair<TerrainChunkManager*, Transform*>> m_TerrainChunkScratch;
    std::vector<std::pair<Tilemap*, Transform*>> m_TilemapRenderScratch;
    std::vector<std::pair<SpriteRenderer*, Transform*>> m_FlatDecalScratch;
    std::vector<ParticleSystem*> m_ParticleScratch;
    struct StandeeSortKey {
        float viewDepth = 0.0f;
        uint32_t cmdIndex = 0;
    };

    struct ScreenUIItem {
        enum class Kind : uint8_t { Panel, Label, Minimap, RadialWheel };
        Kind kind = Kind::Panel;
        int32_t zOrder = 0;
        size_t order = 0;
        void* ptr = nullptr;
    };

    std::vector<UIPanel*> m_UIPanelScratch;
    std::vector<UILabel*> m_UILabelScratch;
    std::vector<UIMinimapComponent*> m_UIMinimapScratch;
    std::vector<UIRadialWheelComponent*> m_UIRadialWheelScratch;
    std::vector<ScreenUIItem> m_UIItemsScratch;
    std::vector<UIQuad> m_UIQuadsScratch;
    std::vector<StandeeSortKey> m_StandeeSortKeys;
    std::vector<ShadowSortKey> m_ShadowSortKeys;
    std::vector<StandeeRenderCommand> m_StandeeSortedScratch;
};

} // namespace Engine

#endif // RENDERER_SCENERENDERER_H
