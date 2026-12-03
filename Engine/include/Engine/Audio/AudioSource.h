#ifndef AUDIO_AUDIOSOURCE_H
#define AUDIO_AUDIOSOURCE_H

#include "Engine/Audio/AudioClip.h"
#include "Engine/Audio/AudioManager.h"
#include "Engine/Scene/ECS/Component.h"

#include <memory>

namespace Engine {

class AudioSource final : public Component {
public:
    AudioSource() = default;

    ~AudioSource() override;

    AudioSource(const AudioSource&) = delete;
    AudioSource& operator=(const AudioSource&) = delete;

    void OnDisable() override;
    void OnDestroy() override;
    void OnPoolRelease() override;

    void SetClip(const std::shared_ptr<AudioClip>& clip);
    void Play();
    void Stop();
    void Pause();
    void Resume();
    void SyncWorldPosition();

    [[nodiscard]] bool IsPlaying() const noexcept;

    [[nodiscard]] const std::shared_ptr<AudioClip>& GetClip() const noexcept;
    [[nodiscard]] VoiceHandle GetActiveVoice() const noexcept;

    void SetBus(AudioBus bus) noexcept;
    [[nodiscard]] AudioBus GetBus() const noexcept;

    void SetVolume(float volume) noexcept;
    [[nodiscard]] float GetVolume() const noexcept;

    void SetPitchRange(float minPitch, float maxPitch) noexcept;
    [[nodiscard]] float GetPitchMin() const noexcept;
    [[nodiscard]] float GetPitchMax() const noexcept;

    void SetLooping(bool loop) noexcept;
    [[nodiscard]] bool IsLooping() const noexcept;

    void SetSpatialized(bool spatial) noexcept;
    [[nodiscard]] bool IsSpatialized() const noexcept;

    void SetAttenuationDistances(float minDistance, float maxDistance) noexcept;
    [[nodiscard]] float GetMinDistance() const noexcept;
    [[nodiscard]] float GetMaxDistance() const noexcept;

    void SetPriority(uint8_t priority) noexcept;
    [[nodiscard]] uint8_t GetPriority() const noexcept;

    [[nodiscard]] const SoundPlayParams& GetParams() const noexcept;
    void SetParams(const SoundPlayParams& params) noexcept;

private:
    std::shared_ptr<AudioClip> m_Clip{ nullptr };
    SoundPlayParams m_Params;
    VoiceHandle m_ActiveVoice{ kInvalidVoiceHandle };
};

} // namespace Engine

#endif // AUDIO_AUDIOSOURCE_H
