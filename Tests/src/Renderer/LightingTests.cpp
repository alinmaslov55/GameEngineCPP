#include <gtest/gtest.h>
#include "Engine/Scene/Components/LightComponents.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Renderer/SpriteRenderer.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Scene/Serialization/SceneSerializer.h"
#include "Engine/Physics/Components/PhysicsComponents.h"
#include "Engine/Physics/PhysicsLayer.h"
#include "Engine/Renderer/SceneLighting.h"
#include "Engine/Renderer/SceneRenderer.h"
#include "Engine/Renderer/RHI/Renderer.h"
#include "Engine/Renderer/Shadows/ShadowMap.h"
#include "Engine/Renderer/Shadows/TorchShadowMap.h"
#include <chrono>
#include <cmath>
#include <string>

namespace {

TEST(LightingMathTest, DirectionalBasisTexelSnappingAndPointLightFlicker) {
    Engine::DirectionalLightComponent dirLight;

    // 1. Verify unit-length downward sun direction & orthogonal horizontal standee shadow basis across 360° azimuths
    const float testAzimuths[] = { -180.0f, -90.0f, -42.0f, 0.0f, 65.0f, 135.0f };
    for (float azim : testAzimuths) {
        dirLight.ElevationDegrees = 40.0f;
        dirLight.AzimuthDegrees = azim;

        const glm::vec3 sunDir = dirLight.GetLightDirection();
        EXPECT_NEAR(glm::length(sunDir), 1.0f, 1e-5f);
        EXPECT_LT(sunDir.y, -0.5f); // Points downward onto Y=0 diorama floor

        const glm::vec3 sunRightXZ = dirLight.GetSunRightXZ();
        EXPECT_NEAR(glm::length(sunRightXZ), 1.0f, 1e-5f);
        EXPECT_NEAR(sunRightXZ.y, 0.0f, 1e-6f);
        // Standee shadow plane right-axis must be strictly perpendicular to horizontal sun rays
        EXPECT_NEAR(glm::dot(sunRightXZ, glm::vec3(sunDir.x, 0.0f, sunDir.z)), 0.0f, 1e-5f);
    }

    // 2. Verify texel-snapped LightSpaceMatrix eliminates sub-texel shadow edge shimmer during camera pan:
    //    For ANY camera pan, shadow-map UV coordinates of a static world point may only shift by exact
    //    integer texel increments (1 / shadowRes), and micro-pans inside a texel cell shift by 0 texels.
    dirLight.ElevationDegrees = 42.0f;
    dirLight.AzimuthDegrees = -38.0f;
    const float orthoRadius = 15.0f;
    const uint32_t shadowRes = 2048u;
    const float texelSizeWorld = (2.0f * orthoRadius) / static_cast<float>(shadowRes);

    // Pick a focus point guaranteed to sit near the center of its light-space texel cell
    const glm::vec3 snappedOriginFocus = { 0.0f, 0.0f, 0.0f };
    const glm::vec3 cellCenterFocus = snappedOriginFocus + dirLight.GetSunRightXZ() * (0.5f * texelSizeWorld);
    const glm::vec3 microPannedFocus = cellCenterFocus + dirLight.GetSunRightXZ() * (0.15f * texelSizeWorld);

    const glm::mat4 matA = dirLight.ComputeLightSpaceMatrix(cellCenterFocus, orthoRadius, shadowRes);
    const glm::mat4 matB = dirLight.ComputeLightSpaceMatrix(microPannedFocus, orthoRadius, shadowRes);
    const glm::vec4 clipA = matA * glm::vec4(6.5f, 0.0f, 5.5f, 1.0f);
    const glm::vec4 clipB = matB * glm::vec4(6.5f, 0.0f, 5.5f, 1.0f);
    EXPECT_NEAR(clipA.x, clipB.x, 1e-5f);
    EXPECT_NEAR(clipA.y, clipB.y, 1e-5f);

    // Arbitrary fractional world pans must always quantize to exact integer texel steps in shadow UV [0, 1]
    const glm::vec3 arbitraryPans[] = {
        {  0.371f, 0.0f,  0.829f },
        { -1.413f, 0.0f,  0.617f },
        {  2.104f, 0.0f, -1.732f }
    };
    const glm::vec2 uvBase = glm::vec2(clipA.x, clipA.y) * 0.5f + 0.5f;
    for (const auto& panOffset : arbitraryPans) {
        const glm::mat4 matPanned = dirLight.ComputeLightSpaceMatrix(cellCenterFocus + panOffset, orthoRadius, shadowRes);
        const glm::vec4 clipPanned = matPanned * glm::vec4(6.5f, 0.0f, 5.5f, 1.0f);
        const glm::vec2 uvPanned = glm::vec2(clipPanned.x, clipPanned.y) * 0.5f + 0.5f;
        const glm::vec2 texelShift = (uvPanned - uvBase) * static_cast<float>(shadowRes);
        EXPECT_NEAR(texelShift.x, std::round(texelShift.x), 1e-3f);
        EXPECT_NEAR(texelShift.y, std::round(texelShift.y), 1e-3f);
    }

    // 3. PointLightComponent steady vs flickering evaluation & phase decorrelation
    Engine::PointLightComponent brazierLight;
    brazierLight.Intensity = 2.0f;
    brazierLight.Flicker = false;
    EXPECT_NEAR(brazierLight.EvaluateEffectiveIntensity(1.25f, 42u), 2.0f, 1e-6f);

    brazierLight.Flicker = true;
    brazierLight.FlickerSpeed = 8.0f;
    brazierLight.FlickerAmount = 0.20f;
    const float t0 = brazierLight.EvaluateEffectiveIntensity(0.15f, 101u);
    const float t1 = brazierLight.EvaluateEffectiveIntensity(0.55f, 101u);
    const float seedB = brazierLight.EvaluateEffectiveIntensity(0.15f, 202u);
    EXPECT_NE(t0, t1);
    EXPECT_NE(t0, seedB); // Distinct entities do not pulse in robotic lockstep
    EXPECT_GE(t0, 2.0f * 0.80f - 1e-4f);
    EXPECT_LE(t0, 2.0f * 1.20f + 1e-4f);

    // 4. Headless ShadowMap lifecycle safety (no OpenGL context active in unit test runner)
    Engine::ShadowMap::Init(2048);
    EXPECT_FALSE(Engine::ShadowMap::IsValid());
    EXPECT_EQ(Engine::ShadowMap::GetResolution(), 2048u);
    Engine::ShadowMap::Shutdown();
}

TEST(SceneLightingDataTest, DefaultsInitialization) {
    Engine::SceneLightingData data;
    EXPECT_FALSE(data.LightingActive);
    EXPECT_FALSE(data.ShadowsEnabled);
    EXPECT_EQ(data.PointLightCount, 0u);
    EXPECT_EQ(Engine::SceneLightingData::MaxPointLights, 32u);
    EXPECT_FLOAT_EQ(data.AmbientIntensity, 1.0f);
}

TEST(SceneLightingPipelineTest, PrioritySortingCaps32AndPlacesHeroTorchFirst) {
    Engine::Scene scene("PrioritySortTestScene");
    Engine::SceneRenderer renderer;
    renderer.OnViewportResize(scene, 1920u, 1080u);

    const glm::vec3 camFocal = renderer.GetCamera().GetFocalPoint();

    // Populate indices 0..38 with mixed Low_VFX / Normal_World / High_Tactical lights inside the frustum
    for (int i = 0; i < 39; ++i) {
        auto* go = scene.CreateGameObject("FillerLight_" + std::to_string(i));
        const float offsetX = static_cast<float>((i % 5) - 2) * 0.7f;
        const float offsetZ = static_cast<float>((i / 5) - 3) * 0.6f;
        go->GetTransform()->position = { camFocal.x + offsetX, 0.0f, camFocal.z + offsetZ };

        auto* pl = go->AddComponent<Engine::PointLightComponent>();
        pl->Radius = 3.5f;
        pl->Flicker = false;
        pl->Intensity = 1.0f + static_cast<float>(i) * 0.01f;
        pl->CastShadows = false;
        if (i < 20) {
            pl->Priority = Engine::LightPriority::Low_VFX;
        } else if (i < 30) {
            pl->Priority = Engine::LightPriority::Normal_World;
        } else {
            pl->Priority = Engine::LightPriority::High_Tactical;
        }
    }

    // Place Critical Hero Torch at entity index 39 (worst entity-order position)
    auto* hero = scene.CreateGameObject("HeroTorch");
    hero->GetTransform()->position = { camFocal.x + 1.5f, 0.0f, camFocal.z };
    auto* heroTorch = hero->AddComponent<Engine::PointLightComponent>();
    heroTorch->Priority = Engine::LightPriority::Critical_HeroTorch;
    heroTorch->CastShadows = true;
    heroTorch->Color = { 1.0f, 0.42f, 0.12f };
    heroTorch->Intensity = 2.5f;
    heroTorch->Radius = 7.75f;
    heroTorch->Falloff = 1.65f;
    heroTorch->ShadowSoftness = 1.8f;
    heroTorch->ShadowBias = 0.002f;
    heroTorch->Flicker = false;

    const Engine::SceneRenderContext ctx = renderer.GatherRenderContext(scene);

    ASSERT_EQ(ctx.lighting.PointLightCount, 32u);
    const auto& slot0 = ctx.lighting.PointLights[0];
    EXPECT_FLOAT_EQ(slot0.PositionAndRadius.w, 7.75f);
    EXPECT_FLOAT_EQ(slot0.ColorAndIntensity.r, 1.0f);
    EXPECT_FLOAT_EQ(slot0.ColorAndIntensity.g, 0.42f);
    EXPECT_FLOAT_EQ(slot0.ColorAndIntensity.b, 0.12f);
    EXPECT_FLOAT_EQ(slot0.ColorAndIntensity.a, 2.5f);
    EXPECT_FLOAT_EQ(slot0.Params.x, 1.65f);
    EXPECT_FLOAT_EQ(slot0.Params.y, 1.0f);
    EXPECT_FLOAT_EQ(slot0.Params.z, 1.8f);
    EXPECT_FLOAT_EQ(slot0.Params.w, 0.002f);

    // Slots 1..9 must hold all 9 High_Tactical lights (Intensity in [1.30, 1.38]), before Normal_World [1.20, 1.29]
    for (uint32_t i = 1; i <= 9; ++i) {
        EXPECT_GE(ctx.lighting.PointLights[i].ColorAndIntensity.a, 1.295f);
        EXPECT_FLOAT_EQ(ctx.lighting.PointLights[i].Params.y, 0.0f);
    }
    for (uint32_t i = 10; i <= 19; ++i) {
        EXPECT_GE(ctx.lighting.PointLights[i].ColorAndIntensity.a, 1.195f);
        EXPECT_LT(ctx.lighting.PointLights[i].ColorAndIntensity.a, 1.295f);
    }
}

TEST(SceneLightingPipelineTest, DistanceTieBreakerAndHeadlessUBOAlignment) {
    Engine::Scene scene("TieBreakerScene");
    Engine::SceneRenderer renderer;
    renderer.OnViewportResize(scene, 1920u, 1080u);
    const glm::vec3 camFocal = renderer.GetCamera().GetFocalPoint();

    // Farther Normal_World added first
    auto* farGo = scene.CreateGameObject("FarNormal");
    farGo->GetTransform()->position = { camFocal.x + 3.5f, 0.0f, camFocal.z };
    auto* farPl = farGo->AddComponent<Engine::PointLightComponent>();
    farPl->Priority = Engine::LightPriority::Normal_World;
    farPl->Intensity = 1.1f;
    farPl->Flicker = false;

    // Closer Normal_World added second
    auto* nearGo = scene.CreateGameObject("NearNormal");
    nearGo->GetTransform()->position = { camFocal.x, 0.0f, camFocal.z };
    auto* nearPl = nearGo->AddComponent<Engine::PointLightComponent>();
    nearPl->Priority = Engine::LightPriority::Normal_World;
    nearPl->Intensity = 2.2f;
    nearPl->Flicker = false;

    // Shadow caster (Low_VFX priority but CastShadows = true -> ranks first!)
    auto* shadowGo = scene.CreateGameObject("ShadowLow");
    shadowGo->GetTransform()->position = { camFocal.x + 4.0f, 0.0f, camFocal.z };
    auto* shadowPl = shadowGo->AddComponent<Engine::PointLightComponent>();
    shadowPl->Priority = Engine::LightPriority::Low_VFX;
    shadowPl->CastShadows = true;
    shadowPl->Intensity = 3.3f;
    shadowPl->Flicker = false;

    const Engine::SceneRenderContext ctx = renderer.GatherRenderContext(scene);
    ASSERT_EQ(ctx.lighting.PointLightCount, 3u);
    EXPECT_FLOAT_EQ(ctx.lighting.PointLights[0].ColorAndIntensity.a, 3.3f);
    EXPECT_FLOAT_EQ(ctx.lighting.PointLights[1].ColorAndIntensity.a, 2.2f);
    EXPECT_FLOAT_EQ(ctx.lighting.PointLights[2].ColorAndIntensity.a, 1.1f);

    // std140 UBO upload in headless test environment must be a safe no-op
    Engine::Renderer::UploadPointLights(&ctx.lighting);
    Engine::Renderer::UploadPointLights(nullptr);
    SUCCEED();
}

TEST(TorchShadowMapTest, HeadlessLifecycleAndAtlasConstants) {
    Engine::TorchShadowMap::Init(512u);
    EXPECT_FALSE(Engine::TorchShadowMap::IsValid()); // No OpenGL context in headless EngineTests
    EXPECT_EQ(Engine::TorchShadowMap::GetDepthTextureID(), 0u);
    EXPECT_EQ(Engine::TorchShadowMap::GetQuadrantResolution(), 512u);
    EXPECT_EQ(Engine::TorchShadowMap::GetAtlasWidth(), 2048u);
    EXPECT_EQ(Engine::TorchShadowMap::GetAtlasHeight(), 512u);

    Engine::TorchShadowMap::BeginCapture();
    Engine::TorchShadowMap::BeginQuadrant(Engine::TorchShadowQuadrant::North);
    Engine::TorchShadowMap::EndCapture();
    Engine::TorchShadowMap::Shutdown();
    SUCCEED();
}

TEST(SceneLightingPipelineTest, StrictWeakOrderingSubEpsilonAndNaN) {
    Engine::Scene scene("SubEpsilonLightSortScene");
    Engine::SceneRenderer renderer;
    renderer.OnViewportResize(scene, 1920u, 1080u);
    const glm::vec3 camFocal = renderer.GetCamera().GetFocalPoint();

    // Create 50 point lights with sub-1e-6f distance intervals and duplicate distances
    for (int i = 0; i < 50; ++i) {
        auto* go = scene.CreateGameObject("Light_" + std::to_string(i));
        // Sub-1e-6f step: 1e-8f difference per light
        const float dist = 2.0f + static_cast<float>(i % 10) * 1e-8f;
        go->GetTransform()->position = { camFocal.x + dist, 0.0f, camFocal.z };
        auto* pl = go->AddComponent<Engine::PointLightComponent>();
        pl->Priority = Engine::LightPriority::Normal_World;
        pl->Intensity = 1.0f + static_cast<float>(i);
        pl->Flicker = false;
    }

    // Add 2 point lights with NaN positions to test NaN edge case robustness
    auto* nanGo1 = scene.CreateGameObject("Light_NaN1");
    nanGo1->GetTransform()->position = { std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f };
    auto* nanPl1 = nanGo1->AddComponent<Engine::PointLightComponent>();
    nanPl1->Priority = Engine::LightPriority::Normal_World;
    nanPl1->Flicker = false;

    auto* nanGo2 = scene.CreateGameObject("Light_NaN2");
    nanGo2->GetTransform()->position = { 0.0f, 0.0f, std::numeric_limits<float>::quiet_NaN() };
    auto* nanPl2 = nanGo2->AddComponent<Engine::PointLightComponent>();
    nanPl2->Priority = Engine::LightPriority::Normal_World;
    nanPl2->Flicker = false;

    // GatherRenderContext triggers std::partial_sort / std::sort under MSVC _Debug_lt_pred.
    // Must complete with 0 assertions.
    Engine::SceneRenderContext ctx = renderer.GatherRenderContext(scene);
    EXPECT_GT(ctx.lighting.PointLightCount, 0u);
    EXPECT_LE(ctx.lighting.PointLightCount, static_cast<uint32_t>(Engine::SceneLightingData::MaxPointLights));

    // Valid distance lights must precede any NaN-distance lights
    bool seenNan = false;
    for (uint32_t i = 0; i < ctx.lighting.PointLightCount; ++i) {
        const float posNormSq = ctx.lighting.PointLights[i].PositionAndRadius.x * ctx.lighting.PointLights[i].PositionAndRadius.x +
                                ctx.lighting.PointLights[i].PositionAndRadius.z * ctx.lighting.PointLights[i].PositionAndRadius.z;
        if (std::isnan(posNormSq)) {
            seenNan = true;
        } else {
            EXPECT_FALSE(seenNan) << "Non-NaN point light appeared after NaN point light in sorted array";
        }
    }
}

TEST(TorchShadowMapTest, FourQuadrantFrustumCoverageAndRadialBillboardTangents) {
    const glm::vec3 torchPos = { 2.0f, 0.85f, -3.0f };
    const float radius = 12.0f;

    const auto matrices = Engine::TorchShadowMap::ComputeAllQuadrantMatrices(torchPos, radius);
    const std::array<Engine::Frustum, 4> frustums = {
        Engine::Frustum::FromViewProjection(matrices[0]), // North (-Z)
        Engine::Frustum::FromViewProjection(matrices[1]), // East  (+X)
        Engine::Frustum::FromViewProjection(matrices[2]), // South (+Z)
        Engine::Frustum::FromViewProjection(matrices[3])  // West  (-X)
    };

    const struct CardinalCase {
        glm::vec3 offset;
        size_t expectedQuadIdx;
        size_t oppositeQuadIdx;
    } kCardinals[4] = {
        { {  0.0f, 0.0f, -5.0f }, 0u, 2u }, // North
        { {  5.0f, 0.0f,  0.0f }, 1u, 3u }, // East
        { {  0.0f, 0.0f,  5.0f }, 2u, 0u }, // South
        { { -5.0f, 0.0f,  0.0f }, 3u, 1u }  // West
    };

    for (const auto& c : kCardinals) {
        const glm::vec3 standeeAnchor = { torchPos.x + c.offset.x, 0.0f, torchPos.z + c.offset.z };
        const glm::vec3 boundsCenter = standeeAnchor + glm::vec3(0.0f, 1.0f, 0.0f);

        // 1. 4-Quadrant frustum contains standee in expected quadrant and culls in opposite quadrant
        EXPECT_TRUE(frustums[c.expectedQuadIdx].IntersectsSphere(boundsCenter, 0.25f));
        EXPECT_FALSE(frustums[c.oppositeQuadIdx].IntersectsSphere(boundsCenter, 0.25f));

        // 2. Radial billboard tangent math produces full-width perpendicular XZ vector
        const glm::vec3 rightXZ = Engine::TorchShadowMap::ComputeRadialBillboardRightXZ(standeeAnchor, torchPos);
        const glm::vec3 toStandeeXZ = { standeeAnchor.x - torchPos.x, 0.0f, standeeAnchor.z - torchPos.z };
        EXPECT_NEAR(glm::length(rightXZ), 1.0f, 1e-5f);
        EXPECT_NEAR(rightXZ.y, 0.0f, 1e-6f);
        EXPECT_NEAR(glm::dot(rightXZ, toStandeeXZ), 0.0f, 1e-5f);
    }

    // 3. Diagonal / arbitrary positions remain orthogonal and normalized across 360 degrees
    for (float deg = 0.0f; deg < 360.0f; deg += 22.5f) {
        const float rad = glm::radians(deg);
        const glm::vec3 pos = { torchPos.x + std::cos(rad) * 4.5f, 0.0f, torchPos.z + std::sin(rad) * 4.5f };
        const glm::vec3 rightXZ = Engine::TorchShadowMap::ComputeRadialBillboardRightXZ(pos, torchPos);
        const glm::vec3 toStandeeXZ = { pos.x - torchPos.x, 0.0f, pos.z - torchPos.z };
        EXPECT_NEAR(glm::length(rightXZ), 1.0f, 1e-5f);
        EXPECT_NEAR(rightXZ.y, 0.0f, 1e-6f);
        EXPECT_NEAR(glm::dot(rightXZ, toStandeeXZ), 0.0f, 1e-5f);
    }

    // 4. Degenerate overlap with torch position falls back cleanly without NaN
    const glm::vec3 fallbackRight = Engine::TorchShadowMap::ComputeRadialBillboardRightXZ(torchPos, torchPos);
    EXPECT_NEAR(glm::length(fallbackRight), 1.0f, 1e-5f);
    EXPECT_NEAR(fallbackRight.y, 0.0f, 1e-6f);
}

TEST(IlluminationQueryTest, SmoothstepAttenuationMatchesShaderFormula) {
    constexpr float kRadius = 6.0f;
    constexpr float kFalloff = 1.8f;

    // 1. Center yields 1.0 regardless of falloff
    EXPECT_FLOAT_EQ(Engine::PointLightComponent::EvaluateSmoothstepAttenuation(0.0f, kRadius, kFalloff), 1.0f);

    // 2. Exact Batch2D.glsl / TerrainSplatmap.glsl midpoint (x = 0.5 -> s = 0.5 -> pow(0.5, 1.8))
    const float expectedHalf = std::pow(0.5f, kFalloff);
    EXPECT_NEAR(Engine::PointLightComponent::EvaluateSmoothstepAttenuation(3.0f, kRadius, kFalloff), expectedHalf, 1e-5f);

    // 3. Exact 2D XZ vector wrapper
    EXPECT_NEAR(Engine::PointLightComponent::EvaluateAttenuationXZ({ 1.0f, -2.0f }, { 4.0f, -2.0f }, kRadius, kFalloff),
                expectedHalf, 1e-5f);

    // 4. Edge and outside radius clamp cleanly to 0.0
    EXPECT_FLOAT_EQ(Engine::PointLightComponent::EvaluateSmoothstepAttenuation(kRadius, kRadius, kFalloff), 0.0f);
    EXPECT_FLOAT_EQ(Engine::PointLightComponent::EvaluateSmoothstepAttenuation(kRadius + 1.5f, kRadius, kFalloff), 0.0f);
    EXPECT_FLOAT_EQ(Engine::PointLightComponent::EvaluateSmoothstepAttenuation(0.0f, 0.0f, kFalloff), 0.0f);

    // 5. Shader clamps minimum falloff at 0.25f and radius at 0.05f
    const float attenLowFalloff = Engine::PointLightComponent::EvaluateSmoothstepAttenuation(0.025f, 0.02f, 0.05f);
    const float expectedClamped = std::pow(0.5f, 0.25f);
    EXPECT_NEAR(attenLowFalloff, expectedClamped, 1e-5f);
}

TEST(IlluminationQueryTest, SafeLifelineSearingRimAndDeceptiveHazardQueries) {
    Engine::Scene scene("UmbralLightQuerySpecTest");

    auto* torch = scene.CreateGameObject("HeroTorch");
    torch->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    auto* torchPl = torch->AddComponent<Engine::PointLightComponent>();
    torchPl->Semantic = Engine::LightSemantic::SafeLifeline;
    torchPl->Priority = Engine::LightPriority::Critical_HeroTorch;
    torchPl->Radius = 5.0f;
    torchPl->Intensity = 1.75f;
    torchPl->Falloff = 1.8f;

    auto* wisp = scene.CreateGameObject("WillOTheWisp");
    wisp->GetTransform()->position = { 12.0f, 0.0f, 0.0f };
    auto* wispPl = wisp->AddComponent<Engine::PointLightComponent>();
    wispPl->Semantic = Engine::LightSemantic::DeceptiveHazard;
    wispPl->Priority = Engine::LightPriority::Normal_World;
    wispPl->Radius = 4.0f;
    wispPl->Intensity = 1.6f;

    // 1. Inside safe torch circle at (3, 0): safe light is true, outside searing rim
    const Engine::IlluminationSample insideSample = scene.EvaluateIlluminationAtXZ({ 3.0f, 0.0f });
    EXPECT_TRUE(insideSample.IsInSafeLight());
    EXPECT_FALSE(insideSample.IsInSearingRim());
    EXPECT_NEAR(insideSample.PrimaryTorchNormalizedDist, 0.60f, 1e-5f);
    EXPECT_EQ(insideSample.DominantSafeSource, torch);
    EXPECT_FLOAT_EQ(insideSample.HazardIntensity, 0.0f);

    // 2. Searing Light outer rim at (4.5, 0): 4.5 / 5.0 = 0.90 in [0.82, 1.02]
    const Engine::IlluminationSample rimSample = scene.EvaluateIlluminationAtXZ({ 4.5f, 0.0f });
    EXPECT_TRUE(rimSample.IsInSearingRim());
    EXPECT_NEAR(rimSample.PrimaryTorchNormalizedDist, 0.90f, 1e-5f);
    EXPECT_EQ(rimSample.DominantSafeSource, torch);
    EXPECT_FLOAT_EQ(rimSample.HazardIntensity, 0.0f);

    // 3. Standing inside DeceptiveHazard Wisp glow at (12, 0): unsafe + HazardIntensity > 0
    const Engine::IlluminationSample wispSample = scene.EvaluateIlluminationAtXZ({ 12.0f, 0.0f });
    EXPECT_FALSE(wispSample.IsInSafeLight());
    EXPECT_FALSE(wispSample.IsInSearingRim());
    EXPECT_GT(wispSample.HazardIntensity, 1.5f);
    EXPECT_FLOAT_EQ(wispSample.SafeIntensity, 0.0f);
    EXPECT_EQ(wispSample.DominantSafeSource, nullptr);
}

TEST(IlluminationQueryTest, DominantSourcePriorityPrecedenceOcclusionAndHierarchy) {
    Engine::Scene scene("IlluminationAdvancedTest");

    // Empty scene defaults
    const Engine::IlluminationSample emptySample = scene.EvaluateIlluminationAtXZ({ 0.0f, 0.0f });
    EXPECT_FALSE(emptySample.IsInSafeLight());
    EXPECT_FALSE(emptySample.IsInSearingRim());
    EXPECT_FLOAT_EQ(emptySample.PrimaryTorchNormalizedDist, 999.0f);
    EXPECT_EQ(emptySample.DominantSafeSource, nullptr);

    // NeutralShrine never grants safety
    auto* shrine = scene.CreateGameObject("NeutralShrine");
    shrine->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    auto* shrinePl = shrine->AddComponent<Engine::PointLightComponent>();
    EXPECT_EQ(shrinePl->Semantic, Engine::LightSemantic::NeutralShrine);
    shrinePl->Radius = 6.0f;
    shrinePl->Intensity = 2.0f;

    const Engine::IlluminationSample shrineOnly = scene.EvaluateIlluminationAtXZ({ 0.0f, 0.0f });
    EXPECT_FALSE(shrineOnly.IsInSafeLight());
    EXPECT_GT(shrineOnly.NeutralIntensity, 1.99f);
    EXPECT_EQ(shrineOnly.DominantSafeSource, nullptr);
    EXPECT_FLOAT_EQ(shrineOnly.PrimaryTorchNormalizedDist, 999.0f);

    // Non-hero SafeLifeline fallback drives PrimaryTorchNormalizedDist when Critical_HeroTorch is absent
    auto* brazier = scene.CreateGameObject("IgnitedBrazier");
    brazier->GetTransform()->position = { 10.0f, 0.0f, 0.0f };
    auto* brazierCol = brazier->AddComponent<Engine::BoxCollider2D>();
    brazierCol->CategoryBits = Engine::PhysicsLayer::Environment;
    brazierCol->size = { 0.6f, 0.6f };
    auto* brazierPl = brazier->AddComponent<Engine::PointLightComponent>();
    brazierPl->Semantic = Engine::LightSemantic::SafeLifeline;
    brazierPl->Priority = Engine::LightPriority::High_Tactical;
    brazierPl->Radius = 5.0f;
    brazierPl->Intensity = 2.0f;

    const Engine::IlluminationSample brazierRim = scene.EvaluateIlluminationAtXZ({ 14.5f, 0.0f });
    EXPECT_TRUE(brazierRim.IsInSearingRim());
    EXPECT_EQ(brazierRim.DominantSafeSource, brazier);

    // Parented Critical_HeroTorch resolves via Transform world position & supersedes brazier for normalized rim
    auto* carrier = scene.CreateGameObject("TorchCarrier");
    carrier->GetTransform()->position = { 20.0f, 0.0f, 0.0f };
    auto* heroTorch = scene.CreateGameObject("ChildTorch");
    heroTorch->GetTransform()->position = { 2.0f, 0.0f, 0.0f }; // World X = 22.0
    heroTorch->GetTransform()->SetParent(carrier->GetTransform(), false);
    auto* heroPl = heroTorch->AddComponent<Engine::PointLightComponent>();
    heroPl->Semantic = Engine::LightSemantic::SafeLifeline;
    heroPl->Priority = Engine::LightPriority::Critical_HeroTorch;
    heroPl->Radius = 4.0f;
    heroPl->Intensity = 2.5f;

    const Engine::IlluminationSample heroOverlap = scene.EvaluateIlluminationAtXZ({ 18.4f, 0.0f });
    EXPECT_NEAR(heroOverlap.PrimaryTorchNormalizedDist, 3.6f / 4.0f, 1e-4f);
    EXPECT_TRUE(heroOverlap.IsInSearingRim());
    EXPECT_EQ(heroOverlap.DominantSafeSource, heroTorch);

    // Additive overlapping SafeLifeline sources + DominantSafeSource tie/winner selection
    const Engine::IlluminationSample overlapCenter = scene.EvaluateIlluminationAtXZ({ 13.0f, 0.0f });
    EXPECT_EQ(overlapCenter.DominantSafeSource, brazier);

    // Inactive & extinguished lights contribute nothing
    heroTorch->SetActive(false);
    const Engine::IlluminationSample afterDeactivate = scene.EvaluateIlluminationAtXZ({ 22.0f, 0.0f });
    EXPECT_FALSE(afterDeactivate.IsInSafeLight());
    EXPECT_EQ(afterDeactivate.DominantSafeSource, nullptr);

    // Optional LGT-01 / PHY-05 line-of-light occlusion blocks brazier behind an Environment stone wall
    // (while brazier's own Environment BoxCollider2D does not self-occlude unblocked side)
    auto* wall = scene.CreateGameObject("StoneWall");
    wall->GetTransform()->position = { 12.0f, 0.0f, 0.0f };
    auto* wallCol = wall->AddComponent<Engine::BoxCollider2D>();
    wallCol->CategoryBits = Engine::PhysicsLayer::Environment;
    wallCol->size = { 0.8f, 6.0f };

    Engine::IlluminationQueryOptions lineOfLightOpts;
    lineOfLightOpts.CheckLineOfLight = true;

    const Engine::IlluminationSample unoccludedSide = scene.EvaluateIlluminationDetailedXZ({ 8.5f, 0.0f }, lineOfLightOpts);
    EXPECT_TRUE(unoccludedSide.IsInSafeLight());
    EXPECT_EQ(unoccludedSide.DominantSafeSource, brazier);

    const Engine::IlluminationSample occludedSide = scene.EvaluateIlluminationDetailedXZ({ 13.5f, 0.0f }, lineOfLightOpts);
    EXPECT_FALSE(occludedSide.IsInSafeLight());
    EXPECT_FALSE(occludedSide.IsInSearingRim());
    EXPECT_FLOAT_EQ(occludedSide.SafeIntensity, 0.0f);
    EXPECT_EQ(occludedSide.DominantSafeSource, nullptr);
}

TEST(IlluminationQueryTest, DisabledLightOccludedSearingRimAndParentColliderNoSelfOcclusion) {
    Engine::Scene scene("LightOcclusionAndHierarchyTest");

    // Parent Hero with Environment collider and child TorchFlame light
    auto* hero = scene.CreateGameObject("Hero");
    hero->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    auto* heroCol = hero->AddComponent<Engine::CircleCollider2D>();
    heroCol->Radius = 0.5f;
    heroCol->CategoryBits = Engine::PhysicsLayer::Environment;

    auto* torch = scene.CreateGameObject("TorchFlame");
    torch->GetTransform()->SetParent(hero->GetTransform(), false);
    auto* torchPl = torch->AddComponent<Engine::PointLightComponent>();
    torchPl->Semantic = Engine::LightSemantic::SafeLifeline;
    torchPl->Priority = Engine::LightPriority::Critical_HeroTorch;
    torchPl->Radius = 5.0f;
    torchPl->Intensity = 2.0f;

    Engine::IlluminationQueryOptions opts;
    opts.CheckLineOfLight = true;

    // Unblocked point on searing rim (normDist = 4.5 / 5.0 = 0.90) and inner safe point (2.0 / 5.0 = 0.40) must not be self-occluded by parent Hero collider
    const Engine::IlluminationSample unoccludedSafe = scene.EvaluateIlluminationDetailedXZ({ 2.0f, 0.0f }, opts);
    EXPECT_TRUE(unoccludedSafe.IsInSafeLight());
    const Engine::IlluminationSample unoccludedRim = scene.EvaluateIlluminationDetailedXZ({ 4.5f, 0.0f }, opts);
    EXPECT_TRUE(unoccludedRim.IsInSearingRim());
    EXPECT_GT(unoccludedRim.SafeIntensity, 0.0f);

    // Place a solid wall between torch (0,0) and searing rim query point (-4.5, 0)
    auto* wall = scene.CreateGameObject("Wall");
    wall->GetTransform()->position = { -2.0f, 0.0f, 0.0f };
    auto* wallCol = wall->AddComponent<Engine::BoxCollider2D>();
    wallCol->size = { 0.5f, 4.0f };
    wallCol->CategoryBits = Engine::PhysicsLayer::Environment;

    const Engine::IlluminationSample occludedRim = scene.EvaluateIlluminationDetailedXZ({ -4.5f, 0.0f }, opts);
    EXPECT_FALSE(occludedRim.IsInSafeLight());
    EXPECT_FALSE(occludedRim.IsInSearingRim());
    EXPECT_FLOAT_EQ(occludedRim.PrimaryTorchNormalizedDist, 999.0f);

    // Disabling PointLightComponent must exclude light even on unoccluded side
    torchPl->SetEnabled(false);
    const Engine::IlluminationSample disabledSample = scene.EvaluateIlluminationDetailedXZ({ 2.0f, 0.0f }, opts);
    EXPECT_FALSE(disabledSample.IsInSafeLight());
    EXPECT_FALSE(disabledSample.IsInSearingRim());
    EXPECT_FLOAT_EQ(disabledSample.SafeIntensity, 0.0f);
    EXPECT_FLOAT_EQ(disabledSample.PrimaryTorchNormalizedDist, 999.0f);
}

TEST(PointLightUploadTest, PointLightBlockUploadsDeduplicated) {
    Engine::Renderer::Init();
    Engine::Renderer::ResetPointLightUploadCount();

    Engine::SceneLightingData lighting;
    lighting.LightingActive = true;
    lighting.PointLightCount = 2;
    lighting.PointLights[0].PositionAndRadius = { 1.0f, 2.0f, 3.0f, 5.0f };
    lighting.PointLights[0].ColorAndIntensity = { 1.0f, 0.9f, 0.8f, 2.0f };
    lighting.PointLights[0].Params = { 1.0f, 0.0f, 0.1f, 0.005f };
    lighting.PointLights[1].PositionAndRadius = { 10.0f, 0.0f, 5.0f, 8.0f };
    lighting.PointLights[1].ColorAndIntensity = { 0.2f, 0.5f, 1.0f, 1.5f };
    lighting.PointLights[1].Params = { 1.0f, 0.0f, 0.1f, 0.005f };

    // Initial upload
    Engine::Renderer::UploadPointLights(&lighting);
    EXPECT_EQ(Engine::Renderer::GetPointLightUploadCount(), 1u);

    // Redundant upload with identical light data should be skipped
    Engine::Renderer::UploadPointLights(&lighting);
    EXPECT_EQ(Engine::Renderer::GetPointLightUploadCount(), 1u);

    // Another redundant call
    Engine::Renderer::UploadPointLights(&lighting);
    EXPECT_EQ(Engine::Renderer::GetPointLightUploadCount(), 1u);

    // Modifying light position triggers an upload
    lighting.PointLights[0].PositionAndRadius.x += 1.0f;
    Engine::Renderer::UploadPointLights(&lighting);
    EXPECT_EQ(Engine::Renderer::GetPointLightUploadCount(), 2u);

    // Calling again with modified data skips
    Engine::Renderer::UploadPointLights(&lighting);
    EXPECT_EQ(Engine::Renderer::GetPointLightUploadCount(), 2u);

    Engine::Renderer::Shutdown();
}

TEST(LightingTests, LightQuerySystemScalesWithLightCountNotEntityCount) {
    auto measureQueryMs = [](int nonLightEntityCount) -> std::pair<double, size_t> {
        Engine::Scene scene("LightBenchScene");
        for (int i = 0; i < nonLightEntityCount; ++i) {
            auto* prop = scene.CreateGameObject("Prop_" + std::to_string(i));
            prop->GetTransform()->position = { static_cast<float>(i % 50), 0.0f, static_cast<float>(i / 50) };
        }
        for (int i = 0; i < 8; ++i) {
            auto* lightGo = scene.CreateGameObject("Light_" + std::to_string(i));
            lightGo->GetTransform()->position = { static_cast<float>(i) * 2.0f, 0.0f, 0.0f };
            auto* pl = lightGo->AddComponent<Engine::PointLightComponent>();
            pl->Radius = 6.0f;
            pl->Intensity = 1.5f;
            pl->Semantic = Engine::LightSemantic::SafeLifeline;
        }
        const size_t lightCount = scene.GetPointLightEntities().size();

        // Warmup query
        volatile float sink = 0.0f;
        sink += scene.EvaluateIlluminationAtXZ({ 1.0f, 0.0f }).SafeIntensity;

        const auto start = std::chrono::steady_clock::now();
        for (int q = 0; q < 100; ++q) {
            const float x = static_cast<float>(q % 16);
            sink += scene.EvaluateIlluminationAtXZ({ x, 0.5f }).SafeIntensity;
        }
        const auto elapsedNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - start).count();
        EXPECT_GT(sink, 0.0f);
        return { static_cast<double>(elapsedNs) * 1e-6, lightCount };
    };

