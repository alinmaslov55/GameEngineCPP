#include "Engine/Audio/AudioStreamTrack.h"
#include "Engine/Audio/AudioManager.h"
#include "Engine/Core/Assets/ResourceManager.h"
#include "Engine/Utils/Logger.h"

#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>

#include <algorithm>
#include <filesystem>
#include <limits>
#include <utility>

namespace Engine {

AudioStreamTrack::AudioStreamTrack() {
    AudioManager::RegisterStreamTrack(this);
}

AudioStreamTrack::~AudioStreamTrack() {
    AudioManager::UnregisterStreamTrack(this);
    Close();
}

AudioStreamTrack::AudioStreamTrack(AudioStreamTrack&& other) noexcept {
    {
        std::scoped_lock lock(m_TrackMutex, other.m_TrackMutex);
        MoveFrom(std::move(other));
    }
    AudioManager::RegisterStreamTrack(this);
}

AudioStreamTrack& AudioStreamTrack::operator=(AudioStreamTrack&& other) noexcept {
    if (this != &other) {
        std::scoped_lock lock(m_TrackMutex, other.m_TrackMutex);
        CloseInternal();
        MoveFrom(std::move(other));
    }
    return *this;
}

void AudioStreamTrack::MoveFrom(AudioStreamTrack&& other) noexcept {
    m_Filepath = std::move(other.m_Filepath);
    m_Vorbis = std::exchange(other.m_Vorbis, nullptr);
    m_Stream = std::exchange(other.m_Stream, nullptr);
    m_AttachedDevice = std::exchange(other.m_AttachedDevice, 0);
    m_OwnsDeviceStream = std::exchange(other.m_OwnsDeviceStream, false);
    m_Spec = other.m_Spec;
    other.m_Spec = {};
    m_OwnedCompressedData = std::move(other.m_OwnedCompressedData);
    m_DecodeBuffer = std::move(other.m_DecodeBuffer);
    m_TotalFrames = std::exchange(other.m_TotalFrames, 0);
    m_CurrentFrame = std::exchange(other.m_CurrentFrame, 0);
    m_LoopCount = std::exchange(other.m_LoopCount, 0);
    m_SetupMemoryBytes = std::exchange(other.m_SetupMemoryBytes, 0);
    m_TargetBufferedFrames = std::exchange(other.m_TargetBufferedFrames, kDefaultTargetBufferedFrames);
    m_Gain = std::exchange(other.m_Gain, 1.0f);
    m_LastAppliedGain = std::exchange(other.m_LastAppliedGain, -1.0f);
    m_Looping = std::exchange(other.m_Looping, true);
    m_AutoUpdate = std::exchange(other.m_AutoUpdate, true);
    m_BusPaused = std::exchange(other.m_BusPaused, false);
    m_IsPlaying = std::exchange(other.m_IsPlaying, false);
    m_EndOfStream = std::exchange(other.m_EndOfStream, false);
}

bool AudioStreamTrack::OpenFile(const std::string& filepath, bool loop) {
    ENGINE_CORE_TRACE_FUNC();
    std::lock_guard lock(m_TrackMutex);
    CloseInternal();

    if (filepath.empty()) {
        ENGINE_CORE_ERROR("AudioStreamTrack::OpenFile: Empty filepath");
        return false;
    }

    std::string resolvedPath = filepath;
    if (!std::filesystem::exists(resolvedPath)) {
        const std::string candidate = ResourceManager::ResolvePath(filepath);
        if (!candidate.empty()) {
            resolvedPath = candidate;
            ENGINE_CORE_DEBUG("AudioStreamTrack::OpenFile: Resolved '{}' -> '{}'", filepath, resolvedPath);
        }
    }

    int vorbisErr = 0;
    m_Vorbis = stb_vorbis_open_filename(resolvedPath.c_str(), &vorbisErr, nullptr);
    if (!m_Vorbis) {
        ENGINE_CORE_ERROR("AudioStreamTrack: Failed to open OGG '{}' (stb_vorbis error={})", resolvedPath, vorbisErr);
        return false;
    }

    m_Filepath = resolvedPath;
    if (!FinalizeOpen(loop)) {
        CloseInternal();
        return false;
    }

    ENGINE_CORE_INFO("AudioStreamTrack opened '{}': {} Hz, {} ch, {} frames, ~{} KB RAM",
                     m_Filepath, m_Spec.freq, m_Spec.channels, m_TotalFrames,
                     GetEstimatedMemoryBytes() / 1024u);
    return true;
}

bool AudioStreamTrack::OpenMemory(std::span<const uint8_t> oggBytes,
                                  bool loop,
                                  const std::string& debugName) {
    ENGINE_CORE_TRACE_FUNC();
    std::lock_guard lock(m_TrackMutex);
    CloseInternal();

    if (oggBytes.empty() || oggBytes.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
        ENGINE_CORE_ERROR("AudioStreamTrack::OpenMemory: Invalid buffer size ({}) for '{}'", oggBytes.size(), debugName);
        return false;
    }

    m_OwnedCompressedData.assign(oggBytes.begin(), oggBytes.end());
    int vorbisErr = 0;
    m_Vorbis = stb_vorbis_open_memory(
        m_OwnedCompressedData.data(),
        static_cast<int>(m_OwnedCompressedData.size()),
        &vorbisErr,
        nullptr
    );
    if (!m_Vorbis) {
        m_OwnedCompressedData.clear();
        ENGINE_CORE_ERROR("AudioStreamTrack: Failed to open OGG from memory '{}' (stb_vorbis error={})",
                          debugName, vorbisErr);
        return false;
    }

    m_Filepath = debugName;
    if (!FinalizeOpen(loop)) {
        CloseInternal();
        return false;
    }

    ENGINE_CORE_DEBUG("AudioStreamTrack opened memory '{}': {} Hz, {} ch, {} frames",
                      m_Filepath, m_Spec.freq, m_Spec.channels, m_TotalFrames);
    return true;
}

bool AudioStreamTrack::FinalizeOpen(bool loop) {
    ENGINE_CORE_TRACE_FUNC();
    if (!m_Vorbis) {
        ENGINE_CORE_ERROR("AudioStreamTrack::FinalizeOpen called with null vorbis handle");
        return false;
    }

    const stb_vorbis_info info = stb_vorbis_get_info(m_Vorbis);
    if (info.channels <= 0 || info.sample_rate == 0u) {
        ENGINE_CORE_ERROR("AudioStreamTrack: Invalid OGG stream info (channels={}, rate={}) for '{}'",
                          info.channels, info.sample_rate, m_Filepath);
        return false;
    }

    m_Spec.format = SDL_AUDIO_S16;
    m_Spec.channels = info.channels;
    m_Spec.freq = static_cast<int>(info.sample_rate);
    m_TotalFrames = static_cast<uint64_t>(stb_vorbis_stream_length_in_samples(m_Vorbis));
    m_CurrentFrame = 0;
    m_LoopCount = 0;
    m_SetupMemoryBytes = info.setup_memory_required;
    m_Looping = loop;
    m_IsPlaying = false;
    m_EndOfStream = false;

    m_DecodeBuffer.resize(static_cast<size_t>(kChunkFrames) * static_cast<size_t>(m_Spec.channels));
    return true;
}

void AudioStreamTrack::Close() noexcept {
    ENGINE_CORE_TRACE_FUNC();
    std::lock_guard lock(m_TrackMutex);
    CloseInternal();
}

void AudioStreamTrack::CloseInternal() noexcept {
    if (m_Vorbis) {
        ENGINE_CORE_DEBUG("AudioStreamTrack: Closing '{}'", m_Filepath);
    }
    ReleaseAudioStreamInternal();
    if (m_Vorbis) {
        stb_vorbis_close(m_Vorbis);
        m_Vorbis = nullptr;
    }
    m_OwnedCompressedData.clear();
    m_DecodeBuffer.clear();
    m_Spec = {};
    m_Filepath.clear();
    m_TotalFrames = 0;
    m_CurrentFrame = 0;
    m_LoopCount = 0;
    m_SetupMemoryBytes = 0;
    m_IsPlaying = false;
    m_EndOfStream = false;
}

void AudioStreamTrack::ReleaseAudioStream() noexcept {
    ENGINE_CORE_TRACE_FUNC();
    std::lock_guard lock(m_TrackMutex);
    ReleaseAudioStreamInternal();
}

void AudioStreamTrack::ReleaseAudioStreamInternal() noexcept {
    m_IsPlaying = false;
    if (m_Stream) {
        if (!m_OwnsDeviceStream && m_AttachedDevice != 0) {
            SDL_UnbindAudioStream(m_Stream);
        }
        SDL_DestroyAudioStream(m_Stream);
        m_Stream = nullptr;
    }
    m_AttachedDevice = 0;
    m_OwnsDeviceStream = false;
    m_LastAppliedGain = -1.0f;
}

bool AudioStreamTrack::AttachDevice(SDL_AudioDeviceID deviceId) {
    ENGINE_CORE_TRACE_FUNC();
    std::lock_guard lock(m_TrackMutex);
    if (!m_Vorbis || deviceId == 0) {
        ENGINE_CORE_WARN("AudioStreamTrack::AttachDevice ignored (open={}, deviceId={})",
                         m_Vorbis != nullptr, deviceId);
        return false;
    }
    ReleaseAudioStreamInternal();

    SDL_AudioStream* stream = SDL_CreateAudioStream(&m_Spec, nullptr);
    if (!stream) {
        ENGINE_CORE_ERROR("AudioStreamTrack::AttachDevice: SDL_CreateAudioStream failed: {}", SDL_GetError());
        return false;
    }

    m_Stream = stream;
    m_AttachedDevice = deviceId;
    m_OwnsDeviceStream = false;
    SDL_SetAudioStreamGain(m_Stream, m_Gain);
    m_LastAppliedGain = m_Gain;
    ENGINE_CORE_DEBUG("AudioStreamTrack: Attached '{}' to playback device {}", m_Filepath, deviceId);
    return true;
}

bool AudioStreamTrack::EnsureAudioStream() {
    if (m_Stream) {
        return true;
    }
    if (!m_Vorbis || !AudioManager::IsInitialized()) {
        return false;
    }

    const SDL_AudioDeviceID playbackDevice = AudioManager::GetPlaybackDevice();
    if (playbackDevice == 0) {
        ENGINE_CORE_DEBUG("AudioStreamTrack::EnsureAudioStream: No playback device available for '{}'", m_Filepath);
        return false;
    }

    SDL_AudioStream* stream = SDL_CreateAudioStream(&m_Spec, nullptr);
    if (!stream) {
        ENGINE_CORE_WARN("AudioStreamTrack: Failed to create audio stream for '{}': {}", m_Filepath, SDL_GetError());
        return false;
    }

    m_Stream = stream;
    m_AttachedDevice = playbackDevice;
    m_OwnsDeviceStream = false;
    SDL_SetAudioStreamGain(m_Stream, m_Gain);
    m_LastAppliedGain = m_Gain;
    if (m_IsPlaying && !m_BusPaused) {
        SDL_BindAudioStream(m_AttachedDevice, m_Stream);
    }
    return true;
}

void AudioStreamTrack::Play() {
    ENGINE_CORE_TRACE_FUNC();
    std::lock_guard lock(m_TrackMutex);
    if (!m_Vorbis) {
        ENGINE_CORE_WARN("AudioStreamTrack::Play called on unopened track");
        return;
    }

    if (m_EndOfStream) {
        SeekToStartInternal();
    }

    m_IsPlaying = true;
    ENGINE_CORE_DEBUG("AudioStreamTrack: Playing '{}'", m_Filepath);
    if (!m_BusPaused && m_AttachedDevice != 0 && m_Stream) {
        if (SDL_GetAudioStreamDevice(m_Stream) == 0) {
            SDL_BindAudioStream(m_AttachedDevice, m_Stream);
        }
    }

    if (EnsureAudioStream()) {
        if (m_AutoUpdate && !m_BusPaused) {
            Update();
        }
        if (m_OwnsDeviceStream && !m_BusPaused) {
            SDL_ResumeAudioStreamDevice(m_Stream);
        }
    }
}

void AudioStreamTrack::Pause() {
    ENGINE_CORE_TRACE_FUNC();
    std::lock_guard lock(m_TrackMutex);
    m_IsPlaying = false;
    ENGINE_CORE_DEBUG("AudioStreamTrack: Paused '{}'", m_Filepath);
    if (m_Stream) {
        if (m_OwnsDeviceStream) {
            SDL_PauseAudioStreamDevice(m_Stream);
        } else if (m_AttachedDevice != 0) {
            SDL_UnbindAudioStream(m_Stream);
        }
    }
}

void AudioStreamTrack::Stop() {
    ENGINE_CORE_TRACE_FUNC();
    std::lock_guard lock(m_TrackMutex);
    m_IsPlaying = false;
    ENGINE_CORE_DEBUG("AudioStreamTrack: Stopped '{}'", m_Filepath);
    if (m_Stream) {
        SDL_ClearAudioStream(m_Stream);
        if (m_OwnsDeviceStream) {
            SDL_PauseAudioStreamDevice(m_Stream);
        } else if (m_AttachedDevice != 0) {
            SDL_UnbindAudioStream(m_Stream);
        }
    }
    SeekToStartInternal();
}

uint32_t AudioStreamTrack::DecodeFrames(int16_t* outInterleavedPcm, uint32_t frameCount) {
    std::lock_guard lock(m_TrackMutex);
    if (!m_Vorbis || !outInterleavedPcm || frameCount == 0u || m_Spec.channels <= 0) {
        return 0u;
    }

    const int channels = m_Spec.channels;
    uint32_t totalDecoded = 0u;
    bool wrappedOnEmptyPass = false;

    while (totalDecoded < frameCount) {
        const uint32_t remainingFrames = frameCount - totalDecoded;
        const int maxShorts = static_cast<int>(remainingFrames) * channels;
        int16_t* dst = outInterleavedPcm + static_cast<size_t>(totalDecoded) * static_cast<size_t>(channels);

        const int framesRead = stb_vorbis_get_samples_short_interleaved(m_Vorbis, channels, dst, maxShorts);
        if (framesRead > 0) {
            totalDecoded += static_cast<uint32_t>(framesRead);
            m_CurrentFrame += static_cast<uint64_t>(framesRead);
            wrappedOnEmptyPass = false;
            continue;
        }

        // Reached EOF (or decoder error)
        if (m_Looping) {
            if (wrappedOnEmptyPass) {
                // Guard against empty/corrupt 0-frame streams causing an infinite loop
                ENGINE_CORE_WARN("AudioStreamTrack: Empty/corrupt stream '{}' produced 0 frames after loop wrap; stopping", m_Filepath);
                m_EndOfStream = true;
                break;
            }
            if (!stb_vorbis_seek_start(m_Vorbis)) {
                ENGINE_CORE_ERROR("AudioStreamTrack: Failed to seek '{}' to start during loop wrap", m_Filepath);
                m_EndOfStream = true;
                break;
            }
            m_CurrentFrame = 0;
            ++m_LoopCount;
            wrappedOnEmptyPass = true;
            ENGINE_CORE_DEBUG("AudioStreamTrack: Track '{}' looped (loopCount={})", m_Filepath, m_LoopCount);
        } else {
            m_EndOfStream = true;
            ENGINE_CORE_DEBUG("AudioStreamTrack: Track '{}' reached end of stream", m_Filepath);
            break;
        }
    }

    return totalDecoded;
}

uint32_t AudioStreamTrack::PumpFrames(uint32_t exactFrames) {
    std::lock_guard lock(m_TrackMutex);
    if (!m_Vorbis || exactFrames == 0u || m_Spec.channels <= 0) {
        return 0u;
    }

    const size_t channels = static_cast<size_t>(m_Spec.channels);
    if (m_DecodeBuffer.size() < static_cast<size_t>(kChunkFrames) * channels) {
        m_DecodeBuffer.resize(static_cast<size_t>(kChunkFrames) * channels);
    }

    uint32_t totalPumped = 0u;
    while (totalPumped < exactFrames) {
        const uint32_t batch = std::min(kChunkFrames, exactFrames - totalPumped);
        const uint32_t decoded = DecodeFrames(m_DecodeBuffer.data(), batch);
        if (decoded == 0u) {
            break;
        }

        if (m_Stream) {
            const int byteCount = static_cast<int>(static_cast<size_t>(decoded) * channels * sizeof(int16_t));
            SDL_PutAudioStreamData(m_Stream, m_DecodeBuffer.data(), byteCount);
        }

        totalPumped += decoded;
        if (decoded < batch) {
            break;
        }
    }
    return totalPumped;
}

uint32_t AudioStreamTrack::Update() {
    std::lock_guard lock(m_TrackMutex);
    if (!m_Vorbis || !m_IsPlaying || m_BusPaused) {
        return 0u;
    }

    if (m_EndOfStream) {
        if (!m_Stream || GetQueuedFrames() == 0u) {
            m_IsPlaying = false;
            ENGINE_CORE_DEBUG("AudioStreamTrack: Playback finished for '{}'", m_Filepath);
        }
        return 0u;
    }

    if (!m_Stream) {
        // Headless fallback: advance one 4096-frame chunk when manually updated without an OS stream
        return PumpFrames(kChunkFrames);
    }

    uint32_t totalRefilled = 0u;
    uint32_t queued = GetQueuedFrames();
    while (queued < m_TargetBufferedFrames && !m_EndOfStream) {
        const uint32_t decoded = PumpFrames(kChunkFrames);
        if (decoded == 0u) {
            break;
        }
        totalRefilled += decoded;
        const uint32_t newQueued = GetQueuedFrames();
        if (newQueued <= queued) {
            break;
        }
        queued = newQueued;
    }

    return totalRefilled;
}

bool AudioStreamTrack::SeekToStart() noexcept {
    ENGINE_CORE_TRACE_FUNC();
    std::lock_guard lock(m_TrackMutex);
    return SeekToStartInternal();
}

bool AudioStreamTrack::SeekToStartInternal() noexcept {
    if (!m_Vorbis) {
        return false;
    }
    const bool ok = (stb_vorbis_seek_start(m_Vorbis) != 0);
    if (ok) {
        m_CurrentFrame = 0;
        m_EndOfStream = false;
        if (m_Stream) {
            SDL_ClearAudioStream(m_Stream);
        }
    } else {
        ENGINE_CORE_ERROR("AudioStreamTrack: Failed to seek '{}' to start", m_Filepath);
    }
    return ok;
}

bool AudioStreamTrack::SeekToFrame(uint64_t frameIndex) noexcept {
    ENGINE_CORE_TRACE_FUNC();
    std::lock_guard lock(m_TrackMutex);
    if (!m_Vorbis) {
        ENGINE_CORE_WARN("AudioStreamTrack::SeekToFrame called on unopened track");
        return false;
    }
    const unsigned int clamped = static_cast<unsigned int>(
        std::min<uint64_t>(frameIndex, static_cast<uint64_t>(std::numeric_limits<unsigned int>::max()))
    );
    const bool ok = (stb_vorbis_seek(m_Vorbis, clamped) != 0);
    if (ok) {
        m_CurrentFrame = clamped;
        m_EndOfStream = false;
        if (m_Stream) {
            SDL_ClearAudioStream(m_Stream);
        }
        ENGINE_CORE_DEBUG("AudioStreamTrack: Seeked '{}' to frame {}", m_Filepath, clamped);
    } else {
        ENGINE_CORE_ERROR("AudioStreamTrack: Failed to seek '{}' to frame {}", m_Filepath, clamped);
    }
    return ok;
}

void AudioStreamTrack::SetLooping(bool loop) noexcept {
    std::lock_guard lock(m_TrackMutex);
    m_Looping = loop;
}

bool AudioStreamTrack::IsLooping() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    return m_Looping;
}

