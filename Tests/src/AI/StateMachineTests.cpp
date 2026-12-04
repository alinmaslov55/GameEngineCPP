#include <gtest/gtest.h>
#include "Engine/AI/StateMachine.h"
#include <string>
#include <vector>

namespace {

enum class MonsterState {
    Chase = 0,
    Windup = 1,
    Leap = 2,
    Stunned = 3
};

struct MonsterAIContext {
    int Health = 100;
    float ChargeTime = 0.0f;
    std::vector<std::string> TraceLog;
};

TEST(StateMachineTest, StateRegistrationAndLifecycleHooks) {
    Engine::StateMachine<MonsterAIContext> fsm;
    MonsterAIContext ctx;

    fsm.RegisterState(MonsterState::Chase, {
        .OnEnter = [](MonsterAIContext& c) { c.TraceLog.emplace_back("Chase:Enter"); },
        .OnUpdate = [](MonsterAIContext& c, float dt) { c.TraceLog.emplace_back("Chase:Update:" + std::to_string(dt)); },
        .OnExit = [](MonsterAIContext& c) { c.TraceLog.emplace_back("Chase:Exit"); }
    });

    fsm.RegisterState(MonsterState::Windup, {
        .OnEnter = [](MonsterAIContext& c) { c.TraceLog.emplace_back("Windup:Enter"); },
        .OnUpdate = [](MonsterAIContext& c, float dt) { c.ChargeTime += dt; },
        .OnExit = [](MonsterAIContext& c) { c.TraceLog.emplace_back("Windup:Exit"); }
    });

    EXPECT_EQ(fsm.GetRegisteredStateCount(), 2u);
    EXPECT_FALSE(fsm.HasActiveState());

    // Initial transition into Chase
    fsm.SetInitialState(MonsterState::Chase, ctx);
    EXPECT_TRUE(fsm.HasActiveState());
    EXPECT_TRUE(fsm.IsInState(MonsterState::Chase));
    EXPECT_FLOAT_EQ(fsm.GetStateElapsedTime(), 0.0f);

    ASSERT_EQ(ctx.TraceLog.size(), 1u);
    EXPECT_EQ(ctx.TraceLog[0], "Chase:Enter");

    // Update Chase state
    fsm.Update(ctx, 0.016f);
    EXPECT_FLOAT_EQ(fsm.GetStateElapsedTime(), 0.016f);
    ASSERT_EQ(ctx.TraceLog.size(), 2u);
    EXPECT_EQ(ctx.TraceLog[1], "Chase:Update:0.016000");

    // Transition Chase -> Windup
    fsm.TransitionTo(MonsterState::Windup, ctx);
    EXPECT_TRUE(fsm.IsInState(MonsterState::Windup));
    EXPECT_EQ(fsm.GetPreviousState(), static_cast<int>(MonsterState::Chase));
    EXPECT_FLOAT_EQ(fsm.GetStateElapsedTime(), 0.0f);

    ASSERT_EQ(ctx.TraceLog.size(), 4u);
    EXPECT_EQ(ctx.TraceLog[2], "Chase:Exit");
    EXPECT_EQ(ctx.TraceLog[3], "Windup:Enter");

    // Update Windup
    fsm.Update(ctx, 0.25f);
    EXPECT_FLOAT_EQ(ctx.ChargeTime, 0.25f);
    EXPECT_FLOAT_EQ(fsm.GetStateElapsedTime(), 0.25f);
}

TEST(StateMachineTest, ReentrantTransitionInUpdate) {
    Engine::StateMachine<MonsterAIContext> fsm;
    MonsterAIContext ctx;

    fsm.RegisterState(MonsterState::Windup, {
        .OnEnter = [](MonsterAIContext& c) { c.ChargeTime = 0.0f; },
        .OnUpdate = [&fsm](MonsterAIContext& c, float dt) {
            c.ChargeTime += dt;
            if (c.ChargeTime >= 0.20f) {
                fsm.TransitionTo(MonsterState::Leap, c);
            }
        },
        .OnExit = [](MonsterAIContext& c) { c.TraceLog.emplace_back("Windup:Finished"); }
    });

    fsm.RegisterState(MonsterState::Leap, {
        .OnEnter = [](MonsterAIContext& c) { c.TraceLog.emplace_back("Leap:Launch"); },
        .OnUpdate = nullptr,
        .OnExit = nullptr
    });

    fsm.SetInitialState(MonsterState::Windup, ctx);

    // Step 1: 0.10s (ChargeTime = 0.10s, stays in Windup)
    fsm.Update(ctx, 0.10f);
    EXPECT_TRUE(fsm.IsInState(MonsterState::Windup));

    // Step 2: 0.15s (ChargeTime = 0.25s >= 0.20s -> triggers transition to Leap)
    fsm.Update(ctx, 0.15f);
    EXPECT_TRUE(fsm.IsInState(MonsterState::Leap));
    ASSERT_EQ(ctx.TraceLog.size(), 2u);
    EXPECT_EQ(ctx.TraceLog[0], "Windup:Finished");
    EXPECT_EQ(ctx.TraceLog[1], "Leap:Launch");
}

TEST(StateMachineTest, IterativeTransitionQueue_OnExitTransitionsWithoutRecursionAndIgnoresUnregistered) {
    enum class TriState { A = 0, B = 1, C = 2 };
    Engine::StateMachine<MonsterAIContext> fsm;
    MonsterAIContext ctx;

    fsm.RegisterState(TriState::A, {
        .OnEnter = [](MonsterAIContext& c) { c.TraceLog.emplace_back("A.OnEnter"); },
        .OnUpdate = nullptr,
        .OnExit = [&fsm](MonsterAIContext& c) {
            c.TraceLog.emplace_back("A.OnExit");
            fsm.TransitionTo(TriState::C, c);
        }
    });
    fsm.RegisterState(TriState::B, {
        .OnEnter = [](MonsterAIContext& c) { c.TraceLog.emplace_back("B.OnEnter"); },
        .OnUpdate = nullptr,
        .OnExit = [](MonsterAIContext& c) { c.TraceLog.emplace_back("B.OnExit"); }
    });
    fsm.RegisterState(TriState::C, {
        .OnEnter = [](MonsterAIContext& c) { c.TraceLog.emplace_back("C.OnEnter"); },
        .OnUpdate = nullptr,
        .OnExit = [](MonsterAIContext& c) { c.TraceLog.emplace_back("C.OnExit"); }
    });

    fsm.SetInitialState(TriState::A, ctx);
    ctx.TraceLog.clear();

    // A.OnExit calls TransitionTo(C) while transitioning to B -> iterative A.OnExit -> B.OnEnter -> B.OnExit -> C.OnEnter
    fsm.TransitionTo(TriState::B, ctx);
    EXPECT_TRUE(fsm.IsInState(TriState::C));
    ASSERT_EQ(ctx.TraceLog.size(), 4u);
    EXPECT_EQ(ctx.TraceLog[0], "A.OnExit");
    EXPECT_EQ(ctx.TraceLog[1], "B.OnEnter");
    EXPECT_EQ(ctx.TraceLog[2], "B.OnExit");
    EXPECT_EQ(ctx.TraceLog[3], "C.OnEnter");

    // Transition to unregistered state ID must not strand the FSM or call OnExit
    ctx.TraceLog.clear();
    fsm.TransitionTo(999, ctx);
    EXPECT_TRUE(fsm.IsInState(TriState::C));
    EXPECT_TRUE(ctx.TraceLog.empty());
}

TEST(StateMachineTest, TransitionToSurvivesRehashInOnExit) {
    Engine::StateMachine<MonsterAIContext> fsm;
    MonsterAIContext ctx;
    bool enteredTarget = false;

    fsm.RegisterState(0, {
        .OnEnter = nullptr,
        .OnUpdate = nullptr,
        .OnExit = [&fsm](MonsterAIContext&) {
            // Force unordered_map rehash during OnExit
            for (int i = 100; i < 200; ++i) {
                fsm.RegisterState(i, {});
            }
        }
    });
    fsm.RegisterState(1, {
        .OnEnter = [&enteredTarget](MonsterAIContext&) { enteredTarget = true; },
        .OnUpdate = nullptr,
        .OnExit = nullptr
    });

    fsm.SetInitialState(0, ctx);
    fsm.TransitionTo(1, ctx);
    EXPECT_TRUE(enteredTarget);
    EXPECT_EQ(fsm.GetCurrentState(), 1);
}

TEST(StateMachineTest, SharedStateTableAndInlineTransitionQueue) {
    using FSM = Engine::StateMachine<MonsterAIContext>;
    auto sharedTable = std::make_shared<FSM::StateMap>();
    (*sharedTable)[0] = {
        .OnEnter = [](MonsterAIContext& c) { c.Health += 10; },
        .OnUpdate = nullptr,
        .OnExit = [](MonsterAIContext& c) { c.Health += 1; }
    };
    (*sharedTable)[1] = {
        .OnEnter = [](MonsterAIContext& c) { c.Health += 100; },
        .OnUpdate = [](MonsterAIContext& c, float) { c.Health += 5; },
        .OnExit = nullptr
    };

    FSM fsmA;
    FSM fsmB;
    fsmA.SetSharedStateTable(sharedTable);
    fsmB.SetSharedStateTable(sharedTable);

    MonsterAIContext ctxA;
    MonsterAIContext ctxB;
    fsmA.SetInitialState(0, ctxA);
    fsmB.SetInitialState(0, ctxB);
    EXPECT_EQ(ctxA.Health, 110);
    EXPECT_EQ(ctxB.Health, 110);

    fsmA.TransitionTo(1, ctxA);
    fsmA.Update(ctxA, 0.016f);
    EXPECT_EQ(fsmA.GetCurrentState(), 1);
    EXPECT_EQ(ctxA.Health, 100 + 10 + 1 + 100 + 5);
    EXPECT_EQ(fsmB.GetCurrentState(), 0);
}

TEST(StateMachineTest, SharedTableRegisterReentrantUpdateAndCopySafety) {
    using FSM = Engine::StateMachine<MonsterAIContext>;
    auto sharedA = std::make_shared<FSM::StateMap>();
    (*sharedA)[0] = {
        .OnEnter = nullptr,
        .OnUpdate = [](MonsterAIContext& c, float) { c.Health += 3; },
        .OnExit = nullptr
    };

    FSM fsm;
    fsm.SetSharedStateTable(sharedA);
    MonsterAIContext ctx;
    fsm.SetInitialState(0, ctx);

    // Registering a different state resets shared table and must not leave m_ActiveState dangling
    fsm.RegisterState(2, {
        .OnEnter = nullptr,
        .OnUpdate = [](MonsterAIContext& c, float) { c.Health += 10; },
        .OnExit = nullptr
    });
    EXPECT_NO_THROW(fsm.Update(ctx, 0.016f));
    EXPECT_EQ(ctx.Health, 100);

    // Reentrant SetSharedStateTable inside active OnUpdate must not destroy executing callback
    auto sharedB = std::make_shared<FSM::StateMap>();
    (*sharedB)[2] = {
        .OnEnter = nullptr,
        .OnUpdate = [](MonsterAIContext& c, float) { c.Health += 50; },
        .OnExit = nullptr
    };
    auto payload = std::make_shared<int>(7);
    fsm.RegisterState(1, {
        .OnEnter = nullptr,
        .OnUpdate = [&fsm, sharedB, payload](MonsterAIContext& c, float) {
            fsm.SetSharedStateTable(sharedB);
            c.Health += *payload;
        },
        .OnExit = nullptr
    });
    fsm.TransitionTo(1, ctx);
    fsm.Update(ctx, 0.016f);
    EXPECT_EQ(ctx.Health, 107);

    // Copy-construct and copy-assign rebind m_ActiveState to copied maps rather than original
    FSM original;
    original.RegisterState(0, {
        .OnEnter = nullptr,
        .OnUpdate = [](MonsterAIContext& c, float) { c.Health += 11; },
        .OnExit = nullptr
    });
    original.SetInitialState(0, ctx);

    FSM copied(original);
    FSM assigned;
    assigned = original;

    original.RegisterState(0, {
        .OnEnter = nullptr,
        .OnUpdate = [](MonsterAIContext& c, float) { c.Health += 999; },
        .OnExit = nullptr
    });

    MonsterAIContext copyCtx;
    copied.Update(copyCtx, 0.016f);
    assigned.Update(copyCtx, 0.016f);
    EXPECT_EQ(copyCtx.Health, 122);
}

} // namespace
