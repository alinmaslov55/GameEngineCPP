#include "Engine/Animation/Animator.h"
#include "Engine/Renderer/SpriteRenderer.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneManager.h"
#include "Engine/Utils/Logger.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <glm/glm.hpp>

namespace Engine {

size_t Animator::TransparentStringHash::operator()(std::string_view sv) const noexcept {
    return std::hash<std::string_view>{}(sv);
}

const Animator::ClipMap& Animator::GetClips() const noexcept {
    return m_Clips;
}

std::shared_ptr<AnimationClip> Animator::GetCurrentClip() const noexcept {
    return m_CurrentClip;
}

bool Animator::IsPreviewPlaying() const noexcept {
    return m_IsPreviewPlaying;
}

void Animator::SetDirectionalScheme(DirectionalScheme scheme) noexcept {
    if (m_DirectionalScheme != scheme) {
        ENGINE_CORE_DEBUG("Animator: DirectionalScheme changed {} -> {}",
                          static_cast<int>(m_DirectionalScheme), static_cast<int>(scheme));
    }
    m_DirectionalScheme = scheme;
}

DirectionalScheme Animator::GetDirectionalScheme() const noexcept {
    return m_DirectionalScheme;
}

void Animator::SetPlaybackSpeed(float speedMultiplier) noexcept {
    if (speedMultiplier < 0.0f) {
        ENGINE_CORE_WARN("Animator: Clamped negative playback speed {} -> 0.0", speedMultiplier);
    }
    m_PlaybackSpeed = std::max(0.0f, speedMultiplier);
}

float Animator::GetPlaybackSpeed() const noexcept {
    return m_PlaybackSpeed;
}

void Animator::SetHysteresisDegrees(float degrees) noexcept {
    if (degrees < 0.0f || degrees > 45.0f) {
        ENGINE_CORE_WARN("Animator: Clamped hysteresis {} deg to [0.0, 45.0]", degrees);
    }
    m_HysteresisDegrees = std::clamp(degrees, 0.0f, 45.0f);
}

float Animator::GetHysteresisDegrees() const noexcept {
    return m_HysteresisDegrees;
}

bool Animator::IsOneShotPlaying() const noexcept {
    return m_IsOneShotPlaying;
}

int Animator::GetCurrentOneShotPriority() const noexcept {
    return m_IsOneShotPlaying ? m_OneShotPriority : 0;
}

const std::string& Animator::GetCurrentStateName() const noexcept {
    return m_CurrentBaseState;
}

const std::string& Animator::GetCurrentClipName() const noexcept {
    return m_CurrentClipName;
}

FacingDirection Animator::GetCurrentFacingDirection() const noexcept {
    return m_CurrentFacingDirection;
}

void Animator::SetCurrentFacingDirection(FacingDirection dir) noexcept {
    m_CurrentFacingDirection = dir;
}

uint32_t Animator::GetCurrentFrameIndex() const noexcept {
    return m_CurrentFrameIndex;
}

float Animator::GetCurrentTime() const noexcept {
    return m_CurrentTime;
}

bool Animator::GetCurrentFlipX() const noexcept {
    return m_CurrentFlipX;
}

glm::vec2 Animator::GetEventSocketOffset(const AnimationEvent& ev) const noexcept {
    return m_CurrentFlipX ? glm::vec2(-ev.SocketOffset.x, ev.SocketOffset.y) : ev.SocketOffset;
}

void Animator::OnPoolAcquire() {
    ENGINE_CORE_TRACE_FUNC();
    ResetState();
}

void Animator::OnPoolRelease() {
    ENGINE_CORE_TRACE_FUNC();
    ResetState();
}

void Animator::AddClip(const std::shared_ptr<AnimationClip>& clip) {
    ENGINE_CORE_TRACE_FUNC();
    if (!clip) {
        ENGINE_CORE_WARN("Animator: Attempted to add null AnimationClip");
        return;
    }
    [[maybe_unused]] const size_t frameCount = clip->GetFrameCount();
    ENGINE_CORE_DEBUG("Animator: Added clip '{}' ({} frames, total duration: {:.3f}s, loop: {})",
                      clip->name, frameCount, clip->GetTotalDuration(), clip->loop);
    m_Clips[clip->name] = clip;

    auto assignSlot = [&](std::string_view baseState, FacingDirection dir, uint8_t rank) {
        if (baseState.empty()) {
            return;
        }
        auto it = m_DirectionalTable.find(baseState);
        if (it == m_DirectionalTable.end()) {
            it = m_DirectionalTable.emplace(std::string(baseState), DirectionalSlots{}).first;
        }
        auto& slot = it->second[static_cast<size_t>(dir)];
        if (!slot.Clip || rank <= slot.Priority || slot.Clip->name == clip->name) {
            slot.Clip = clip;
            slot.Priority = rank;
        }
    };

    // Exact base clip name maps to FacingDirection::None (0)
    assignSlot(clip->name, FacingDirection::None, 0);

    // Directional suffixes matching ResolveClip priority order
    struct SuffixRule {
        std::string_view Suffix;
        FacingDirection TargetDir;
        uint8_t Rank;
        FacingDirection SecondaryDir;
        uint8_t SecondaryRank;
    };
    static constexpr SuffixRule kSuffixRules[] = {
        { "_Down",     FacingDirection::Down, 0, FacingDirection::Diag, 13 },
        { "_down",     FacingDirection::Down, 1, FacingDirection::Diag, 14 },
        { "_d",        FacingDirection::Down, 2, FacingDirection::Diag, 15 },
        { "_Front",    FacingDirection::Down, 3, FacingDirection::None, 255 },
        { "_front",    FacingDirection::Down, 4, FacingDirection::None, 255 },
        { "_South",    FacingDirection::Down, 5, FacingDirection::None, 255 },
        { "_south",    FacingDirection::Down, 6, FacingDirection::None, 255 },

        { "_Up",       FacingDirection::Up,   0, FacingDirection::None, 255 },
        { "_up",       FacingDirection::Up,   1, FacingDirection::None, 255 },
        { "_u",        FacingDirection::Up,   2, FacingDirection::None, 255 },
        { "_Back",     FacingDirection::Up,   3, FacingDirection::None, 255 },
        { "_back",     FacingDirection::Up,   4, FacingDirection::None, 255 },
        { "_North",    FacingDirection::Up,   5, FacingDirection::None, 255 },
        { "_north",    FacingDirection::Up,   6, FacingDirection::None, 255 },

        { "_Side",     FacingDirection::Side, 0, FacingDirection::Diag, 10 },
        { "_side",     FacingDirection::Side, 1, FacingDirection::Diag, 11 },
        { "_s",        FacingDirection::Side, 2, FacingDirection::Diag, 12 },
        { "_Right",    FacingDirection::Side, 3, FacingDirection::None, 255 },
        { "_right",    FacingDirection::Side, 4, FacingDirection::None, 255 },
        { "_East",     FacingDirection::Side, 5, FacingDirection::None, 255 },
        { "_east",     FacingDirection::Side, 6, FacingDirection::None, 255 },

        { "_Diag",     FacingDirection::Diag, 0, FacingDirection::None, 255 },
        { "_diag",     FacingDirection::Diag, 1, FacingDirection::None, 255 },
        { "_Diagonal", FacingDirection::Diag, 2, FacingDirection::None, 255 },
        { "_diagonal", FacingDirection::Diag, 3, FacingDirection::None, 255 },
    };

    const std::string_view fullName(clip->name);
    for (const auto& rule : kSuffixRules) {
        if (fullName.size() > rule.Suffix.size() && fullName.ends_with(rule.Suffix)) {
            const std::string_view base = fullName.substr(0, fullName.size() - rule.Suffix.size());
            assignSlot(base, rule.TargetDir, rule.Rank);
            if (rule.SecondaryRank < 255) {
                assignSlot(base, rule.SecondaryDir, rule.SecondaryRank);
            }
            break;
        }
    }
}

std::shared_ptr<AnimationClip> Animator::GetClip(std::string_view name) const {
    auto it = m_Clips.find(name);
    if (it != m_Clips.end()) {
        return it->second;
    }
    return nullptr;
}

void Animator::Play(std::string_view clipName) {
    if (m_CurrentClipName == clipName && m_CurrentClip) {
        return;
    }

    auto it = m_Clips.find(clipName);
    if (it == m_Clips.end()) {
        ENGINE_CORE_WARN("Animator: Clip '{}' not found", clipName);
        return;
    }

    ENGINE_CORE_TRACE("Animator: Playing clip '{}'", clipName);
    m_PlayGeneration++;
    m_CurrentClipName.assign(clipName.data(), clipName.size());
    m_CurrentBaseState = m_CurrentClipName;
    m_CurrentClip = it->second;
    m_CurrentTime = 0.0f;
    m_CurrentFrameIndex = 0;
    m_IsOneShotPlaying = false;
    m_OneShotPriority = 0;
    m_Frame0Fired = false;
    m_LastAppliedClip = nullptr;
    m_LastAppliedFrame = ~0u;

    if (auto* sr = ResolveSpriteRenderer()) {
        if (sr->GetFlipX() && !m_CurrentFlipX) {
            m_CurrentFlipX = sr->GetFlipX();
        }
    }

    UpdateSpriteRenderer();
}

void Animator::Stop() noexcept {
    ENGINE_CORE_TRACE_FUNC();
    if (m_CurrentClip) {
        ENGINE_CORE_DEBUG("Animator: Stopping clip '{}'", m_CurrentClipName);
    }
    ResetState();
}

void Animator::SetCurrentFrameIndex(uint32_t frameIndex) {
    ScrubToFrame(frameIndex, false);
}

void Animator::SetPreviewPlaying(bool playing) {
    if (playing && !m_CurrentClip) {
        if (!m_Clips.empty()) {
            Play(m_Clips.begin()->first);
        } else {
            ENGINE_CORE_WARN("Animator::SetPreviewPlaying(true) called with no clips registered");
        }
    }
    if (m_IsPreviewPlaying != playing) {
        ENGINE_CORE_DEBUG("Animator: Preview playing set to {}", playing);
    }
    m_IsPreviewPlaying = playing;
}

void Animator::ScrubToFrame(uint32_t frameIndex, bool triggerEvents) {
    ENGINE_CORE_TRACE_FUNC();
    if (!m_CurrentClip) {
        ENGINE_CORE_WARN("Animator::ScrubToFrame called with no active clip");
        return;
    }
    const size_t frameCount = m_CurrentClip->GetFrameCount();
    if (frameCount == 0) {
        ENGINE_CORE_WARN("Animator::ScrubToFrame: Active clip '{}' has 0 frames", m_CurrentClipName);
        return;
    }

    if (frameIndex >= frameCount) {
        ENGINE_CORE_WARN("Animator::ScrubToFrame: frameIndex {} clamped to {} for clip '{}'",
                         frameIndex, frameCount - 1, m_CurrentClipName);
    }
    m_IsPreviewPlaying = false;
    m_CurrentFrameIndex = std::min(frameIndex, static_cast<uint32_t>(frameCount - 1));
    m_CurrentTime = 0.0f;
    m_LastAppliedFrame = ~0u;
    ENGINE_CORE_DEBUG("Animator: Scrubbed '{}' to frame {} (triggerEvents={})",
                      m_CurrentClipName, m_CurrentFrameIndex, triggerEvents);

    if (triggerEvents) {
        TriggerFrameEvents(m_CurrentFrameIndex);
    }
    UpdateSpriteRenderer();
}

void Animator::SetCurrentFlipX(bool flipX) {
    if (m_CurrentFlipX == flipX) {
        return;
    }
    ENGINE_CORE_TRACE("Animator: FlipX changed {} -> {}", m_CurrentFlipX, flipX);
    m_CurrentFlipX = flipX;
    if (auto* sr = ResolveSpriteRenderer()) {
        sr->SetFlipX(m_CurrentFlipX);
    }
}

uint32_t Animator::AddEventListener(AnimEventCallback callback) {
    ENGINE_CORE_TRACE_FUNC();
    if (!callback) {
        ENGINE_CORE_WARN("Animator::AddEventListener ignored null callback");
        return 0;
    }
    const uint32_t handle = m_NextListenerHandle++;
    if (m_EventDispatchDepth > 0) {
        m_PendingAddListeners.push_back({ handle, std::move(callback), false });
    } else {
        m_EventListeners.push_back({ handle, std::move(callback), false });
    }
    ENGINE_CORE_DEBUG("Animator: Added event listener handle {} (deferred={})", handle, m_EventDispatchDepth > 0);
    return handle;
}

bool Animator::RemoveEventListener(uint32_t handle) {
    ENGINE_CORE_TRACE_FUNC();
    if (m_EventDispatchDepth > 0) {
        for (auto& entry : m_EventListeners) {
            if (entry.Handle == handle && !entry.PendingRemoval) {
                entry.PendingRemoval = true;
                m_EventListenersHavePendingRemovals = true;
                ENGINE_CORE_DEBUG("Animator: Scheduled removal of event listener handle {}", handle);
                return true;
            }
        }
        for (size_t i = 0; i < m_PendingAddListeners.size(); ++i) {
            if (m_PendingAddListeners[i].Handle == handle) {
                m_PendingAddListeners.erase(m_PendingAddListeners.begin() + static_cast<ptrdiff_t>(i));
                ENGINE_CORE_DEBUG("Animator: Removed pending event listener handle {}", handle);
                return true;
            }
        }
        ENGINE_CORE_WARN("Animator::RemoveEventListener: Handle {} not found", handle);
        return false;
    }

    for (size_t i = 0; i < m_EventListeners.size(); ++i) {
        if (m_EventListeners[i].Handle == handle) {
            m_EventListeners.erase(m_EventListeners.begin() + static_cast<ptrdiff_t>(i));
            ENGINE_CORE_DEBUG("Animator: Removed event listener handle {}", handle);
            return true;
        }
    }
    ENGINE_CORE_WARN("Animator::RemoveEventListener: Handle {} not found", handle);
    return false;
}

void Animator::ClearEventListeners() noexcept {
    ENGINE_CORE_TRACE_FUNC();
    if (m_EventDispatchDepth > 0) {
        for (auto& entry : m_EventListeners) {
            entry.PendingRemoval = true;
        }
        m_PendingAddListeners.clear();
        m_EventListenersHavePendingRemovals = !m_EventListeners.empty();
        ENGINE_CORE_DEBUG("Animator: Scheduled deferred clear of {} event listeners", m_EventListeners.size());
        return;
    }
    ENGINE_CORE_DEBUG("Animator: Cleared {} event listeners", m_EventListeners.size());
    m_EventListeners.clear();
}

size_t Animator::GetEventListenerCount() const noexcept {
    if (!m_EventListenersHavePendingRemovals) {
        return m_EventListeners.size() + m_PendingAddListeners.size();
    }
    size_t live = m_PendingAddListeners.size();
    for (const auto& entry : m_EventListeners) {
        if (!entry.PendingRemoval) {
            ++live;
        }
    }
    return live;
}

void Animator::CompactRemovedEventListeners() noexcept {
    if (m_EventListenersHavePendingRemovals) {
        std::erase_if(m_EventListeners, [](const EventListenerEntry& e) {
            return e.PendingRemoval;
        });
        m_EventListenersHavePendingRemovals = false;
    }
    if (!m_PendingAddListeners.empty()) {
        m_EventListeners.reserve(m_EventListeners.size() + m_PendingAddListeners.size());
        for (auto& pending : m_PendingAddListeners) {
            m_EventListeners.push_back(std::move(pending));
        }
        m_PendingAddListeners.clear();
    }
}

void Animator::TriggerFrameEvents(uint32_t frameIndex) {
    if (!m_CurrentClip || m_EventListeners.empty() || m_CurrentClip->Events.empty()) {
        return;
    }

    constexpr size_t kStackCap = 8;
    std::array<const AnimationEvent*, kStackCap> matchedPtrs{};
    size_t matchCount = 0;
    std::vector<AnimationEvent> overflowEvents;

    for (const auto& ev : m_CurrentClip->Events) {
        if (ev.FrameIndex != frameIndex) {
            continue;
        }
        if (matchCount < kStackCap) {
            matchedPtrs[matchCount] = &ev;
        } else {
            if (overflowEvents.empty()) {
                overflowEvents.reserve(kStackCap * 2);
                for (size_t i = 0; i < kStackCap; ++i) {
                    overflowEvents.push_back(*matchedPtrs[i]);
                }
            }
            overflowEvents.push_back(ev);
        }
        ++matchCount;
    }

    if (matchCount == 0) {
        return;
    }

    const uint64_t startGen = m_PlayGeneration;
    if (matchCount == 1) {
        const AnimationEvent evCopy = *matchedPtrs[0];
        DispatchEvent(evCopy);
        return;
    }

    if (matchCount <= kStackCap) {
        std::array<AnimationEvent, kStackCap> stackCopies;
        for (size_t i = 0; i < matchCount; ++i) {
            stackCopies[i] = *matchedPtrs[i];
        }
        for (size_t i = 0; i < matchCount; ++i) {
            if (m_PlayGeneration != startGen) {
                break;
            }
            DispatchEvent(stackCopies[i]);
        }
        return;
    }

    for (const auto& ev : overflowEvents) {
        if (m_PlayGeneration != startGen) {
            break;
        }
        DispatchEvent(ev);
    }
}

void Animator::DispatchEvent(const AnimationEvent& ev) {
    if (m_EventListeners.empty()) {
        return;
    }

    struct DispatchScope {
        Animator& Self;
        explicit DispatchScope(Animator& s) noexcept : Self(s) { ++Self.m_EventDispatchDepth; }
        ~DispatchScope() noexcept {
            if (--Self.m_EventDispatchDepth == 0) {
                Self.CompactRemovedEventListeners();
            }
        }
    } scope(*this);

    const uint64_t startGen = m_PlayGeneration;
    const size_t initialCount = m_EventListeners.size();
    ENGINE_CORE_DEBUG("Animator: Dispatching event '{}' on frame {} ({} listeners)",
                      ev.EventID, ev.FrameIndex, initialCount);
    for (size_t i = 0; i < initialCount; ++i) {
        if (m_PlayGeneration != startGen) {
            break;
        }
        const auto& entry = m_EventListeners[i];
        if (entry.PendingRemoval || !entry.Callback) {
            continue;
        }
        entry.Callback(ev.EventID, ev);
    }
}

void Animator::ResetState() noexcept {
    m_PlayGeneration++;
    m_CurrentClip = nullptr;
    m_CurrentClipName.clear();
    m_CurrentBaseState.clear();
    m_CachedSpriteRenderer = nullptr;
    m_CachedComponentRevision = 0;
    m_LastAppliedClip = nullptr;
    m_LastAppliedFrame = ~0u;
    m_CurrentTime = 0.0f;
    m_CurrentFrameIndex = 0;
    m_IsOneShotPlaying = false;
    m_OneShotPriority = 0;
    m_OneShotFallbackState = "Idle";
    m_QueuedLoopState.clear();
    m_CurrentFlipX = false;
    m_Frame0Fired = false;
    m_IsPreviewPlaying = false;
    m_PlaybackSpeed = 1.0f;
}

void Animator::GetCameraBasis(glm::vec3& outRightXZ, glm::vec3& outForwardXZ) const {
    outRightXZ = glm::vec3(1.0f, 0.0f, 0.0f);
    outForwardXZ = glm::vec3(0.0f, 0.0f, -1.0f);

    const GameObject* go = GetGameObject();
    if (go) {
        if (const auto* scene = go->GetScene()) {
            const auto& cam = scene->GetActiveCamera();
            if (glm::dot(cam.GetRightXZ(), cam.GetRightXZ()) > 1e-4f && glm::dot(cam.GetForwardXZ(), cam.GetForwardXZ()) > 1e-4f) {
                outRightXZ = cam.GetRightXZ();
                outForwardXZ = cam.GetForwardXZ();
                return;
            }
        }
    }

    if (auto activeScene = SceneManager::GetActiveScene()) {
        const auto& cam = activeScene->GetActiveCamera();
        if (glm::dot(cam.GetRightXZ(), cam.GetRightXZ()) > 1e-4f && glm::dot(cam.GetForwardXZ(), cam.GetForwardXZ()) > 1e-4f) {
            outRightXZ = cam.GetRightXZ();
            outForwardXZ = cam.GetForwardXZ();
        }
    }
}

FacingDirection Animator::ResolveDirection(
    const glm::vec2& facingXZ,
    const glm::vec3& camRightXZ,
    const glm::vec3& camForwardXZ,
    FacingDirection currentDirection,
    float hysteresisDegrees,
    DirectionalScheme scheme,
    bool* outFlipX) {
    if (scheme == DirectionalScheme::Omni_1Way) {
        if (outFlipX) {
            *outFlipX = false;
        }
        return FacingDirection::None;
    }

    const float lenSq = facingXZ.x * facingXZ.x + facingXZ.y * facingXZ.y;
    if (lenSq < 1e-6f) {
        // Keep existing *outFlipX if provided rather than zeroing it
        return (currentDirection != FacingDirection::None) ? currentDirection : FacingDirection::Down;
    }

    const glm::vec3 worldDir = glm::normalize(glm::vec3(facingXZ.x, 0.0f, facingXZ.y));
    const glm::vec3 rAxis = (glm::dot(camRightXZ, camRightXZ) > 1e-4f) ? glm::normalize(camRightXZ) : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 fAxis = (glm::dot(camForwardXZ, camForwardXZ) > 1e-4f) ? glm::normalize(camForwardXZ) : glm::vec3(0.0f, 0.0f, -1.0f);

    const float screenX = glm::dot(worldDir, rAxis);
    const float screenY = glm::dot(worldDir, fAxis);

    if (std::abs(screenX) < 1e-6f && std::abs(screenY) < 1e-6f) {
        return (currentDirection != FacingDirection::None) ? currentDirection : FacingDirection::Down;
    }

    float angleDeg = glm::degrees(std::atan2(screenY, screenX));
    if (angleDeg < 0.0f) {
        angleDeg += 360.0f;
    }

    const float h = std::clamp(hysteresisDegrees * 0.5f, 0.0f, 22.5f);

    if (scheme == DirectionalScheme::FrontBack_2Way) {
        FacingDirection resolved = currentDirection;
        if (currentDirection == FacingDirection::Front) {
            if (angleDeg > h && angleDeg < (180.0f - h)) {
                resolved = FacingDirection::Back;
            } else {
                resolved = FacingDirection::Front;
            }
        } else if (currentDirection == FacingDirection::Back) {
            if (angleDeg > (180.0f + h) && angleDeg < (360.0f - h)) {
                resolved = FacingDirection::Front;
            } else {
                resolved = FacingDirection::Back;
            }
        } else {
            resolved = (angleDeg >= 0.0f && angleDeg < 180.0f) ? FacingDirection::Back : FacingDirection::Front;
        }

        if (outFlipX) {
            *outFlipX = (screenX < 0.0f);
        }
        return resolved;
    }

    // Cardinal_4Way
    FacingDirection resolved = FacingDirection::None;

    if (currentDirection == FacingDirection::Down) {
        if (angleDeg >= (225.0f - h) && angleDeg <= (315.0f + h)) {
            resolved = FacingDirection::Down;
        }
    } else if (currentDirection == FacingDirection::Up) {
        if (angleDeg >= (45.0f - h) && angleDeg <= (135.0f + h)) {
            resolved = FacingDirection::Up;
        }
    } else if (currentDirection == FacingDirection::Side) {
        const bool inEast = (angleDeg >= (315.0f - h)) || (angleDeg <= (45.0f + h));
        const bool inWest = (angleDeg >= (135.0f - h)) && (angleDeg <= (225.0f + h));
        if (inEast || inWest) {
            resolved = FacingDirection::Side;
        }
    }

    if (resolved == FacingDirection::None) {
        if (angleDeg >= 45.0f && angleDeg < 135.0f) {
            resolved = FacingDirection::Up;
        } else if (angleDeg >= 135.0f && angleDeg < 225.0f) {
            resolved = FacingDirection::Side;
        } else if (angleDeg >= 225.0f && angleDeg < 315.0f) {
            resolved = FacingDirection::Down;
        } else {
            resolved = FacingDirection::Side;
        }
    }

    if (outFlipX) {
        if (resolved == FacingDirection::Side) {
            *outFlipX = (screenX < 0.0f);
        } else {
            *outFlipX = false;
        }
    }

    return resolved;
}

std::shared_ptr<AnimationClip> Animator::ResolveClip(std::string_view stateName, FacingDirection dir) const noexcept {
    if (const auto it = m_DirectionalTable.find(stateName); it != m_DirectionalTable.end()) {
        const size_t dirIdx = static_cast<size_t>(dir);
        if (dirIdx < 5 && it->second[dirIdx].Clip) {
            return it->second[dirIdx].Clip;
        }
        if (it->second[0].Clip) {
            return it->second[0].Clip;
        }
    }

    // Cold fallback: case-insensitive match on base state name
    for (const auto& [name, clip] : m_Clips) {
        if (name.size() == stateName.size()) {
            bool match = true;
            for (size_t i = 0; i < stateName.size(); ++i) {
                if (std::tolower(static_cast<unsigned char>(name[i])) !=
                    std::tolower(static_cast<unsigned char>(stateName[i]))) {
                    match = false;
                    break;
                }
            }
            if (match) {
                return clip;
            }
        }
    }

    return nullptr;
}

void Animator::ApplyResolvedState(std::string_view stateName,
                                  const glm::vec2& facingXZ,
                                  FacingDirection newDir,
                                  bool flipX,
                                  const std::shared_ptr<AnimationClip>& resolvedClip,
                                  bool forceRestart) {
    if (m_CurrentBaseState != stateName) {
        m_CurrentBaseState.assign(stateName.data(), stateName.size());
    }
    m_LastFacingXZ = facingXZ;
    m_CurrentFacingDirection = newDir;
    m_CurrentFlipX = flipX;

    if (!resolvedClip) {
        ENGINE_CORE_WARN("Animator: No matching clip found for state '{}' and direction {}",
                         stateName, static_cast<int>(newDir));
        return;
    }

    if (resolvedClip.get() != m_CurrentClip.get() || forceRestart) {
        ENGINE_CORE_DEBUG("Animator: Applying state '{}' -> clip '{}' (dir={}, flipX={}, forceRestart={})",
                          stateName, resolvedClip->name, static_cast<int>(newDir), flipX, forceRestart);
        m_PlayGeneration++;
        m_CurrentClip = resolvedClip;
        m_CurrentClipName = resolvedClip->name;
        m_CurrentTime = 0.0f;
        m_CurrentFrameIndex = 0;
        m_IsOneShotPlaying = false;
        m_OneShotPriority = 0;
        m_Frame0Fired = false;
        m_LastAppliedClip = nullptr;
        m_LastAppliedFrame = ~0u;
    }

    UpdateSpriteRenderer();
}

void Animator::PlayState(std::string_view stateName, const glm::vec2& facingXZ, bool forceRestart) {
    if (m_IsOneShotPlaying && !forceRestart) {
        if (m_QueuedLoopState != stateName) {
            ENGINE_CORE_TRACE("Animator: Queued loop state '{}' while OneShot '{}' plays", stateName, m_CurrentClipName);
            m_QueuedLoopState.assign(stateName.data(), stateName.size());
        }
        m_LastFacingXZ = facingXZ;
        return;
    }

    // Ultra-fast early out for Omni_1Way when state is unchanged
    if (!forceRestart && m_CurrentClip &&
        m_DirectionalScheme == DirectionalScheme::Omni_1Way &&
        m_CurrentBaseState == stateName &&
        m_CurrentFacingDirection == FacingDirection::None &&
        !m_CurrentFlipX) {
        m_LastFacingXZ = facingXZ;
        return;
    }

    glm::vec3 camRight{ 1.0f, 0.0f, 0.0f };
    glm::vec3 camForward{ 0.0f, 0.0f, -1.0f };
    GetCameraBasis(camRight, camForward);

    bool flipX = m_CurrentFlipX;
    const FacingDirection newDir = ResolveDirection(facingXZ, camRight, camForward, m_CurrentFacingDirection,
                                                    m_HysteresisDegrees, m_DirectionalScheme, &flipX);

    // Fast early out when (stateName, facingDir, flipX) is unchanged and !forceRestart
    if (!forceRestart && m_CurrentClip &&
        m_CurrentBaseState == stateName &&
        newDir == m_CurrentFacingDirection) {
        m_LastFacingXZ = facingXZ;
        if (flipX != m_CurrentFlipX) {
            m_CurrentFlipX = flipX;
            if (auto* sr = ResolveSpriteRenderer()) {
                sr->SetFlipX(m_CurrentFlipX);
            }
        }
        return;
    }

    const std::shared_ptr<AnimationClip> resolvedClip = ResolveClip(stateName, newDir);
    ApplyResolvedState(stateName, facingXZ, newDir, flipX, resolvedClip, forceRestart);
}

void Animator::PlayOneShot(std::string_view stateName, const glm::vec2& facingXZ,
                           std::string_view fallbackLoopState, int priority) {
    ENGINE_CORE_TRACE_FUNC();
    if (m_IsOneShotPlaying && priority < m_OneShotPriority) {
        ENGINE_CORE_DEBUG("Animator: Ignored OneShot '{}' (priority {} < active priority {})",
                          stateName, priority, m_OneShotPriority);
        return;
    }

    glm::vec3 camRight{ 1.0f, 0.0f, 0.0f };
    glm::vec3 camForward{ 0.0f, 0.0f, -1.0f };
    GetCameraBasis(camRight, camForward);

    bool flipX = m_CurrentFlipX;
    const FacingDirection newDir = ResolveDirection(facingXZ, camRight, camForward, m_CurrentFacingDirection,
                                                    m_HysteresisDegrees, m_DirectionalScheme, &flipX);

    const std::shared_ptr<AnimationClip> resolvedClip = ResolveClip(stateName, newDir);
    if (!resolvedClip) {
        ENGINE_CORE_WARN("Animator: OneShot clip not found for state '{}'", stateName);
        return;
    }

    ENGINE_CORE_DEBUG("Animator: Playing OneShot '{}' -> clip '{}' (dir={}, flipX={}, priority={}, fallback='{}')",
                      stateName, resolvedClip->name, static_cast<int>(newDir), flipX, priority, fallbackLoopState);
    m_PlayGeneration++;
    m_IsOneShotPlaying = true;
    m_OneShotPriority = priority;
    if (m_OneShotFallbackState != fallbackLoopState) {
        m_OneShotFallbackState.assign(fallbackLoopState.data(), fallbackLoopState.size());
    }
    m_LastFacingXZ = facingXZ;
    m_CurrentFacingDirection = newDir;
    m_CurrentFlipX = flipX;
    m_CurrentClip = resolvedClip;
    m_CurrentClipName = resolvedClip->name;
    m_CurrentTime = 0.0f;
    m_CurrentFrameIndex = 0;
    m_Frame0Fired = false;
    m_LastAppliedClip = nullptr;
    m_LastAppliedFrame = ~0u;

    UpdateSpriteRenderer();
}

void Animator::Update(float deltaTime) {
    if (!std::isfinite(deltaTime)) {
        ENGINE_CORE_WARN("Animator::Update ignored non-finite deltaTime");
        return;
    }
    if (!m_CurrentClip || deltaTime <= 0.0f || !std::isfinite(m_PlaybackSpeed) || m_PlaybackSpeed <= 0.0f) {
        return;
    }

    const size_t frameCount = m_CurrentClip->GetFrameCount();
    if (frameCount == 0) {
        return;
    }

    // Trigger Frame 0 events on the very first update of this clip/cycle
    if (!m_Frame0Fired && m_CurrentFrameIndex == 0) {
        m_Frame0Fired = true;
        const auto clipBefore = m_CurrentClip;
        const uint64_t genBefore = m_PlayGeneration;
        TriggerFrameEvents(0);
        if (!m_CurrentClip || m_CurrentClip != clipBefore || m_PlayGeneration != genBefore) {
            UpdateSpriteRenderer();
            return;
        }
    }

    constexpr float kMaxDeltaTime = 0.5f;
    const float clampedDelta = std::min(deltaTime, kMaxDeltaTime);
    const float effectiveDelta = clampedDelta * m_PlaybackSpeed;
    m_CurrentTime += effectiveDelta;

    auto getFrameDuration = [&](uint32_t idx) -> float {
        if (!m_CurrentClip->Frames.empty() && idx < m_CurrentClip->Frames.size()) {
            return std::max(1e-4f, m_CurrentClip->Frames[idx].DurationSeconds);
        }
        return std::max(1e-4f, m_CurrentClip->frameDuration);
    };

    float currentDuration = getFrameDuration(m_CurrentFrameIndex);
    bool changed = false;
    uint32_t iterations = 0;
    constexpr uint32_t kMaxIterations = 64;

    while (m_CurrentTime >= currentDuration && iterations++ < kMaxIterations) {
        m_CurrentTime -= currentDuration;
        m_CurrentFrameIndex++;
        changed = true;

        if (m_CurrentFrameIndex >= frameCount) {
            if (m_IsOneShotPlaying) {
                m_IsOneShotPlaying = false;
                m_OneShotPriority = 0;
                m_CurrentFrameIndex = static_cast<uint32_t>(frameCount - 1);
                m_CurrentTime = 0.0f;
                m_Frame0Fired = false;

                std::string returnState = std::move(m_QueuedLoopState);
                m_QueuedLoopState.clear();

                glm::vec3 camRight{ 1.0f, 0.0f, 0.0f };
                glm::vec3 camForward{ 0.0f, 0.0f, -1.0f };
                GetCameraBasis(camRight, camForward);
                bool flipX = m_CurrentFlipX;
                const FacingDirection dir = ResolveDirection(m_LastFacingXZ, camRight, camForward,
                                                             m_CurrentFacingDirection, m_HysteresisDegrees,
                                                             m_DirectionalScheme, &flipX);

                std::shared_ptr<AnimationClip> nextClip = !returnState.empty() ? ResolveClip(returnState, dir) : nullptr;
                if (!nextClip) {
                    returnState = m_OneShotFallbackState;
                    if (!returnState.empty()) {
                        nextClip = ResolveClip(returnState, dir);
                    }
                }

                if (!returnState.empty()) {
                    ENGINE_CORE_DEBUG("Animator: OneShot finished; returning to state '{}'", returnState);
                    ApplyResolvedState(returnState, m_LastFacingXZ, dir, flipX, nextClip, /*forceRestart=*/true);
                    return;
                }
                break;
            } else if (m_CurrentClip->loop) {
                m_CurrentFrameIndex = 0;
                const auto clipBefore = m_CurrentClip;
                const uint64_t genBefore = m_PlayGeneration;
                TriggerFrameEvents(0);
                if (!m_CurrentClip || m_CurrentClip != clipBefore || m_PlayGeneration != genBefore) {
                    UpdateSpriteRenderer();
                    return;
                }
            } else {
                m_CurrentFrameIndex = static_cast<uint32_t>(frameCount - 1);
                m_CurrentTime = 0.0f;
                break;
            }
        } else {
            const auto clipBefore = m_CurrentClip;
            const uint64_t genBefore = m_PlayGeneration;
            TriggerFrameEvents(m_CurrentFrameIndex);
            if (!m_CurrentClip || m_CurrentClip != clipBefore || m_PlayGeneration != genBefore) {
                UpdateSpriteRenderer();
                return;
            }
        }
        currentDuration = getFrameDuration(m_CurrentFrameIndex);
    }

    if (iterations >= kMaxIterations && currentDuration > 0.0f) {
        ENGINE_CORE_WARN("Animator::Update: Frame iteration cap ({}) reached on clip '{}'; clamping excess time",
                         kMaxIterations, m_CurrentClipName);
        m_CurrentTime = std::fmod(m_CurrentTime, currentDuration);
    }

    if (changed) {
        UpdateSpriteRenderer();
    }
}

bool Animator::UpdateTimeStepParallel(float deltaTime) {
    if (!std::isfinite(deltaTime)) {
        ENGINE_CORE_WARN("Animator::UpdateTimeStepParallel ignored non-finite deltaTime");
        return true;
    }
    if (!m_CurrentClip || deltaTime <= 0.0f ||
        !std::isfinite(m_PlaybackSpeed) || m_PlaybackSpeed <= 0.0f) {
        return true;
    }

    const size_t frameCount = m_CurrentClip->GetFrameCount();
    if (frameCount == 0) {
        return true;
    }

    if ((!m_Frame0Fired && m_CurrentFrameIndex == 0) ||
        !m_CurrentClip->Events.empty() ||
        m_IsOneShotPlaying) {
        return false;
    }

    constexpr float kMaxDeltaTime = 0.5f;
    const float clampedDelta = std::min(deltaTime, kMaxDeltaTime);
    m_CurrentTime += clampedDelta * m_PlaybackSpeed;

    auto getFrameDuration = [&](uint32_t idx) -> float {
        if (!m_CurrentClip->Frames.empty() && idx < m_CurrentClip->Frames.size()) {
            return std::max(1e-4f, m_CurrentClip->Frames[idx].DurationSeconds);
        }
        return std::max(1e-4f, m_CurrentClip->frameDuration);
    };

    float currentDuration = getFrameDuration(m_CurrentFrameIndex);
    bool changed = false;
    uint32_t iterations = 0;
    constexpr uint32_t kMaxIterations = 64;

    while (m_CurrentTime >= currentDuration && iterations++ < kMaxIterations) {
        m_CurrentTime -= currentDuration;
        ++m_CurrentFrameIndex;
        changed = true;
        if (m_CurrentFrameIndex >= frameCount) {
            if (m_CurrentClip->loop) {
                m_CurrentFrameIndex = 0;
            } else {
                m_CurrentFrameIndex = static_cast<uint32_t>(frameCount - 1);
                m_CurrentTime = 0.0f;
                break;
            }
        }
        currentDuration = getFrameDuration(m_CurrentFrameIndex);
    }

    if (iterations >= kMaxIterations && currentDuration > 0.0f) {
        ENGINE_CORE_WARN("Animator::UpdateTimeStepParallel: Frame iteration cap ({}) reached on clip '{}'; clamping excess time",
                         kMaxIterations, m_CurrentClipName);
        m_CurrentTime = std::fmod(m_CurrentTime, currentDuration);
    }

    if (changed) {
        UpdateSpriteRenderer();
    }
    return true;
}

SpriteRenderer* Animator::ResolveSpriteRenderer() const noexcept {
    auto* go = GetGameObject();
    if (!go || !go->HasComponent<SpriteRenderer>()) {
        m_CachedSpriteRenderer = nullptr;
        m_CachedComponentRevision = 0;
        return nullptr;
    }
    const uint32_t revision = go->GetComponentRevision();
    if (!m_CachedSpriteRenderer || m_CachedComponentRevision != revision) {
        m_CachedSpriteRenderer = go->GetComponent<SpriteRenderer>();
        m_CachedComponentRevision = revision;
    }
    return m_CachedSpriteRenderer;
}

void Animator::UpdateSpriteRenderer() {
    if (!m_CurrentClip) {
        return;
    }

    auto* spriteRenderer = ResolveSpriteRenderer();
    if (!spriteRenderer) {
        return;
    }

    const AnimationClip* clipRaw = m_CurrentClip.get();
    if (clipRaw != m_LastAppliedClip || m_CurrentFrameIndex != m_LastAppliedFrame) {
        if (!clipRaw->Frames.empty() && m_CurrentFrameIndex < clipRaw->Frames.size()) {
            spriteRenderer->SetSubTexture(clipRaw->Frames[m_CurrentFrameIndex].SubTex);
        } else if (!clipRaw->frames.empty() && m_CurrentFrameIndex < clipRaw->frames.size()) {
            spriteRenderer->SetSubTexture(clipRaw->frames[m_CurrentFrameIndex]);
        }
        m_LastAppliedClip = clipRaw;
        m_LastAppliedFrame = m_CurrentFrameIndex;
    }

    if (spriteRenderer->GetFlipX() != m_CurrentFlipX) {
        spriteRenderer->SetFlipX(m_CurrentFlipX);
    }
}

} // namespace Engine
