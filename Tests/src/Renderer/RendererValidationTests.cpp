#include <gtest/gtest.h>
#include "Engine/Renderer/RHI/Buffer.h"
#include "Engine/Renderer/RHI/Framebuffer.h"
#include "Engine/Renderer/PostProcessor.h"
#include "Engine/Renderer/Renderer2D.h"
#include "Engine/Renderer/SpriteRenderer.h"
#include "Engine/Renderer/Cameras/PerspectiveCamera.h"
#include "Engine/Renderer/RHI/Shader.h"
#include "Engine/Renderer/Textures/Texture.h"
#include "Engine/Renderer/Textures/Texture2DArray.h"
#include "Engine/Renderer/RHI/VertexArray.h"
#include "Engine/Renderer/RHI/IndexBuffer.h"
#include "Engine/Renderer/RHI/Renderer.h"
#include "Engine/Renderer/SceneLighting.h"
#include "Engine/Renderer/SceneRenderer.h"
#include "Engine/Renderer/Shadows/ShadowMap.h"
#include "Engine/Renderer/Shadows/TorchShadowMap.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponents.h"
#include "Engine/Scene/Components/WindComponent.h"
#include "Engine/Scene/Components/PostProcessComponent.h"
#include "Engine/Core/Assets/ResourceManager.h"
#include "Engine/Utils/Logger.h"
#include <glad/glad.h>
#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <vector>