    const auto [baselineMs, baselineLights] = measureQueryMs(0);
    const auto [withPropsMs, withPropsLights] = measureQueryMs(1000);

    ASSERT_EQ(baselineLights, 8u);
    ASSERT_EQ(withPropsLights, 8u);
#ifdef NDEBUG
    EXPECT_LT(withPropsMs, 2.0);
    EXPECT_LE(withPropsMs, std::max(baselineMs * 3.0, 0.25));
#else
    EXPECT_LT(withPropsMs, 5.0);
    EXPECT_LE(withPropsMs, std::max(baselineMs * 4.0, 1.0));
#endif
}

TEST(LightingTests, SmoothstepAttenuationRejectsNaNAndQueryIgnoresNaNLight) {
    const float nanVal = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FLOAT_EQ(Engine::PointLightComponent::EvaluateSmoothstepAttenuation(nanVal, 5.0f, 1.0f), 0.0f);
    EXPECT_FLOAT_EQ(Engine::PointLightComponent::EvaluateSmoothstepAttenuation(1.0f, nanVal, 1.0f), 0.0f);
    EXPECT_FLOAT_EQ(Engine::PointLightComponent::EvaluateSmoothstepAttenuation(1.0f, 5.0f, nanVal), 0.0f);

    Engine::Scene scene("NaNLightScene");
    auto* badLight = scene.CreateGameObject("NaNLight");
    badLight->GetTransform()->position = { nanVal, 0.0f, 0.0f };
    auto* pl = badLight->AddComponent<Engine::PointLightComponent>();
    pl->Semantic = Engine::LightSemantic::SafeLifeline;
    pl->Radius = 10.0f;
    pl->Intensity = 2.0f;

    const auto sample = scene.EvaluateIlluminationAtXZ({ 0.0f, 0.0f });
    EXPECT_FLOAT_EQ(sample.SafeIntensity, 0.0f);
    EXPECT_EQ(sample.DominantSafeSource, nullptr);
}