void AudioStreamTrack::SetAutoUpdate(bool enabled) noexcept {
    std::lock_guard lock(m_TrackMutex);
    m_AutoUpdate = enabled;
}

bool AudioStreamTrack::IsAutoUpdateEnabled() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    return m_AutoUpdate;
}

void AudioStreamTrack::SetBusPaused(bool paused) noexcept {
    std::lock_guard lock(m_TrackMutex);
    if (m_BusPaused == paused) {
        return;
    }
    m_BusPaused = paused;
    ENGINE_CORE_DEBUG("AudioStreamTrack: BusPaused={} for '{}'", paused, m_Filepath);
    if (!m_Stream) {
        return;
    }
    if (paused) {
        if (m_OwnsDeviceStream) {
            SDL_PauseAudioStreamDevice(m_Stream);
        } else if (m_AttachedDevice != 0) {
            SDL_UnbindAudioStream(m_Stream);
        }
    } else if (m_IsPlaying) {
        if (m_OwnsDeviceStream) {
            SDL_ResumeAudioStreamDevice(m_Stream);
        } else if (m_AttachedDevice != 0 && SDL_GetAudioStreamDevice(m_Stream) == 0) {
            SDL_BindAudioStream(m_AttachedDevice, m_Stream);
        }
    }
}