namespace {

TEST(RendererValidationTest, InvalidShaderSuppressesUniformLogSpamAndHandlesEmptyTypeTag) {
    Engine::Logger::Init();
    Engine::Logger::ClearLogs();

    // Empty #type\n and #type   \n should not underflow PreProcess substr lengths or crash
    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "engine_shader_preprocess_test";
    std::error_code ec;
    std::filesystem::create_directories(tempDir, ec);
    const std::filesystem::path badShaderPath = tempDir / "empty_type.glsl";
    {
        std::ofstream out(badShaderPath);
        out << "#type\nvoid main() {}\n#type   \nvoid main() {}\n";
    }

    Engine::Shader badShader(badShaderPath.string());
    EXPECT_FALSE(badShader.IsValid());
    EXPECT_EQ(badShader.GetRendererID(), 0u);

    Engine::Logger::ClearLogs();
    EXPECT_EQ(badShader.GetUniformLocation("u_ViewProjection"), -1);
    EXPECT_FALSE(badShader.HasUniform("u_Color"));
    badShader.SetInt("u_Texture", 0);
    badShader.SetFloat("u_Time", 1.0f);
    badShader.SetMat4("u_Transform", glm::mat4(1.0f));

    // Must not flood logs with "Shader ID 0: Uniform ... not found or unused"
    for (const auto& entry : Engine::Logger::GetRecentLogs()) {
        EXPECT_EQ(entry.Message.find("Shader ID 0: Uniform"), std::string::npos) << entry.Message;
    }

    std::filesystem::remove_all(tempDir, ec);
}

TEST(RendererValidationTest, Texture2DArrayMoveZeroesDimensionsAndPreventsMovedFromOOBWrite) {
    Engine::Texture2DArray src(8, 8, 4, true, true);
    EXPECT_EQ(src.GetLayers(), 4u);

    Engine::Texture2DArray dst(std::move(src));
    EXPECT_EQ(dst.GetLayers(), 4u);
    EXPECT_EQ(src.GetLayers(), 0u);
    EXPECT_EQ(src.GetWidth(), 0u);
    EXPECT_EQ(src.GetHeight(), 0u);

    const std::vector<uint8_t> pixels(8u * 8u * 4u, 255u);
    // Invoking SetLayerData on moved-from Texture2DArray must safely no-op without OOB write
    src.SetLayerData(0, pixels.data(), false);
    src.SetLayerData(3, pixels.data(), false);
    EXPECT_FALSE(src.HasUploadedLayer(0));
    EXPECT_FALSE(src.HasUploadedLayer(3));

    Engine::Texture2DArray reassigned(4, 4, 2, true, true);
    reassigned = std::move(dst);
    EXPECT_EQ(reassigned.GetLayers(), 4u);
    EXPECT_EQ(dst.GetLayers(), 0u);
    dst.SetLayerData(0, pixels.data(), false);
    EXPECT_FALSE(dst.HasUploadedLayer(0));
}

TEST(RendererValidationTest, ZeroDimensionTextureAndFramebufferDoNotReportValidOrLoaded) {
    const uint32_t dummyPixel = 0xFFFFFFFFu;
    Engine::Texture zeroTex(0, 0, &dummyPixel, false, false);
    EXPECT_FALSE(zeroTex.IsLoaded());
    EXPECT_EQ(zeroTex.GetRendererID(), 0u);

    // Non-zero dimensions in headless mode (no active GL context) should also leave IsLoaded() false
    Engine::Texture headlessTex(4, 4, &dummyPixel, false, false);
    EXPECT_FALSE(headlessTex.IsLoaded());
    EXPECT_EQ(headlessTex.GetRendererID(), 0u);

    Engine::FramebufferSpecification zeroSpec;
    zeroSpec.Width = 0;
    zeroSpec.Height = 0;
    Engine::Framebuffer fbo(zeroSpec);
    EXPECT_EQ(fbo.GetColorAttachmentRendererID(), 0u);
    EXPECT_EQ(fbo.GetSpecification().Width, 0u);
    fbo.Resize(0, 128);
    fbo.Resize(128, 0);
    fbo.Bind();
    fbo.Unbind();
}

TEST(RendererValidationTest, VertexArrayAccumulatesAttributeIndicesAndHandlesNullIndexBuffer) {
    Engine::VertexArray vao;

    auto vbo0 = std::make_shared<Engine::VertexBuffer>(static_cast<uint32_t>(sizeof(float) * 4));
    vbo0->SetLayout({
        { Engine::ShaderDataType::Float3, "a_Position" },
        { Engine::ShaderDataType::Int,    "a_EntityID" }
    });

    auto vbo1 = std::make_shared<Engine::VertexBuffer>(static_cast<uint32_t>(sizeof(float) * 18));
    vbo1->SetLayout({
        { Engine::ShaderDataType::Float2, "a_TexCoord" },
        { Engine::ShaderDataType::Mat4,   "a_InstanceTransform" }
    });

    vao.AddVertexBuffer(vbo0);
    EXPECT_EQ(vao.GetAttributeCount(), 2u);

    vao.AddVertexBuffer(vbo1);
    // 2 (Float3 + Int) + 1 (Float2) + 4 (Mat4 columns) = 7 cumulative attribute slots
    EXPECT_EQ(vao.GetAttributeCount(), 7u);
    EXPECT_EQ(vao.GetVertexBuffers().size(), 2u);

    vao.SetIndexBuffer(nullptr);
    EXPECT_EQ(vao.GetIndexBuffer(), nullptr);
}

TEST(RendererValidationTest, Renderer2DAndPostProcessorUninitializedSafetyGuards) {
    Engine::Renderer2D::Shutdown();
    // DrawQuad forwards directly into SubmitQuad; EndScene calls Flush()
    Engine::Renderer2D::DrawQuad(glm::mat4(1.0f), glm::vec4(1.0f));
    Engine::Renderer2D::EndScene();

    Engine::PostProcessor::Shutdown();
    EXPECT_FALSE(Engine::PostProcessor::IsValid());
}

TEST(RendererValidationTest, ShaderDataTypeBoolDoesNotMapToInvalidGLBool) {
    Engine::VertexArray vao;
    auto vbo = std::make_shared<Engine::VertexBuffer>(static_cast<uint32_t>(sizeof(uint8_t) * 4));
    vbo->SetLayout({
        { Engine::ShaderDataType::Bool, "a_ActiveFlag" }
    });
    // AddVertexBuffer internally processes ShaderDataType::Bool
    vao.AddVertexBuffer(vbo);
    EXPECT_EQ(vao.GetAttributeCount(), 1u);
}

TEST(RendererValidationTest, HeadlessRendererAPICallsDoNotCrash) {
    // These methods should have null guards for glad_gl* function pointers
    Engine::Renderer::SetViewport(0, 0, 1920, 1080);
    Engine::Renderer::SetDepthTest(true);
    Engine::Renderer::SetDepthTest(false);
    Engine::Renderer::SetDepthMask(true);
    Engine::Renderer::SetDepthMask(false);
    Engine::Renderer::SetPolygonOffset(true, 1.0f, 1.0f);
    Engine::Renderer::SetPolygonOffset(false, 0.0f, 0.0f);
    Engine::Renderer::SetClearColor({ 0.1f, 0.2f, 0.3f, 1.0f });
    Engine::Renderer::Clear();

    // DrawIndexed with null vertex array or null index buffer must safely return
    Engine::Renderer::DrawIndexed(nullptr, 0);

    auto vao = std::make_shared<Engine::VertexArray>();
    Engine::Renderer::DrawIndexed(vao, 0); // null index buffer, zero index count
}

TEST(RendererValidationTest, IndexBufferCreationPreservesBoundVAOAndIndexBuffer) {
    auto vaoA = std::make_shared<Engine::VertexArray>();
    const uint32_t indicesA[3] = { 0, 1, 2 };
    auto ibA = std::make_shared<Engine::IndexBuffer>(indicesA, 3);
    vaoA->SetIndexBuffer(ibA);

    vaoA->Bind();
    EXPECT_EQ(vaoA->GetIndexBuffer(), ibA);

    // Construct an unrelated IndexBuffer B while vaoA is bound
    const uint32_t indicesB[6] = { 0, 1, 2, 2, 3, 0 };
    auto ibB = std::make_shared<Engine::IndexBuffer>(indicesB, 6);

    // VAO A's bound index buffer pointer must not be clobbered
    EXPECT_EQ(vaoA->GetIndexBuffer(), ibA);
    EXPECT_EQ(ibB->GetCount(), 6u);

    ibB->Unbind();
    EXPECT_EQ(vaoA->GetIndexBuffer(), ibA);
    vaoA->Unbind();
}

TEST(RendererValidationTest, HeadlessRenderer2DBeginSceneDrawAndFlushDoesNotCrash) {
    Engine::Renderer2D::Init();
    Engine::Renderer2D::ResetStats();

    Engine::PerspectiveCamera cam(32.0f, 16.0f / 9.0f, 0.1f, 250.0f);
    Engine::Renderer2D::BeginScene(cam, true, 0.1f);
    Engine::Renderer2D::DrawQuad(glm::mat4(1.0f), { 1.0f, 0.5f, 0.25f, 1.0f });
    Engine::Renderer2D::EndScene();

    const auto stats = Engine::Renderer2D::GetStats();
    EXPECT_EQ(stats.QuadCount, 1u);
    EXPECT_GE(stats.DrawCalls, 1u);

    Engine::Renderer2D::Shutdown();
}

TEST(RendererValidationTest, SceneUBOStd140LayoutMatchesGLSL) {
    EXPECT_EQ(sizeof(Engine::SceneUBOBlock), 448u);
    EXPECT_EQ(offsetof(Engine::SceneUBOBlock, LightSpaceMatrix), 0u);
    EXPECT_EQ(offsetof(Engine::SceneUBOBlock, TorchLightMatrices), 64u);
    EXPECT_EQ(offsetof(Engine::SceneUBOBlock, SunDirIntensity), 320u);
    EXPECT_EQ(offsetof(Engine::SceneUBOBlock, SunColorShadowTexel), 336u);
    EXPECT_EQ(offsetof(Engine::SceneUBOBlock, AmbientColorIntensity), 352u);
    EXPECT_EQ(offsetof(Engine::SceneUBOBlock, ShadowParams), 368u);
    EXPECT_EQ(offsetof(Engine::SceneUBOBlock, TorchShadowPosRadius), 384u);
    EXPECT_EQ(offsetof(Engine::SceneUBOBlock, TorchShadowParams), 400u);
    EXPECT_EQ(offsetof(Engine::SceneUBOBlock, WindParamsA), 416u);
    EXPECT_EQ(offsetof(Engine::SceneUBOBlock, WindParamsB), 432u);
}

TEST(RendererValidationTest, LiveGLStateCacheSceneUBODedupFramebufferRBOAndPostProcessorR11G11B10F) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        GTEST_SKIP() << "No video subsystem available for live GL cache test.";
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_Window* window = SDL_CreateWindow("GLCacheValidation", 128, 128, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!window) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        GTEST_SKIP() << "Could not create hidden OpenGL window.";
    }
    SDL_GLContext context = SDL_GL_CreateContext(window);
    if (!context || !gladLoadGLLoader((GLADloadproc)SDL_GL_GetProcAddress)) {
        if (context) SDL_GL_DestroyContext(context);
        SDL_DestroyWindow(window);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        GTEST_SKIP() << "Could not initialize GLAD OpenGL context.";
    }

    Engine::ResourceManager::DiscoverAssetRoot("Sandbox");
    Engine::Renderer::Init();
    Engine::Renderer2D::Init();
    Engine::ShadowMap::Init(256);
    Engine::TorchShadowMap::Init(128);
    Engine::PostProcessor::Init();

    // 1. Verify CPU-side GL state cache synchronizes accurately with actual GL driver state
    Engine::Renderer::SetViewport(4, 8, 96, 80);
    Engine::Renderer::SetScissorTest(true);
    Engine::Renderer::SetScissorBox(4, 8, 96, 80);
    Engine::Renderer::SetDepthTest(false);
    Engine::Renderer::SetDepthMask(false);
    Engine::Renderer::SetBlend(true);
    Engine::Renderer::SetBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ZERO);
    Engine::Renderer::SetUnpackAlignment(1);

    GLint vp[4] = {};
    GLint sc[4] = {};
    GLint unpack = 0;
    GLboolean depthMask = GL_TRUE;
    GLint srcRGB = 0, dstRGB = 0, srcA = 0, dstA = 0;
    glGetIntegerv(GL_VIEWPORT, vp);
    glGetIntegerv(GL_SCISSOR_BOX, sc);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpack);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    glGetIntegerv(GL_BLEND_SRC_RGB, &srcRGB);
    glGetIntegerv(GL_BLEND_DST_RGB, &dstRGB);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &srcA);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &dstA);

    EXPECT_EQ(vp[0], 4);
    EXPECT_EQ(vp[1], 8);
    EXPECT_EQ(vp[2], 96);
    EXPECT_EQ(vp[3], 80);
    EXPECT_EQ(sc[0], 4);
    EXPECT_EQ(sc[2], 96);
    EXPECT_EQ(unpack, 1);
    EXPECT_EQ(glIsEnabled(GL_SCISSOR_TEST), GL_TRUE);
    EXPECT_EQ(glIsEnabled(GL_DEPTH_TEST), GL_FALSE);
    EXPECT_EQ(depthMask, GL_FALSE);
    EXPECT_EQ(srcRGB, GL_ONE);
    EXPECT_EQ(dstRGB, GL_ONE_MINUS_SRC_ALPHA);
    EXPECT_EQ(srcA, GL_ONE);
    EXPECT_EQ(dstA, GL_ZERO);

    // 2. Verify Framebuffer attaches depth/stencil as GL_RENDERBUFFER
    {
        Engine::Framebuffer fbo({ 128, 128 });
        fbo.Bind();
        GLint depthAttachType = 0;
        glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,
                                              GL_DEPTH_STENCIL_ATTACHMENT,
                                              GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,
                                              &depthAttachType);
        EXPECT_EQ(depthAttachType, GL_RENDERBUFFER);
        fbo.Unbind();
    }

    // 3. Verify SceneUBO deduplication and full SceneRenderer + PostProcessor (GL_R11F_G11F_B10F) frame
    Engine::Renderer::RestoreBaselineState();
    Engine::Renderer::ResetSceneUBOUploadCount();
    Engine::Renderer::SetViewport(0, 0, 128, 128);

    Engine::SceneLightingData lighting;
    lighting.LightingActive = true;
    lighting.SunIntensity = 0.8f;
    Engine::SceneWindData wind;
    wind.WindActive = true;
    wind.TimeSeconds = 1.25f;

    Engine::Renderer::UploadSceneUBO(&lighting, &wind);
    EXPECT_EQ(Engine::Renderer::GetSceneUBOUploadCount(), 1u);
    Engine::Renderer::UploadSceneUBO(&lighting, &wind);
    EXPECT_EQ(Engine::Renderer::GetSceneUBOUploadCount(), 1u); // memcmp dedup skipped duplicate upload

    if (Engine::PostProcessor::IsValid()) {
        Engine::PostProcessor::BeginHDRScene(128, 128, { 0.1f, 0.1f, 0.15f });
        GLint hdrTexID = 0;
        glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,
                                              GL_COLOR_ATTACHMENT0,
                                              GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,
                                              &hdrTexID);
        ASSERT_NE(hdrTexID, 0);
        GLint prevTex0 = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex0);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(hdrTexID));
        GLint hdrInternalFormat = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &hdrInternalFormat);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTex0));
        EXPECT_EQ(hdrInternalFormat, GL_R11F_G11F_B10F);

        Engine::PostProcessComponent pp;
        pp.BloomEnabled = true;
        Engine::PostProcessor::EndHDRAndComposite(pp);

        // Outer FBO=0 and viewport restored without glGet*
        EXPECT_EQ(Engine::Renderer::GetBoundFramebuffer(), 0u);
        const auto restoredVP = Engine::Renderer::GetViewport();
        EXPECT_EQ(restoredVP[2], 128);
        EXPECT_EQ(restoredVP[3], 128);
    }

    // Also verify empty Scene render (tests guarded RenderPassGroundPlane / RenderPassParticles + SceneUBO)
    Engine::Scene scene("Perf10EmptyScene");
    auto* camGO = scene.CreateGameObject("MainCamera");
    camGO->AddComponent<Engine::CameraComponent>();
    auto* lightGO = scene.CreateGameObject("Sun");
    lightGO->AddComponent<Engine::DirectionalLightComponent>();

    Engine::SceneRenderer sceneRenderer;
    sceneRenderer.OnViewportResize(scene, 128, 128);
    Engine::Renderer::ResetSceneUBOUploadCount();
    sceneRenderer.Render(scene);
    EXPECT_LE(Engine::Renderer::GetSceneUBOUploadCount(), 1u);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);

    Engine::PostProcessor::Shutdown();
    Engine::TorchShadowMap::Shutdown();
    Engine::ShadowMap::Shutdown();
    Engine::Renderer2D::Shutdown();
    Engine::Renderer::Shutdown();

    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

