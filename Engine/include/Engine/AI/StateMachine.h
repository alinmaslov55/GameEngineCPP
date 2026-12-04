#ifndef AI_STATEMACHINE_H
#define AI_STATEMACHINE_H

#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <unordered_map>
#include <type_traits>
#include <utility>

namespace Engine {

template<typename TContext>
class StateMachine {
public:
    struct State {
        std::function<void(TContext&)> OnEnter;
        std::function<void(TContext&, float dt)> OnUpdate;
        std::function<void(TContext&)> OnExit;
    };
    using StateMap = std::unordered_map<int, State>;

    StateMachine() = default;
    ~StateMachine() = default;

    StateMachine(const StateMachine& other)
        : m_OwnedStates(other.m_OwnedStates)
        , m_SharedStates(other.m_SharedStates)
        , m_PendingTransitions(other.m_PendingTransitions)
        , m_PendingHead(other.m_PendingHead)
        , m_PendingCount(other.m_PendingCount)
        , m_CurrentState(other.m_CurrentState)
        , m_PreviousState(other.m_PreviousState)
        , m_ElapsedInState(other.m_ElapsedInState)
        , m_HasInitialState(other.m_HasInitialState)
        , m_IsTransitioning(false) {
        m_ActiveState = m_HasInitialState ? FindStatePtr(m_CurrentState) : nullptr;
    }

    StateMachine& operator=(const StateMachine& other) {
        if (this != &other) {
            m_OwnedStates = other.m_OwnedStates;
            m_SharedStates = other.m_SharedStates;
            m_PendingTransitions = other.m_PendingTransitions;
            m_PendingHead = other.m_PendingHead;
            m_PendingCount = other.m_PendingCount;
            m_CurrentState = other.m_CurrentState;
            m_PreviousState = other.m_PreviousState;
            m_ElapsedInState = other.m_ElapsedInState;
            m_HasInitialState = other.m_HasInitialState;
            m_IsTransitioning = false;
            m_ActiveState = m_HasInitialState ? FindStatePtr(m_CurrentState) : nullptr;
        }
        return *this;
    }

    StateMachine(StateMachine&& other) noexcept
        : m_OwnedStates(std::move(other.m_OwnedStates))
        , m_SharedStates(std::move(other.m_SharedStates))
        , m_PendingTransitions(other.m_PendingTransitions)
        , m_PendingHead(other.m_PendingHead)
        , m_PendingCount(other.m_PendingCount)
        , m_CurrentState(other.m_CurrentState)
        , m_PreviousState(other.m_PreviousState)
        , m_ElapsedInState(other.m_ElapsedInState)
        , m_HasInitialState(other.m_HasInitialState)
        , m_IsTransitioning(false) {
        other.m_ActiveState = nullptr;
        other.m_HasInitialState = false;
        m_ActiveState = m_HasInitialState ? FindStatePtr(m_CurrentState) : nullptr;
    }

    StateMachine& operator=(StateMachine&& other) noexcept {
        if (this != &other) {
            m_OwnedStates = std::move(other.m_OwnedStates);
            m_SharedStates = std::move(other.m_SharedStates);
            m_PendingTransitions = other.m_PendingTransitions;
            m_PendingHead = other.m_PendingHead;
            m_PendingCount = other.m_PendingCount;
            m_CurrentState = other.m_CurrentState;
            m_PreviousState = other.m_PreviousState;
            m_ElapsedInState = other.m_ElapsedInState;
            m_HasInitialState = other.m_HasInitialState;
            m_IsTransitioning = false;
            other.m_ActiveState = nullptr;
            other.m_HasInitialState = false;
            m_ActiveState = m_HasInitialState ? FindStatePtr(m_CurrentState) : nullptr;
        }
        return *this;
    }

    void SetSharedStateTable(std::shared_ptr<const StateMap> sharedTable) noexcept {
        m_SharedStates = std::move(sharedTable);
        m_ActiveState = m_HasInitialState ? FindStatePtr(m_CurrentState) : nullptr;
    }

    void RegisterState(int stateID, State state) {
        m_SharedStates.reset();
        m_OwnedStates[stateID] = std::move(state);
        m_ActiveState = m_HasInitialState ? FindStatePtr(m_CurrentState) : nullptr;
    }

    template<typename TEnum>
    requires std::is_enum_v<TEnum>
    void RegisterState(TEnum stateID, State state) {
        RegisterState(static_cast<int>(stateID), std::move(state));
    }

