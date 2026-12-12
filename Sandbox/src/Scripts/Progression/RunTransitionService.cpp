#include "Scripts/Progression/RunTransitionService.h"

#include "Scripts/Progression/RunSessionManager.h"

#include <Engine/Core/Application.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneManager.h>
#include <Engine/Utils/Logger.h>

#include <utility>

namespace Sandbox {

void RunTransitionService::RegisterFactories(RunSceneFactory runFactory, HubSceneFactory hubFactory) {
    ENGINE_TRACE_FUNC();
    GetRunFactory() = std::move(runFactory);
    GetHubFactory() = std::move(hubFactory);
    ENGINE_INFO("RunTransition: Registered Run and Hub scene factories");
}

void RunTransitionService::RegisterStartMenuFactory(StartMenuFactory startMenuFactory) {
    ENGINE_TRACE_FUNC();
    GetStartMenuFactory() = std::move(startMenuFactory);
    ENGINE_INFO("RunTransition: Registered StartMenu scene factory");
}

void RunTransitionService::RegisterQuitHandler(QuitHandler quitHandler) {
    ENGINE_TRACE_FUNC();
    GetQuitHandler() = std::move(quitHandler);
    ENGINE_DEBUG("RunTransition: Registered custom quit handler");
}

void RunTransitionService::ClearQuitHandler() {
    ENGINE_TRACE_FUNC();
    GetQuitHandler() = nullptr;
    ENGINE_DEBUG("RunTransition: Cleared custom quit handler");
}

bool RunTransitionService::HasFactories() noexcept {
    return static_cast<bool>(GetRunFactory()) && static_cast<bool>(GetHubFactory());
}

bool RunTransitionService::HasStartMenuFactory() noexcept {
    return static_cast<bool>(GetStartMenuFactory());
}

bool RunTransitionService::HasQuitHandler() noexcept {
    return static_cast<bool>(GetQuitHandler());
}

void RunTransitionService::RequestQuit() {
    ENGINE_TRACE_FUNC();
    if (const auto& handler = GetQuitHandler()) {
        ENGINE_INFO("RunTransition: Invoking registered quit handler");
        handler();
        return;
    }
    if (auto* app = Engine::Application::TryGet()) {
        ENGINE_INFO("RunTransition: Closing application");
        app->Close();
        return;
    }
    ENGINE_WARN("RunTransition::RequestQuit: No quit handler or Application instance available");
}

bool RunTransitionService::StartNewRun(float fadeSeconds) {
    ENGINE_TRACE_FUNC();
    auto& session = RunSessionManager::Get();
    session.ResetRunTelemetry();
    const uint64_t seed = session.NextRunSeed++;
    ENGINE_INFO("RunTransition: Starting new run (seed={}, fade={:.2f}s)", seed, fadeSeconds);
    return StartRunWithSeed(seed, fadeSeconds);
}

bool RunTransitionService::StartRunWithSeed(uint64_t seed, float fadeSeconds) {
    ENGINE_TRACE_FUNC();
    const auto& factory = GetRunFactory();
    if (!factory) {
        ENGINE_ERROR("RunTransition::StartRunWithSeed: RunSceneFactory is not registered (seed={})", seed);
        return false;
    }
    ENGINE_INFO("RunTransition: Transitioning to Run scene (seed={}, fade={:.2f}s)", seed, fadeSeconds);
    Engine::SceneManager::TransitionToScene([factory, seed]() {
        return factory(seed);
    }, fadeSeconds);
    return true;
}

bool RunTransitionService::ResumeActiveRun(uint64_t seed, float fadeSeconds) {
    ENGINE_TRACE_FUNC();
    const auto& factory = GetRunFactory();
    if (!factory) {
        ENGINE_ERROR("RunTransition::ResumeActiveRun: RunSceneFactory is not registered (seed={})", seed);
        return false;
    }
    ENGINE_INFO("RunTransition: Transitioning to resume active run (seed={}, fade={:.2f}s)", seed, fadeSeconds);
    Engine::SceneManager::TransitionToScene([factory, seed]() {
        auto runScene = factory(seed);
        if (runScene) {
            if (!RunSessionManager::Get().RestoreActiveRunSnapshot(*runScene)) {
                ENGINE_WARN("RunTransition::ResumeActiveRun: Failed to restore active run snapshot (seed={})", seed);
            }
        } else {
            ENGINE_ERROR("RunTransition::ResumeActiveRun: RunSceneFactory returned null scene (seed={})", seed);
        }
        return runScene;
    }, fadeSeconds);
    return true;
}

bool RunTransitionService::ReturnToSanctuary(float fadeSeconds) {
    ENGINE_TRACE_FUNC();
    const auto& factory = GetHubFactory();
    if (!factory) {
        ENGINE_ERROR("RunTransition::ReturnToSanctuary: HubSceneFactory is not registered");
        return false;
    }
    ENGINE_INFO("RunTransition: Transitioning to Sanctuary Hub (fade={:.2f}s)", fadeSeconds);
    Engine::SceneManager::TransitionToScene([factory]() {
        return factory();
    }, fadeSeconds);
    return true;
}

bool RunTransitionService::ReturnToStartMenu(float fadeSeconds) {
    ENGINE_TRACE_FUNC();
    const auto& factory = GetStartMenuFactory();
    if (!factory) {
        ENGINE_ERROR("RunTransition::ReturnToStartMenu: StartMenuFactory is not registered");
        return false;
    }
    ENGINE_INFO("RunTransition: Transitioning to Start Menu (fade={:.2f}s)", fadeSeconds);
    Engine::SceneManager::TransitionToScene([factory]() {
        return factory();
    }, fadeSeconds);
    return true;
}

RunTransitionService::RunSceneFactory& RunTransitionService::GetRunFactory() {
    static RunSceneFactory instance;
    return instance;
}

RunTransitionService::HubSceneFactory& RunTransitionService::GetHubFactory() {
    static HubSceneFactory instance;
    return instance;
}

RunTransitionService::StartMenuFactory& RunTransitionService::GetStartMenuFactory() {
    static StartMenuFactory instance;
    return instance;
}

RunTransitionService::QuitHandler& RunTransitionService::GetQuitHandler() {
    static QuitHandler instance;
    return instance;
}

} // namespace Sandbox
