#include "Scripts/UI/Overlays/SimulationPauseStack.h"

#include <Engine/Audio/AudioManager.h>
#include <Engine/Audio/MusicDirector.h>
#include <Engine/Core/Input/Input.h>
#include <Engine/Core/Time.h>

namespace Sandbox::UI {

int SimulationPauseStack::s_Depth = 0;
float SimulationPauseStack::s_SavedBaseTimeScale = 1.0f;
float SimulationPauseStack::s_SavedMasterMusicVolume = 1.0f;

void SimulationPauseStack::Acquire() noexcept {
    if (s_Depth == 0) {
        s_SavedBaseTimeScale = Engine::Time::GetBaseTimeScale();
        Engine::Time::SetTimeScale(0.0f);
        Engine::Input::SetGameplayInputBlocked(true);
        Engine::AudioManager::PauseBus(Engine::AudioBus::SFX);
        Engine::AudioManager::PauseBus(Engine::AudioBus::Ambience);
        s_SavedMasterMusicVolume = Engine::MusicDirector::GetMasterMusicVolume();
        Engine::MusicDirector::SetMasterMusicVolume(s_SavedMasterMusicVolume * kPauseMusicDuckMultiplier);
    }
    ++s_Depth;
}

void SimulationPauseStack::Release() noexcept {
    if (s_Depth <= 0) {
        return;
    }
    --s_Depth;
    if (s_Depth == 0) {
        Engine::Time::SetTimeScale(s_SavedBaseTimeScale > 0.0f ? s_SavedBaseTimeScale : 1.0f);
        Engine::Input::SetGameplayInputBlocked(false);
        Engine::Input::ConsumePendingActionTriggersThisFrame();
        Engine::AudioManager::ResumeBus(Engine::AudioBus::SFX);
        Engine::AudioManager::ResumeBus(Engine::AudioBus::Ambience);
        Engine::MusicDirector::SetMasterMusicVolume(s_SavedMasterMusicVolume);
    }
}

void SimulationPauseStack::Reset() noexcept {
    if (s_Depth > 0) {
        Engine::Time::SetTimeScale(s_SavedBaseTimeScale > 0.0f ? s_SavedBaseTimeScale : 1.0f);
        Engine::Input::SetGameplayInputBlocked(false);
        Engine::Input::ConsumePendingActionTriggersThisFrame();
        Engine::AudioManager::ResumeBus(Engine::AudioBus::SFX);
        Engine::AudioManager::ResumeBus(Engine::AudioBus::Ambience);
        Engine::MusicDirector::SetMasterMusicVolume(s_SavedMasterMusicVolume);
    }
    s_Depth = 0;
}

int SimulationPauseStack::GetDepth() noexcept {
    return s_Depth;
}

} // namespace Sandbox::UI
