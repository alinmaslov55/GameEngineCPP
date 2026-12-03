#include "Engine/Audio/AudioManager.h"
#include "Engine/Core/Time.h"
#include "Engine/Physics/Components/PhysicsComponents.h"
#include "Engine/Renderer/SpriteRenderer.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponents.h"
#include "Engine/Scene/ECS/EntityTag.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/Prefab.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Serialization/SceneSerializer.h"
#include "Engine/Terrain/Streaming/TerrainChunkManager.h"
#include "Engine/Terrain/TerrainFireGrid.h"
#include "Engine/Terrain/Streaming/WorldBiomeGenerator.h"
#include "Engine/UI/MinimapFogSystem.h"
#include "Engine/Utils/Logger.h"

#include "Scripts/UI/AlphaHUDController.h"
#include "Scripts/Utils/AudioCueHelper.h"
#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Player/PlayerStatsComponent.h"
#include "Scripts/Combat/StatusEffectsComponent.h"
#include "Scripts/World/TorchComponent.h"
#include "Scripts/Enemies/WaveDirectorComponent.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {

struct BenchStats {
    std::string Name;
    size_t Iterations = 0;
    double MeanUs = 0.0;
    double P50Us = 0.0;
    double P95Us = 0.0;
    double P99Us = 0.0;
    double MinUs = 0.0;
    double MaxUs = 0.0;
    std::string Extra;
};

template <typename Fn>
BenchStats RunTimedSamples(std::string_view name, size_t warmupIters, size_t measureIters, Fn&& fn,
                           std::string extra = {}) {
    for (size_t i = 0; i < warmupIters; ++i) {
        fn(i);
    }

    std::vector<double> samplesUs;
    samplesUs.reserve(measureIters);
    double sumUs = 0.0;

    for (size_t i = 0; i < measureIters; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        fn(i);
        const auto t1 = std::chrono::steady_clock::now();
        const double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        samplesUs.push_back(us);
        sumUs += us;
    }

    std::sort(samplesUs.begin(), samplesUs.end());
    auto pct = [&](double q) -> double {
        if (samplesUs.empty()) return 0.0;
        const size_t idx = static_cast<size_t>(q * static_cast<double>(samplesUs.size() - 1));
        return samplesUs[std::min(idx, samplesUs.size() - 1)];
    };

    BenchStats out;
    out.Name = std::string(name);
    out.Iterations = measureIters;
    out.MeanUs = samplesUs.empty() ? 0.0 : (sumUs / static_cast<double>(samplesUs.size()));
    out.P50Us = pct(0.50);
    out.P95Us = pct(0.95);
    out.P99Us = pct(0.99);
    out.MinUs = samplesUs.empty() ? 0.0 : samplesUs.front();
    out.MaxUs = samplesUs.empty() ? 0.0 : samplesUs.back();
    out.Extra = std::move(extra);
    return out;
}

class BenchScript final : public Engine::Component {
public:
    volatile uint64_t Accum = 0;
    void Start() override { Accum += 1; }
    void Update(float dt) override { Accum += static_cast<uint64_t>(dt * 1000.0f); }
    void FixedUpdate(float fdt) override { Accum += static_cast<uint64_t>(fdt * 1000.0f); }
};

void PopulateTypicalAlphaScaleScene(Engine::Scene& scene, size_t staticProps = 5600, size_t activeEntities = 70) {
    auto* camGo = scene.CreateGameObject("MainCamera");
    camGo->AddComponent<Engine::CameraComponent>();

    for (size_t i = 0; i < staticProps; ++i) {
        auto* prop = scene.CreateGameObject("PooledProp");
        prop->SetPoolKey("pool_tree_blackwood");
        prop->AddComponent<Engine::SpriteRenderer>();
        prop->GetTransform()->position = { static_cast<float>(i % 100) * 1.5f, 0.0f, static_cast<float>(i / 100) * 1.5f };
    }

    for (size_t i = 0; i < activeEntities; ++i) {
        auto* actor = scene.CreateGameObject("Actor");
        actor->SetTag((i == 0) ? Engine::EntityTag::Player
                               : (i < 5 ? Engine::EntityTag::SafeZoneBrazier : Engine::EntityTag::Enemy));
        actor->AddComponent<Engine::SpriteRenderer>();
        actor->AddComponent<BenchScript>();
        if (i < 8) {
            auto* pl = actor->AddComponent<Engine::PointLightComponent>();
            pl->Semantic = Engine::LightSemantic::SafeLifeline;
            pl->Radius = 8.0f;
            pl->Intensity = 1.5f;
        }
    }
}

