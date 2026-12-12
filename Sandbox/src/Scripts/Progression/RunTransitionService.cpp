#include "Scripts/Progression/RunTransitionService.h"

#include "Scripts/Progression/RunSessionManager.h"

#include <Engine/Core/Application.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneManager.h>

#include <utility>

namespace Sandbox {

void RunTransitionService::RegisterFactories(RunSceneFactory runFactory, HubSceneFactory hubFactory) {
    GetRunFactory() = std::move(runFactory);
    GetHubFactory() = std::move(hubFactory);
}

void RunTransitionService::RegisterStartMenuFactory(StartMenuFactory startMenuFactory) {
    GetStartMenuFactory() = std::move(startMenuFactory);
}

void RunTransitionService::RegisterQuitHandler(QuitHandler quitHandler) {
    GetQuitHandler() = std::move(quitHandler);
}

void RunTransitionService::ClearQuitHandler() {
    GetQuitHandler() = nullptr;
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
    if (const auto& handler = GetQuitHandler()) {
        handler();
        return;
    }
    if (auto* app = Engine::Application::TryGet()) {
        app->Close();
    }
}

bool RunTransitionService::StartNewRun(float fadeSeconds) {
    auto& session = RunSessionManager::Get();
    session.ResetRunTelemetry();
    const uint64_t seed = session.NextRunSeed++;
    return StartRunWithSeed(seed, fadeSeconds);
}

bool RunTransitionService::StartRunWithSeed(uint64_t seed, float fadeSeconds) {
    const auto& factory = GetRunFactory();
    if (!factory) {
        return false;
    }
    Engine::SceneManager::TransitionToScene([factory, seed]() {
        return factory(seed);
    }, fadeSeconds);
    return true;
}

bool RunTransitionService::ResumeActiveRun(uint64_t seed, float fadeSeconds) {
    const auto& factory = GetRunFactory();
    if (!factory) {
        return false;
    }
    Engine::SceneManager::TransitionToScene([factory, seed]() {
        auto runScene = factory(seed);
        if (runScene) {
            RunSessionManager::Get().RestoreActiveRunSnapshot(*runScene);
        }
        return runScene;
    }, fadeSeconds);
    return true;
}

bool RunTransitionService::ReturnToSanctuary(float fadeSeconds) {
    const auto& factory = GetHubFactory();
    if (!factory) {
        return false;
    }
    Engine::SceneManager::TransitionToScene([factory]() {
        return factory();
    }, fadeSeconds);
    return true;
}

bool RunTransitionService::ReturnToStartMenu(float fadeSeconds) {
    const auto& factory = GetStartMenuFactory();
    if (!factory) {
        return false;
    }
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