TEST(RendererValidationTest, RestoreBaselineStateUnbindsAllUnitsAndSyncsWindSceneUBO) {
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        GTEST_SKIP() << "SDL video subsystem unavailable in headless environment";
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);

    SDL_Window* window = SDL_CreateWindow("Pass3RendererValidation", 128, 128, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!window) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        GTEST_SKIP() << "OpenGL hidden window creation unavailable";
    }

    SDL_GLContext context = SDL_GL_CreateContext(window);
    if (!context) {
        SDL_DestroyWindow(window);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        GTEST_SKIP() << "OpenGL 4.1 context unavailable";
    }

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(SDL_GL_GetProcAddress))) {
        SDL_GL_DestroyContext(context);
        SDL_DestroyWindow(window);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        GTEST_SKIP() << "GLAD loader failed";
    }

    Engine::Renderer::Init();
    Engine::Renderer2D::Init();
    Engine::ShadowMap::Init(128);
    Engine::TorchShadowMap::Init(128);
    Engine::PostProcessor::Init();

    // Clear any prior GL error state
    while (glGetError() != GL_NO_ERROR) {}

    // Bind dummy textures onto multiple texture units (including > unit 0)
    GLuint dummy2D = 0;
    GLuint dummyArr = 0;
    glGenTextures(1, &dummy2D);
    glGenTextures(1, &dummyArr);

    GLint maxUnits = 0;
    glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &maxUnits);
    const int highUnit = (maxUnits > 5) ? 5 : ((maxUnits > 1) ? 1 : 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, dummy2D);
    glBindTexture(GL_TEXTURE_2D_ARRAY, dummyArr);

    if (highUnit > 1) {
        glActiveTexture(GL_TEXTURE0 + highUnit);
        glBindTexture(GL_TEXTURE_2D, dummy2D);
        glBindTexture(GL_TEXTURE_2D_ARRAY, dummyArr);
    }

    // Leave active unit away from GL_TEXTURE0 to confirm full baseline restoration
    glActiveTexture(GL_TEXTURE1);
    Engine::Renderer::RestoreBaselineState();

    GLint activeUnit = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeUnit);
    EXPECT_EQ(activeUnit, GL_TEXTURE0);

    for (int u : { 0, 1, highUnit }) {
        glActiveTexture(GL_TEXTURE0 + u);
        GLint bound2D = -1;
        GLint boundArr = -1;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound2D);
        glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &boundArr);
        EXPECT_EQ(bound2D, 0);
        EXPECT_EQ(boundArr, 0);
    }
    glActiveTexture(GL_TEXTURE0);
    glDeleteTextures(1, &dummy2D);
    glDeleteTextures(1, &dummyArr);

    // Verify UploadSceneUBO preserves active wind across internal null-wind BeginScene passes
    Engine::PerspectiveCamera cam(45.0f, 1.0f, 0.1f, 100.0f);
    Engine::SceneLightingData lit{};
    lit.LightingActive = true;
    lit.SunIntensity = 1.0f;
    Engine::SceneWindData activeWind{};
    activeWind.WindActive = true;
    activeWind.Strength = 0.45f;
    activeWind.Speed = 3.0f;
    activeWind.TimeSeconds = 1.5f;

    Engine::Renderer::ResetSceneUBOUploadCount();
    Engine::Renderer::UploadSceneUBO(&lit, &activeWind);
    EXPECT_EQ(Engine::Renderer::GetSceneUBOUploadCount(), 1u);

    // Internal lighting-only BeginScene(..., &lit) with wind == nullptr MUST preserve synced wind (0 extra uploads)
    Engine::Renderer2D::BeginScene(cam, lit);
    Engine::Renderer2D::EndScene();
    EXPECT_EQ(Engine::Renderer::GetSceneUBOUploadCount(), 1u);

    // Full SceneRenderer pass with active WindComponent stays cleanly within upload budget and zero GL errors
    Engine::Scene scene("Pass3WindSyncScene");
    auto* camGO = scene.CreateGameObject("MainCamera");
    camGO->AddComponent<Engine::CameraComponent>();
    auto* lightGO = scene.CreateGameObject("Sun");
    lightGO->AddComponent<Engine::DirectionalLightComponent>();
    auto* windGO = scene.CreateGameObject("WindController");
    auto* windComp = windGO->AddComponent<Engine::WindComponent>();
    windComp->Enabled = true;
    windComp->Strength = 0.45f;
    windComp->Speed = 3.0f;

    // Add shadow-casting standees with distinct textures + torch shadow caster to exercise indirect shadow sort
    const uint8_t pxA[4] = { 255, 255, 255, 255 };
    const uint8_t pxB[4] = { 128, 255, 128, 255 };
    auto texA = std::make_shared<Engine::Texture>(1u, 1u, pxA, false, false);
    auto texB = std::make_shared<Engine::Texture>(1u, 1u, pxB, false, false);
    for (int i = 0; i < 4; ++i) {
        auto* caster = scene.CreateGameObject("ShadowCaster_" + std::to_string(i));
        caster->GetTransform()->position = { static_cast<float>(i) - 1.5f, 0.0f, -2.0f };
        auto* sr = caster->AddComponent<Engine::SpriteRenderer>();
        sr->SetTexture((i % 2 == 0) ? texB : texA);
        sr->SetCastShadows(true);
    }
    auto* torchGO = scene.CreateGameObject("ShadowTorch");
    torchGO->GetTransform()->position = { 0.0f, 1.0f, -1.0f };
    auto* pl = torchGO->AddComponent<Engine::PointLightComponent>();
    pl->CastShadows = true;
    pl->Radius = 8.0f;
    pl->Intensity = 2.0f;

    Engine::SceneRenderer sceneRenderer;
    sceneRenderer.OnViewportResize(scene, 128, 128);
    Engine::Renderer::ResetSceneUBOUploadCount();
    sceneRenderer.Render(scene);
    EXPECT_LE(Engine::Renderer::GetSceneUBOUploadCount(), 2u);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);

    Engine::PostProcessor::Shutdown();
    Engine::TorchShadowMap::Shutdown();
    Engine::ShadowMap::Shutdown();
    Engine::Renderer2D::Shutdown();
    Engine::Renderer::Shutdown();

    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

} // namespace