BenchStats BenchPlayModeClone() {
    auto srcScene = std::make_shared<Engine::Scene>("BenchCloneSrc");
    PopulateTypicalAlphaScaleScene(*srcScene, 5600, 70);

    size_t clonedEntities = 0;
    auto stats = RunTimedSamples("BM_PlayModeClone (PERF-01)", 2, 10, [&](size_t) {
        const nlohmann::json snapshot = Engine::SceneSerializer(srcScene).SerializeToJson();
        auto dst = std::make_shared<Engine::Scene>("BenchCloneDst");
        Engine::SceneSerializer(dst).DeserializeFromJson(snapshot);
        clonedEntities = dst->GetGameObjects().size();
    });
    stats.Extra = "cloned_entities=" + std::to_string(clonedEntities);
    return stats;
}

BenchStats BenchSceneUpdateStaticAndActive(size_t frames) {
    Engine::Scene scene("BenchUpdateScene");
    PopulateTypicalAlphaScaleScene(scene, 5600, 70);

    return RunTimedSamples("BM_SceneUpdate_5670Entities (PERF-02/03)", 10, frames, [&](size_t) {
        scene.Update(1.0f / 60.0f);
    }, "update_scripts=" + std::to_string(scene.GetUpdatePhaseCount()));
}

BenchStats BenchTagCameraAndComponentQueries() {
    Engine::Scene scene("BenchQueryScene");
    PopulateTypicalAlphaScaleScene(scene, 5600, 70);
    Engine::GameObject* target = scene.FindFirstGameObjectWithTag(Engine::EntityTag::Player);
    volatile uint64_t sink = 0;

    return RunTimedSamples("BM_Queries_1000xBatch (PERF-02/03)", 5, 200, [&](size_t) {
        for (int q = 0; q < 1000; ++q) {
            auto* p = scene.FindFirstGameObjectWithTag(Engine::EntityTag::Player);
            auto* cam = scene.GetActiveCameraComponent();
            const auto enemies = scene.GetActiveEntitiesWithTag(Engine::EntityTag::Enemy);
            const bool hasSprite = target->HasComponent<Engine::SpriteRenderer>();
            const bool active = target->IsActiveInHierarchy();
            sink += (p ? 1u : 0u) + (cam ? 1u : 0u) + enemies.size() + (hasSprite ? 1u : 0u) + (active ? 1u : 0u);
        }
    });
}

BenchStats BenchTerrainFire8x8Burn() {
    size_t totalQueries = 0;
    size_t maxVisualClusters = 0;
    size_t activeCells = 0;

    auto stats = RunTimedSamples("BM_TerrainFire8x8_50Ticks (PERF-04)", 2, 20, [&](size_t) {
        Engine::TerrainFireGrid grid;
        size_t queries = 0;
        grid.ConfigureCallbacks(
            [&](float wx, float wz) -> float {
                ++queries;
                return (wx >= 0.0f && wx <= 8.0f && wz >= 0.0f && wz <= 8.0f) ? 1.0f : 0.0f;
            },
            [](const glm::vec2&, float, float) {},
            [](const glm::vec2&) -> uint64_t {
                static uint64_t s_Id = 1;
                return s_Id++;
            },
            [](uint64_t) {}
        );
        grid.IgniteAtXZ({ 4.0f, 4.0f }, 6.0f);
        activeCells = grid.GetActiveFireCount();
        maxVisualClusters = std::max(maxVisualClusters, grid.GetActiveVisualClusterCount());
        for (int t = 0; t < 44; ++t) {
            grid.Update(0.10f);
        }
        grid.ExtinguishInBoundsXZ({ -1.0f, -1.0f }, { 9.0f, 9.0f });
        totalQueries = queries;
    });

    stats.Extra = "cells=" + std::to_string(activeCells) +
                  " clusters=" + std::to_string(maxVisualClusters) +
                  " flam_queries=" + std::to_string(totalQueries);
    return stats;
}

BenchStats BenchStatusBurnDoTAndAudio() {
    Engine::Scene scene("BenchBurnDotScene");
    for (int i = 0; i < 200; ++i) {
        auto* enemy = scene.CreateGameObject("BurningEnemy");
        auto* status = enemy->AddComponent<Sandbox::StatusEffectsComponent>();
        enemy->AddComponent<Sandbox::HealthComponent>();
        status->ApplyBurn(10.0f, 15.0f);
    }

    auto stats = RunTimedSamples("BM_200BurningEnemies_Frame (PERF-05)", 10, 240, [&](size_t) {
        scene.Update(1.0f / 60.0f);
        for (int k = 0; k < 20; ++k) {
            (void)Sandbox::GetCachedAudioClip("");
        }
    });
    return stats;
}

