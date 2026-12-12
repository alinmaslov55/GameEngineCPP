#include "Scripts/UI/Overlays/SimulationPauseStack.h"

#include <Engine/Audio/AudioManager.h>
#include <Engine/Audio/MusicDirector.h>
#include <Engine/Core/Input/Input.h>
#include <Engine/Core/Time.h>
#include <Engine/Utils/Logger.h>

namespace Sandbox::UI {

int SimulationPauseStack::s_Depth = 0;
float SimulationPauseStack::s_SavedBaseTimeScale = 1.0f;
float SimulationPauseStack::s_SavedMasterMusicVolume = 1.0f;

void SimulationPauseStack::Acquire() noexcept {
    ENGINE_TRACE_FUNC();
    if (s_Depth == 0) {
        s_SavedBaseTimeScale = Engine::Time::GetBaseTimeScale();
        Engine::Time::SetTimeScale(0.0f);
        Engine::Input::SetGameplayInputBlocked(true);
        Engine::AudioManager::PauseBus(Engine::AudioBus::SFX);
        Engine::AudioManager::PauseBus(Engine::AudioBus::Ambience);
        s_SavedMasterMusicVolume = Engine::MusicDirector::GetMasterMusicVolume();
        Engine::MusicDirector::SetMasterMusicVolume(s_SavedMasterMusicVolume * kPauseMusicDuckMultiplier);
        ENGINE_INFO("SimulationPauseStack: Simulation paused (savedTimeScale={:.3f}, savedMusicVol={:.3f})",
                    s_SavedBaseTimeScale, s_SavedMasterMusicVolume);
    }
    ++s_Depth;
    ENGINE_DEBUG("SimulationPauseStack: Acquire depth={}", s_Depth);
}

void SimulationPauseStack::Release() noexcept {
    ENGINE_TRACE_FUNC();
    if (s_Depth <= 0) {
        ENGINE_WARN("SimulationPauseStack::Release called when depth={}", s_Depth);
        return;
    }
    --s_Depth;
    if (s_Depth == 0) {
        const float restoredScale = s_SavedBaseTimeScale > 0.0f ? s_SavedBaseTimeScale : 1.0f;
        Engine::Time::SetTimeScale(restoredScale);
        Engine::Input::SetGameplayInputBlocked(false);
        Engine::Input::ConsumePendingActionTriggersThisFrame();
        Engine::AudioManager::ResumeBus(Engine::AudioBus::SFX);
        Engine::AudioManager::ResumeBus(Engine::AudioBus::Ambience);
        Engine::MusicDirector::SetMasterMusicVolume(s_SavedMasterMusicVolume);
        ENGINE_INFO("SimulationPauseStack: Simulation resumed (restoredTimeScale={:.3f}, restoredMusicVol={:.3f})",
                    restoredScale, s_SavedMasterMusicVolume);
    } else {
        ENGINE_DEBUG("SimulationPauseStack: Release decremented depth={}", s_Depth);
    }
}

void SimulationPauseStack::Reset() noexcept {
    ENGINE_TRACE_FUNC();
    if (s_Depth > 0) {
        const float restoredScale = s_SavedBaseTimeScale > 0.0f ? s_SavedBaseTimeScale : 1.0f;
        Engine::Time::SetTimeScale(restoredScale);
        Engine::Input::SetGameplayInputBlocked(false);
        Engine::Input::ConsumePendingActionTriggersThisFrame();
        Engine::AudioManager::ResumeBus(Engine::AudioBus::SFX);
        Engine::AudioManager::ResumeBus(Engine::AudioBus::Ambience);
        Engine::MusicDirector::SetMasterMusicVolume(s_SavedMasterMusicVolume);
        ENGINE_INFO("SimulationPauseStack: Reset cleared active pause state from depth={}", s_Depth);
    }
    s_Depth = 0;
}

int SimulationPauseStack::GetDepth() noexcept {
    return s_Depth;
}

} // namespace Sandbox::UI