bool AudioStreamTrack::IsBusPaused() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    return m_BusPaused;
}

void AudioStreamTrack::SetGain(float gain) noexcept {
    std::lock_guard lock(m_TrackMutex);
    const float clamped = std::max(0.0f, gain);
    if (std::abs(m_Gain - clamped) < 1e-4f && (!m_Stream || std::abs(m_LastAppliedGain - clamped) < 1e-4f)) {
        return;
    }
    m_Gain = clamped;
    if (m_Stream && std::abs(m_LastAppliedGain - m_Gain) >= 1e-4f) {
        SDL_SetAudioStreamGain(m_Stream, m_Gain);
        m_LastAppliedGain = m_Gain;
    }
}

float AudioStreamTrack::GetGain() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    return m_Gain;
}

void AudioStreamTrack::SetTargetBufferedFrames(uint32_t targetFrames) noexcept {
    std::lock_guard lock(m_TrackMutex);
    m_TargetBufferedFrames = std::max(kChunkFrames, targetFrames);
}

uint32_t AudioStreamTrack::GetTargetBufferedFrames() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    return m_TargetBufferedFrames;
}

bool AudioStreamTrack::IsOpen() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    return m_Vorbis != nullptr;
}

bool AudioStreamTrack::IsPlaying() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    return m_IsPlaying;
}