    void TransitionTo(int nextStateID, TContext& ctx) {
        if (!FindStatePtr(nextStateID)) {
            return;
        }

        if (m_PendingCount < m_PendingTransitions.size()) {
            const size_t tail = (m_PendingHead + m_PendingCount) % m_PendingTransitions.size();
            m_PendingTransitions[tail] = nextStateID;
            ++m_PendingCount;
        } else {
            return;
        }

        if (m_IsTransitioning) {
            return;
        }

        struct ScopedTransitionGuard {
            bool& flag;
            size_t& head;
            size_t& count;
            ~ScopedTransitionGuard() noexcept {
                flag = false;
                head = 0;
                count = 0;
            }
        };

        m_IsTransitioning = true;
        ScopedTransitionGuard guard{ m_IsTransitioning, m_PendingHead, m_PendingCount };

        constexpr int kMaxChainedTransitions = 64;
        int steps = 0;
        while (m_PendingCount > 0 && steps < kMaxChainedTransitions) {
            const int targetStateID = m_PendingTransitions[m_PendingHead];
            m_PendingHead = (m_PendingHead + 1) % m_PendingTransitions.size();
            --m_PendingCount;
            ++steps;

            if (m_HasInitialState && m_CurrentState == targetStateID) {
                continue;
            }
            const State* targetState = FindStatePtr(targetStateID);
            if (!targetState) {
                continue;
            }

            if (m_HasInitialState && m_ActiveState && m_ActiveState->OnExit) {
                auto onExit = m_ActiveState->OnExit;
                onExit(ctx);
            }

            m_PreviousState = m_CurrentState;
            m_CurrentState = targetStateID;
            m_ElapsedInState = 0.0f;
            m_HasInitialState = true;

            // Re-lookup targetStateID after OnExit() in case OnExit() called RegisterState()
            m_ActiveState = FindStatePtr(targetStateID);
            if (m_ActiveState && m_ActiveState->OnEnter) {
                auto onEnter = m_ActiveState->OnEnter;
                onEnter(ctx);
            }
        }
    }

    template<typename TEnum>
    requires std::is_enum_v<TEnum>
    void TransitionTo(TEnum nextStateID, TContext& ctx) {
        TransitionTo(static_cast<int>(nextStateID), ctx);
    }

    void SetInitialState(int stateID, TContext& ctx) {
        TransitionTo(stateID, ctx);
    }

    template<typename TEnum>
    requires std::is_enum_v<TEnum>
    void SetInitialState(TEnum stateID, TContext& ctx) {
        SetInitialState(static_cast<int>(stateID), ctx);
    }

    void Update(TContext& ctx, float dt) {
        if (!m_HasInitialState || !m_ActiveState) {
            return;
        }
        const float safeDt = (std::isfinite(dt) && dt >= 0.0f) ? dt : 0.0f;
        m_ElapsedInState += safeDt;

        if (m_ActiveState->OnUpdate) {
            auto onUpdate = m_ActiveState->OnUpdate;
            onUpdate(ctx, safeDt);
        }
    }

    [[nodiscard]] int GetCurrentState() const noexcept { return m_CurrentState; }
    [[nodiscard]] int GetPreviousState() const noexcept { return m_PreviousState; }
    [[nodiscard]] float GetStateElapsedTime() const noexcept { return m_ElapsedInState; }
    [[nodiscard]] bool HasState(int stateID) const noexcept { return FindStatePtr(stateID) != nullptr; }
    [[nodiscard]] size_t GetRegisteredStateCount() const noexcept {
        return m_SharedStates ? m_SharedStates->size() : m_OwnedStates.size();
    }
    [[nodiscard]] bool HasActiveState() const noexcept { return m_HasInitialState; }

    template<typename TEnum>
    requires std::is_enum_v<TEnum>
    [[nodiscard]] bool IsInState(TEnum stateID) const noexcept {
        return m_HasInitialState && (m_CurrentState == static_cast<int>(stateID));
    }

private:
    [[nodiscard]] const State* FindStatePtr(int stateID) const noexcept {
        const StateMap& map = m_SharedStates ? *m_SharedStates : m_OwnedStates;
        auto it = map.find(stateID);
        return (it != map.end()) ? &it->second : nullptr;
    }

    StateMap m_OwnedStates;
    std::shared_ptr<const StateMap> m_SharedStates;
    const State* m_ActiveState = nullptr;
    std::array<int, 8> m_PendingTransitions{};
    size_t m_PendingHead = 0;
    size_t m_PendingCount = 0;
    int m_CurrentState = -1;
    int m_PreviousState = -1;
    float m_ElapsedInState = 0.0f;
    bool m_HasInitialState = false;
    bool m_IsTransitioning = false;
};

} // namespace Engine

#endif // AI_STATEMACHINE_H