TEST(LightingTests, HeadlessSceneRendererSilhouettePassDoesNotCrash) {
    Engine::Scene scene("HeadlessSilhouetteScene");
    auto* camGo = scene.CreateGameObject("Cam");
    camGo->AddComponent<Engine::CameraComponent>();

    auto* prop = scene.CreateGameObject("SilhouetteProp");
    auto* sr = prop->AddComponent<Engine::SpriteRenderer>();
    sr->SetRenderSilhouette(true);

    Engine::SceneRenderer renderer;
    renderer.Render(scene);
    SUCCEED();
}

TEST(LightingTests, InactivePooledLightUnregistersAndPackedSnapshotQueriesWork) {
    Engine::Scene scene("LightRegistryAndSnapshotScene");
    auto* lightGo = scene.CreateGameObject("PooledBrazierLight");
    lightGo->GetTransform()->position = { 4.0f, 0.0f, 4.0f };
    auto* pl = lightGo->AddComponent<Engine::PointLightComponent>();
    pl->Semantic = Engine::LightSemantic::SafeLifeline;
    pl->Radius = 6.0f;
    pl->Intensity = 2.0f;
    pl->Flicker = false;

    EXPECT_EQ(scene.GetPointLightEntities().size(), 1u);

    // Deactivating (e.g. returning to pool) unregisters from PointLightEntities and contributes 0 illumination
    lightGo->SetActive(false);
    EXPECT_EQ(scene.GetPointLightEntities().size(), 0u);
    scene.Update(1.0f / 60.0f);
    EXPECT_TRUE(scene.HasValidLightSnapshot());
    EXPECT_EQ(scene.GetPackedLights().size(), 0u);
    EXPECT_FLOAT_EQ(scene.EvaluateIlluminationAtXZ({ 4.0f, 4.0f }).SafeIntensity, 0.0f);

    // Re-activating re-registers and populates the 4m packed spatial snapshot on Update
    lightGo->SetActive(true);
    EXPECT_EQ(scene.GetPointLightEntities().size(), 1u);
    scene.Update(1.0f / 60.0f);
    EXPECT_TRUE(scene.HasValidLightSnapshot());
    EXPECT_EQ(scene.GetPackedLights().size(), 1u);

    const auto inRange = scene.EvaluateIlluminationAtXZ({ 4.0f, 4.0f });
    EXPECT_GT(inRange.SafeIntensity, 1.9f);
    EXPECT_EQ(inRange.DominantSafeSource, lightGo);

    const auto outOfRange = scene.EvaluateIlluminationAtXZ({ 20.0f, 20.0f });
    EXPECT_FLOAT_EQ(outOfRange.SafeIntensity, 0.0f);
    EXPECT_EQ(outOfRange.DominantSafeSource, nullptr);
}

} // namespace