bool AudioStreamTrack::IsEndOfStream() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    return m_EndOfStream;
}

SDL_AudioSpec AudioStreamTrack::GetSpec() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    return m_Spec;
}

int AudioStreamTrack::GetSampleRate() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    return m_Spec.freq;
}

int AudioStreamTrack::GetChannels() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    return m_Spec.channels;
}

uint64_t AudioStreamTrack::GetTotalFrames() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    return m_TotalFrames;
}

uint64_t AudioStreamTrack::GetCurrentFrame() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    return m_CurrentFrame;
}

uint64_t AudioStreamTrack::GetLoopCount() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    return m_LoopCount;
}

std::string AudioStreamTrack::GetFilepath() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    return m_Filepath;
}

uint32_t AudioStreamTrack::GetQueuedFrames() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    if (!m_Stream || m_Spec.channels <= 0) {
        return 0u;
    }
    const int queuedBytes = SDL_GetAudioStreamQueued(m_Stream);
    if (queuedBytes <= 0) {
        return 0u;
    }
    const uint32_t frameBytes = static_cast<uint32_t>(m_Spec.channels) * sizeof(int16_t);
    return (frameBytes > 0u) ? (static_cast<uint32_t>(queuedBytes) / frameBytes) : 0u;
}

size_t AudioStreamTrack::GetEstimatedMemoryBytes() const noexcept {
    std::lock_guard lock(m_TrackMutex);
    size_t bytes = static_cast<size_t>(m_SetupMemoryBytes);
    bytes += m_DecodeBuffer.capacity() * sizeof(int16_t);
    bytes += m_OwnedCompressedData.capacity();
    if (m_Stream) {
        const int availBytes = SDL_GetAudioStreamAvailable(m_Stream);
        if (availBytes > 0) {
            bytes += static_cast<size_t>(availBytes);
        }
    }
    return bytes;
}

} // namespace Engine