BenchStats BenchMinimapFogStationaryVsMoving() {
    Engine::MinimapFogSystem fog;
    std::vector<glm::vec3> lights;
    for (int i = 0; i < 16; ++i) {
        lights.emplace_back(static_cast<float>(i * 6), static_cast<float>((i % 4) * 8), 8.0f);
    }

    auto stats = RunTimedSamples("BM_MinimapFog_StationaryVsStep (PERF-06)", 10, 400, [&](size_t i) {
        // 75% stationary frames, 25% grid-crossing frames (realistic 8 Hz / movement cadence)
        const float x = (i % 4 == 0) ? static_cast<float>((i / 4) * 2) : 0.0f;
        fog.Update({ x, 0.0f }, 12.0f, lights, nullptr);
        fog.SyncGpuTexture();
    });
    return stats;
}

BenchStats BenchPhysicsDirtyAndVerticalBatch() {
    Engine::Scene scene("BenchPhysicsScene");
    std::vector<Engine::GameObject*> bodies;
    bodies.reserve(256);
    for (int i = 0; i < 256; ++i) {
        auto* go = scene.CreateGameObject("DynBody");
        auto* rb = go->AddComponent<Engine::Rigidbody2D>();
        rb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
        go->AddComponent<Engine::CircleCollider2D>()->Radius = 0.4f;
        go->GetTransform()->position = { static_cast<float>(i % 16) * 2.0f, 1.0f, static_cast<float>(i / 16) * 2.0f };
        bodies.push_back(go);
    }
    scene.OnRuntimeStart();

    auto stats = RunTimedSamples("BM_Physics_256BodiesStepAndDirty (PERF-07)", 10, 240, [&](size_t) {
        for (auto* go : bodies) {
            scene.MarkPhysicsDirty(go);
        }
        scene.UpdateRuntime(1.0f / 60.0f);
    });

    scene.OnRuntimeStop();
    return stats;
}

BenchStats BenchFullAlphaSoak(size_t frames) {
    Engine::Scene scene("BenchAlphaSoakScene");
    auto* mgrGo = scene.CreateGameObject("ChunkMgr");
    auto* mgr = mgrGo->AddComponent<Engine::TerrainChunkManager>(16.0f, 17u, 1, 2);
    Engine::WorldGenConfig cfg;
    cfg.Enabled = true;
    cfg.SpawnSceneEntities = true;
    mgr->ConfigureProceduralWorld(cfg);
    mgr->UpdateStreaming({ 8.0f, 0.0f, 8.0f });
    mgr->FlushPendingGenerations();

    auto* camGo = scene.CreateGameObject("MainCamera");
    camGo->AddComponent<Engine::CameraComponent>();

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    auto* statsComp = player->AddComponent<Sandbox::PlayerStatsComponent>();
    statsComp->HP = 100.0f;
    statsComp->MaxHP = 100.0f;
    auto* rb = player->AddComponent<Engine::Rigidbody2D>();
    rb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    player->AddComponent<Engine::CircleCollider2D>()->Radius = 0.4f;
    player->AddComponent<Sandbox::HealthComponent>();
    player->AddComponent<Sandbox::StatusEffectsComponent>();
    player->AddComponent<Sandbox::TorchComponent>();

    auto* dirGo = scene.CreateGameObject("Director");
    dirGo->AddComponent<Sandbox::WaveDirectorComponent>();

    auto* hudGo = scene.CreateGameObject("HUD");
    hudGo->AddComponent<Sandbox::AlphaHUDController>();

    for (int i = 0; i < 100; ++i) {
        auto* enemy = scene.CreateGameObject("Enemy");
        enemy->SetTag(Engine::EntityTag::Enemy);
        enemy->AddComponent<Sandbox::HealthComponent>();
        auto* st = enemy->AddComponent<Sandbox::StatusEffectsComponent>();
        st->ApplyBurn(15.0f, 10.0f);
        enemy->AddComponent<Engine::Rigidbody2D>()->Type = Engine::Rigidbody2D::BodyType::Dynamic;
        enemy->AddComponent<Engine::CircleCollider2D>()->Radius = 0.35f;
        enemy->GetTransform()->position = { static_cast<float>(i % 10) * 1.5f, 0.0f, static_cast<float>(i / 10) * 1.5f };
    }

    scene.OnRuntimeStart();
    auto stats = RunTimedSamples("BM_FullAlphaSoak_Frame", 15, frames, [&](size_t f) {
        const float angle = static_cast<float>(f) * 0.05f;
        const glm::vec3 pos{ 8.0f + std::cos(angle) * 4.0f, 0.0f, 8.0f + std::sin(angle) * 4.0f };
        player->GetTransform()->position = pos;
        mgr->UpdateStreaming(pos);
        scene.UpdateRuntime(1.0f / 60.0f);
    }, "total_entities=" + std::to_string(scene.GetGameObjects().size()));
    scene.OnRuntimeStop();
    return stats;
}

