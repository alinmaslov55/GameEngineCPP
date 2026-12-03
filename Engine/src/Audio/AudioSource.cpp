#include "Engine/Audio/AudioSource.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Utils/Logger.h"

namespace Engine {

AudioSource::~AudioSource() {
    Stop();
}

void AudioSource::OnDisable() {
    Stop();
}

void AudioSource::OnDestroy() {
    Stop();
}

void AudioSource::OnPoolRelease() {
    Stop();
}

void AudioSource::SetClip(const std::shared_ptr<AudioClip>& clip) {
    m_Clip = clip;
    if (!m_Clip || !m_Clip->IsValid()) {
        ENGINE_CORE_WARN("AudioSource: SetClip called with invalid or empty clip");
    }
}

void AudioSource::Play() {
    if (!m_Clip || !m_Clip->IsValid()) {
        ENGINE_CORE_WARN("AudioSource::Play failed: No valid clip");
        return;
    }

    if (m_ActiveVoice != kInvalidVoiceHandle) {
        AudioManager::StopVoice(m_ActiveVoice);
        m_ActiveVoice = kInvalidVoiceHandle;
    }

    SoundPlayParams params = m_Params;
    if (params.SpatializedXZ) {
        if (auto* go = GetGameObject()) {
            if (auto* transform = go->GetTransform()) {
                params.WorldPos = transform->GetWorldPosition();
            }
        }
    }

    m_ActiveVoice = AudioManager::PlayOneShot(m_Clip, params);
}

void AudioSource::Stop() {
    if (m_ActiveVoice != kInvalidVoiceHandle) {
        AudioManager::StopVoice(m_ActiveVoice);
        m_ActiveVoice = kInvalidVoiceHandle;
    }
}

void AudioSource::Pause() {
    if (m_ActiveVoice != kInvalidVoiceHandle) {
        AudioManager::PauseVoice(m_ActiveVoice);
    }
}

void AudioSource::Resume() {
    if (m_ActiveVoice != kInvalidVoiceHandle) {
        AudioManager::ResumeVoice(m_ActiveVoice);
    }
}

void AudioSource::SyncWorldPosition() {
    if (m_ActiveVoice != kInvalidVoiceHandle && m_Params.SpatializedXZ) {
        if (auto* go = GetGameObject()) {
            if (auto* transform = go->GetTransform()) {
                AudioManager::SetVoiceWorldPosition(m_ActiveVoice, transform->GetWorldPosition());
            }
        }
    }
}

bool AudioSource::IsPlaying() const noexcept {
    if (m_ActiveVoice == kInvalidVoiceHandle) {
        return false;
    }
    return AudioManager::IsVoicePlaying(m_ActiveVoice);
}

const std::shared_ptr<AudioClip>& AudioSource::GetClip() const noexcept {
    return m_Clip;
}

VoiceHandle AudioSource::GetActiveVoice() const noexcept {
    return m_ActiveVoice;
}

void AudioSource::SetBus(AudioBus bus) noexcept {
    m_Params.Bus = bus;
}

AudioBus AudioSource::GetBus() const noexcept {
    return m_Params.Bus;
}

void AudioSource::SetVolume(float volume) noexcept {
    m_Params.Volume = volume;
}

float AudioSource::GetVolume() const noexcept {
    return m_Params.Volume;
}

void AudioSource::SetPitchRange(float minPitch, float maxPitch) noexcept {
    m_Params.PitchMin = minPitch;
    m_Params.PitchMax = maxPitch;
}

float AudioSource::GetPitchMin() const noexcept {
    return m_Params.PitchMin;
}

float AudioSource::GetPitchMax() const noexcept {
    return m_Params.PitchMax;
}

void AudioSource::SetLooping(bool loop) noexcept {
    m_Params.Loop = loop;
}

bool AudioSource::IsLooping() const noexcept {
    return m_Params.Loop;
}

void AudioSource::SetSpatialized(bool spatial) noexcept {
    m_Params.SpatializedXZ = spatial;
}

bool AudioSource::IsSpatialized() const noexcept {
    return m_Params.SpatializedXZ;
}

void AudioSource::SetAttenuationDistances(float minDistance, float maxDistance) noexcept {
    m_Params.MinDistance = minDistance;
    m_Params.MaxDistance = maxDistance;
}

float AudioSource::GetMinDistance() const noexcept {
    return m_Params.MinDistance;
}

float AudioSource::GetMaxDistance() const noexcept {
    return m_Params.MaxDistance;
}

void AudioSource::SetPriority(uint8_t priority) noexcept {
    m_Params.Priority = priority;
}

uint8_t AudioSource::GetPriority() const noexcept {
    return m_Params.Priority;
}

const SoundPlayParams& AudioSource::GetParams() const noexcept {
    return m_Params;
}

void AudioSource::SetParams(const SoundPlayParams& params) noexcept {
    m_Params = params;
}

} // namespace Engine