BenchStats BenchWorldBiomeGenerateChunkData() {
    Engine::WorldGenConfig cfg;
    cfg.Enabled = true;
    cfg.Seed = 42ULL;
    const Engine::WorldBiomeGenerator generator(cfg);

    std::vector<uint8_t> splat0;
    std::vector<uint8_t> splat1;
    std::vector<Engine::BiomeType> biomeMap;
    std::vector<Engine::PropSpawnDesc> props;
    std::vector<Engine::POISpawnDesc> pois;
    size_t totalProps = 0;

    auto stats = RunTimedSamples("BM_WorldBiome_GenerateChunk7x7 (PERF-12)", 1, 5, [&](size_t) {
        totalProps = 0;
        for (int32_t cz = -3; cz <= 3; ++cz) {
            for (int32_t cx = -3; cx <= 3; ++cx) {
                generator.GenerateChunkData(cx, cz, 16.0f, 65u, splat0, splat1, biomeMap, props, pois);
                totalProps += props.size();
            }
        }
    });
    stats.Extra = "chunks=49, res=65x65, props=" + std::to_string(totalProps);
    return stats;
}

void PrintTable(const std::vector<BenchStats>& results) {
    std::printf("\n%-44s %7s %10s %10s %10s %10s %10s  %s\n",
                "Benchmark", "Iters", "Mean(us)", "P50(us)", "P95(us)", "P99(us)", "Max(us)", "Notes");
    std::printf("%s\n", std::string(120, '-').c_str());
    for (const auto& r : results) {
        std::printf("%-44s %7zu %10.2f %10.2f %10.2f %10.2f %10.2f  %s\n",
                    r.Name.c_str(), r.Iterations, r.MeanUs, r.P50Us, r.P95Us, r.P99Us, r.MaxUs, r.Extra.c_str());
    }
    std::printf("\n");
}

bool WriteJson(const std::string& path, const std::vector<BenchStats>& results) {
    nlohmann::json root = nlohmann::json::array();
    for (const auto& r : results) {
        root.push_back({
            { "name", r.Name },
            { "iterations", r.Iterations },
            { "mean_us", r.MeanUs },
            { "p50_us", r.P50Us },
            { "p95_us", r.P95Us },
            { "p99_us", r.P99Us },
            { "min_us", r.MinUs },
            { "max_us", r.MaxUs },
            { "extra", r.Extra }
        });
    }
    std::ofstream out(path, std::ios::trunc);
    if (!out.is_open()) return false;
    out << root.dump(2) << '\n';
    return true;
}

} // namespace

int main(int argc, char* argv[]) {
    std::string filter;
    std::string jsonPath;
    size_t soakFrames = 600;

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg.rfind("--filter=", 0) == 0) {
            filter = std::string(arg.substr(9));
        } else if (arg.rfind("--json=", 0) == 0) {
            jsonPath = std::string(arg.substr(7));
        } else if (arg.rfind("--iters=", 0) == 0) {
            soakFrames = static_cast<size_t>(std::max(10, std::atoi(arg.substr(8).data())));
        }
    }

    Engine::Logger::Init();
    // Silence info/debug logging noise during microbenchmarks so results reflect pure engine cost
    if (auto core = Engine::Logger::GetCoreLogger()) {
        core->set_level(spdlog::level::warn);
    }

    auto matches = [&](std::string_view name) {
        return filter.empty() || name.find(filter) != std::string_view::npos;
    };

    std::vector<BenchStats> results;
    if (matches("BM_PlayModeClone"))                  results.push_back(BenchPlayModeClone());
    if (matches("BM_SceneUpdate_5670Entities"))       results.push_back(BenchSceneUpdateStaticAndActive(soakFrames));
    if (matches("BM_Queries_1000xBatch"))             results.push_back(BenchTagCameraAndComponentQueries());
    if (matches("BM_TerrainFire8x8_50Ticks"))         results.push_back(BenchTerrainFire8x8Burn());
    if (matches("BM_200BurningEnemies_Frame"))        results.push_back(BenchStatusBurnDoTAndAudio());
    if (matches("BM_MinimapFog_StationaryVsStep"))    results.push_back(BenchMinimapFogStationaryVsMoving());
    if (matches("BM_Physics_256BodiesStepAndDirty"))  results.push_back(BenchPhysicsDirtyAndVerticalBatch());
    if (matches("BM_WorldBiome_GenerateChunk7x7"))    results.push_back(BenchWorldBiomeGenerateChunkData());
    if (matches("BM_FullAlphaSoak_Frame"))            results.push_back(BenchFullAlphaSoak(soakFrames));

    PrintTable(results);

    if (!jsonPath.empty()) {
        if (WriteJson(jsonPath, results)) {
            std::printf("Wrote JSON benchmark report to %s\n", jsonPath.c_str());
        } else {
            std::fprintf(stderr, "Failed to write JSON report to %s\n", jsonPath.c_str());
            return EXIT_FAILURE;
        }
    }
    return EXIT_SUCCESS;
}
