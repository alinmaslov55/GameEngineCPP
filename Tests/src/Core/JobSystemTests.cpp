#include <gtest/gtest.h>
#include "Engine/Core/Jobs/JobSystem.h"
#include "Engine/Particles/ParticleSystem.h"
#include "Engine/Scene/Components/SquashStretchComponent.h"
#include "Engine/Scene/ECS/Component.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Scene/Scene.h"
#include "../Scene/Helpers/CallbackLifecycleComponent.h"

#include <atomic>
#include <chrono>
#include <numeric>
#include <set>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {

TEST(JobSystemTest, LifecycleInitAndShutdown) {
    EXPECT_FALSE(Engine::JobSystem::IsInitialized());
    EXPECT_EQ(Engine::JobSystem::GetWorkerCount(), 0u);

    Engine::JobSystem::Init(2);
    EXPECT_TRUE(Engine::JobSystem::IsInitialized());
    EXPECT_EQ(Engine::JobSystem::GetWorkerCount(), 2u);

    // Re-initialization should be ignored gracefully
    Engine::JobSystem::Init(4);
    EXPECT_EQ(Engine::JobSystem::GetWorkerCount(), 2u);

    Engine::JobSystem::Shutdown();
    EXPECT_FALSE(Engine::JobSystem::IsInitialized());
    EXPECT_EQ(Engine::JobSystem::GetWorkerCount(), 0u);

    // Redundant shutdown should be idempotent
    Engine::JobSystem::Shutdown();
    EXPECT_FALSE(Engine::JobSystem::IsInitialized());
}

TEST(JobSystemTest, SingleJobDispatchAndWait) {
    Engine::JobSystem::Init(2);

    std::atomic<int> counter{ 0 };
    auto handle = Engine::JobSystem::Dispatch([&counter]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        counter.store(42, std::memory_order_release);
    });

    EXPECT_TRUE(handle.IsValid());
    handle.Wait();

    EXPECT_TRUE(handle.IsComplete());
    EXPECT_EQ(counter.load(std::memory_order_acquire), 42);

    Engine::JobSystem::Shutdown();
}

TEST(JobSystemTest, ParallelExecutionAcrossWorkerThreads) {
    Engine::JobSystem::Init(4);

    std::mutex threadIdMutex;
    std::set<std::thread::id> workerThreadIds;
    std::vector<Engine::JobHandle> handles;
    handles.reserve(16);

    for (int i = 0; i < 16; ++i) {
        handles.push_back(Engine::JobSystem::Dispatch([&threadIdMutex, &workerThreadIds]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            std::lock_guard lock(threadIdMutex);
            workerThreadIds.insert(std::this_thread::get_id());
        }));
    }

    Engine::JobSystem::WaitAll(handles);

    // Verify multiple worker threads were concurrently utilized
    EXPECT_GE(workerThreadIds.size(), 2u);

    Engine::JobSystem::Shutdown();
}

TEST(JobSystemTest, TaskChainingWithThen) {
    Engine::JobSystem::Init(2);

    std::atomic<int> state{ 0 };

    auto h1 = Engine::JobSystem::Dispatch([&state]() {
        state.store(10, std::memory_order_release);
    });

    auto h2 = h1.Then([&state]() {
        int val = state.load(std::memory_order_acquire);
        state.store(val * 2, std::memory_order_release); // 10 * 2 = 20
    });

    auto h3 = h2.Then([&state]() {
        int val = state.load(std::memory_order_acquire);
        state.store(val + 5, std::memory_order_release); // 20 + 5 = 25
    });

    h3.Wait();
    EXPECT_TRUE(h1.IsComplete());
    EXPECT_TRUE(h2.IsComplete());
    EXPECT_TRUE(h3.IsComplete());
    EXPECT_EQ(state.load(std::memory_order_acquire), 25);

    Engine::JobSystem::Shutdown();
}

TEST(JobSystemTest, MultiDependencyDispatchAfter) {
    Engine::JobSystem::Init(3);

    std::atomic<int> a{ 0 };
    std::atomic<int> b{ 0 };
    std::atomic<int> c{ 0 };
    std::atomic<int> result{ 0 };

    auto ha = Engine::JobSystem::Dispatch([&a]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        a.store(10, std::memory_order_release);
    });

    auto hb = Engine::JobSystem::Dispatch([&b]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        b.store(20, std::memory_order_release);
    });

    auto hc = Engine::JobSystem::Dispatch([&c]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
        c.store(30, std::memory_order_release);
    });

    auto hSum = Engine::JobSystem::DispatchAfter({ ha, hb, hc }, [&a, &b, &c, &result]() {
        result.store(a.load(std::memory_order_acquire) +
                     b.load(std::memory_order_acquire) +
                     c.load(std::memory_order_acquire),
                     std::memory_order_release);
    });

    hSum.Wait();
    EXPECT_EQ(result.load(std::memory_order_acquire), 60);

    Engine::JobSystem::Shutdown();
}

TEST(JobSystemTest, SynchronousParallelFor) {
    Engine::JobSystem::Init(3);

    constexpr size_t kSize = 10000;
    std::vector<int> data(kSize, 0);

    Engine::JobSystem::ParallelFor(kSize, [&data](size_t i) {
        data[i] = static_cast<int>(i * 3);
    });

    // Since ParallelFor is synchronized with std::latch, all elements must be transformed on return
    for (size_t i = 0; i < kSize; ++i) {
        ASSERT_EQ(data[i], static_cast<int>(i * 3));
    }

    Engine::JobSystem::Shutdown();
}

TEST(JobSystemTest, ParallelForBatched) {
    Engine::JobSystem::Init(3);

    constexpr size_t kSize = 5000;
    std::vector<int> data(kSize, 0);

    Engine::JobSystem::ParallelForBatched(static_cast<size_t>(0), kSize, [&data](size_t start, size_t end) {
        for (size_t i = start; i < end; ++i) {
            data[i] = 42;
        }
    });

    for (size_t i = 0; i < kSize; ++i) {
        ASSERT_EQ(data[i], 42);
    }

    Engine::JobSystem::Shutdown();
}

TEST(JobSystemTest, WorkStealingHighLoad) {
    Engine::JobSystem::Init(4);

    constexpr int kJobCount = 1000;
    std::atomic<int> completedJobs{ 0 };
    std::vector<Engine::JobHandle> handles;
    handles.reserve(kJobCount);

    for (int i = 0; i < kJobCount; ++i) {
        handles.push_back(Engine::JobSystem::Dispatch([&completedJobs]() {
            completedJobs.fetch_add(1, std::memory_order_relaxed);
        }));
    }

    Engine::JobSystem::WaitAll(handles);
    EXPECT_EQ(completedJobs.load(std::memory_order_relaxed), kJobCount);

    Engine::JobSystem::Shutdown();
}

TEST(JobSystemTest, UninitializedFallbackExecutesSynchronously) {
    // Ensure JobSystem is shut down
    Engine::JobSystem::Shutdown();
    EXPECT_FALSE(Engine::JobSystem::IsInitialized());

    int value = 0;
    auto handle = Engine::JobSystem::Dispatch([&value]() {
        value = 99;
    });

    EXPECT_TRUE(handle.IsComplete());
    EXPECT_EQ(value, 99);

    std::vector<int> data(10, 0);
    Engine::JobSystem::ParallelFor(10, [&data](size_t i) {
        data[i] = 7;
    });

    for (int x : data) {
        EXPECT_EQ(x, 7);
    }
}

TEST(JobSystemTest, CacheLineAlignmentAndFalseSharingPrevention) {
    // 1. Verify Scene::Box2DTask alignment and size
    static_assert(alignof(Engine::Scene::Box2DTask) == 64, "Box2DTask must be aligned to 64 bytes");
    static_assert(sizeof(Engine::Scene::Box2DTask) == 64, "Box2DTask size must equal 64 bytes for cache isolation");
    EXPECT_EQ(alignof(Engine::Scene::Box2DTask), 64u);
    EXPECT_EQ(sizeof(Engine::Scene::Box2DTask), 64u);

    // 2. Verify adjacent task slots in Scene::m_Box2DTasks array are exactly 64 bytes apart
    Engine::Scene scene;
    const auto* slots = scene.GetBox2DTaskSlots();
    const uintptr_t slot0 = reinterpret_cast<uintptr_t>(&slots[0]);
    const uintptr_t slot1 = reinterpret_cast<uintptr_t>(&slots[1]);
    EXPECT_EQ(slot1 - slot0, 64u);
    EXPECT_EQ(slot0 % 64, 0u);
    EXPECT_EQ(slot1 % 64, 0u);

    // 3. Verify JobSystem queue alignments
    static_assert(alignof(Engine::JobSystem::WorkerQueue) >= 64, "WorkerQueue must be aligned to 64 bytes");
    static_assert(alignof(Engine::JobSystem::GlobalQueue) >= 64, "GlobalQueue must be aligned to 64 bytes");
    EXPECT_GE(alignof(Engine::JobSystem::WorkerQueue), 64u);
    EXPECT_GE(alignof(Engine::JobSystem::GlobalQueue), 64u);
}

TEST(JobSystemTest, HighFrequencySingleJobProducerConsumerStress) {
    // Test with 4 worker threads
    Engine::JobSystem::Init(4);
    EXPECT_TRUE(Engine::JobSystem::IsInitialized());

    // 1. High-frequency sequential producer-consumer stress (single job dispatch + wait in tight loop)
    // This is the maximum hazard pattern for condition variable lost wakeups
    constexpr int kSequentialIterations = 10000;
    std::atomic<int> seqCounter{ 0 };

    for (int i = 0; i < kSequentialIterations; ++i) {
        auto handle = Engine::JobSystem::Dispatch([&seqCounter]() {
            seqCounter.fetch_add(1, std::memory_order_relaxed);
        });
        handle.Wait();
    }
    EXPECT_EQ(seqCounter.load(std::memory_order_relaxed), kSequentialIterations);
    EXPECT_EQ(Engine::JobSystem::GetPendingJobCount(), 0u);

    // 2. High-frequency parallel producer-consumer stress (100k micro-jobs dispatched concurrently)
    constexpr int kConcurrentJobs = 100000;
    std::atomic<int> concurrentCounter{ 0 };
    std::vector<Engine::JobHandle> handles;
    handles.reserve(kConcurrentJobs);

    for (int i = 0; i < kConcurrentJobs; ++i) {
        handles.push_back(Engine::JobSystem::Dispatch([&concurrentCounter]() {
            concurrentCounter.fetch_add(1, std::memory_order_relaxed);
        }));
    }

    Engine::JobSystem::WaitAll(handles);
    EXPECT_EQ(concurrentCounter.load(std::memory_order_relaxed), kConcurrentJobs);
    EXPECT_EQ(Engine::JobSystem::GetPendingJobCount(), 0u);

    Engine::JobSystem::Shutdown();
    EXPECT_FALSE(Engine::JobSystem::IsInitialized());
}

TEST(JobSystemTest, ParallelFor_StackPacketInlineAndOverflowExecution) {
    Engine::JobSystem::Init(4);

    // 1. Default inline stack packet path (chunkCount <= 64) for ParallelFor & ParallelForBatched
    constexpr size_t kInlineItems = 1024;
    std::vector<int> values(kInlineItems, 0);

    Engine::JobSystem::ParallelFor(kInlineItems, [&values](size_t i) {
        values[i] = static_cast<int>(i * 2);
    });
    for (size_t i = 0; i < kInlineItems; ++i) {
        EXPECT_EQ(values[i], static_cast<int>(i * 2));
    }

    Engine::JobSystem::ParallelForBatched(size_t(0), kInlineItems, [&values](size_t start, size_t end) {
        for (size_t i = start; i < end; ++i) {
            values[i] += 1;
        }
    });
    for (size_t i = 0; i < kInlineItems; ++i) {
        EXPECT_EQ(values[i], static_cast<int>(i * 2 + 1));
    }

    // 2. Overflow packet path (chunkCount = 150 > kInlineChunkLimit=64 via explicit chunkSize=1)
    constexpr size_t kOverflowChunks = 150;
    std::vector<std::atomic<int>> overflowCounts(kOverflowChunks);
    for (auto& c : overflowCounts) c.store(0, std::memory_order_relaxed);

    Engine::JobSystem::ParallelFor(kOverflowChunks, [&overflowCounts](size_t i) {
        overflowCounts[i].fetch_add(1, std::memory_order_relaxed);
    }, /*chunkSize=*/1);

    for (size_t i = 0; i < kOverflowChunks; ++i) {
        EXPECT_EQ(overflowCounts[i].load(std::memory_order_relaxed), 1);
    }

    // 3. Nested ParallelFor + Ring buffer wrap-around burst (> 128 initial slots)
    constexpr size_t kBurstRounds = 20;
    std::atomic<int> nestedSum{ 0 };
    for (size_t round = 0; round < kBurstRounds; ++round) {
        Engine::JobSystem::ParallelFor(size_t(8), [&nestedSum](size_t) {
            Engine::JobSystem::ParallelFor(size_t(16), [&nestedSum](size_t) {
                nestedSum.fetch_add(1, std::memory_order_relaxed);
            }, /*chunkSize=*/2);
        }, /*chunkSize=*/1);
    }
    EXPECT_EQ(nestedSum.load(std::memory_order_relaxed), static_cast<int>(kBurstRounds * 8 * 16));
    EXPECT_EQ(Engine::JobSystem::GetPendingJobCount(), 0u);

    Engine::JobSystem::Shutdown();
}

TEST(JobSystemTest, ContentionStress_NoPendingCountUnderflow) {
    Engine::JobSystem::Init(4);

    constexpr int kProducers = 4;
    constexpr int kJobsPerProducer = 500;
    constexpr size_t kMaxPossiblePending = static_cast<size_t>(kProducers * kJobsPerProducer * 4);

    std::atomic<bool> producersDone{ false };
    std::atomic<size_t> maxObservedPending{ 0 };
    std::atomic<int> executedJobs{ 0 };

    std::vector<std::thread> producers;
    producers.reserve(kProducers);
    for (int p = 0; p < kProducers; ++p) {
        producers.emplace_back([&]() {
            std::vector<Engine::JobHandle> localHandles;
            localHandles.reserve(kJobsPerProducer);
            for (int j = 0; j < kJobsPerProducer; ++j) {
                localHandles.push_back(Engine::JobSystem::Dispatch([&]() {
                    executedJobs.fetch_add(1, std::memory_order_relaxed);
                }));
                if ((j % 25) == 0) {
                    Engine::JobSystem::ParallelFor(size_t(32), [&](size_t) {
                        executedJobs.fetch_add(1, std::memory_order_relaxed);
                    }, /*chunkSize=*/4);
                }
            }
            Engine::JobSystem::WaitAll(localHandles);
        });
    }

    // Monitor pending job counter concurrently on main thread to catch any unsigned underflow (SIZE_MAX)
    while (!producersDone.load(std::memory_order_acquire)) {
        const size_t pending = Engine::JobSystem::GetPendingJobCount();
        EXPECT_LE(pending, kMaxPossiblePending);
        size_t curMax = maxObservedPending.load(std::memory_order_relaxed);
        while (pending > curMax && !maxObservedPending.compare_exchange_weak(curMax, pending)) {}

        Engine::JobSystem::ExecuteOneJob();

        bool allJoinedReady = (executedJobs.load(std::memory_order_acquire) >=
            kProducers * kJobsPerProducer + kProducers * (kJobsPerProducer / 25) * 32);
        if (allJoinedReady) {
            producersDone.store(true, std::memory_order_release);
        } else {
            std::this_thread::yield();
        }
    }

    for (auto& t : producers) {
        t.join();
    }

    EXPECT_EQ(executedJobs.load(std::memory_order_relaxed),
              kProducers * kJobsPerProducer + kProducers * (kJobsPerProducer / 25) * 32);
    EXPECT_EQ(Engine::JobSystem::GetPendingJobCount(), 0u);
    EXPECT_LE(maxObservedPending.load(), kMaxPossiblePending);

    Engine::JobSystem::Shutdown();
}

TEST(JobSystemTest, ParallelFor_ExceptionDoesNotDeadlockWorkersOrCaller) {
    Engine::JobSystem::Init(3);

    // 1. Multi-chunk ParallelFor throwing on one chunk completes all chunks cleanly and rethrows on caller
    std::atomic<int> nonThrowingChunks{ 0 };
    EXPECT_THROW(
        Engine::JobSystem::ParallelFor(size_t(16), [&](size_t i) {
            if (i == 7) {
                throw std::runtime_error("ParallelFor chunk exception");
            }
            nonThrowingChunks.fetch_add(1, std::memory_order_relaxed);
        }, /*chunkSize=*/1),
        std::runtime_error);

    EXPECT_EQ(nonThrowingChunks.load(std::memory_order_relaxed), 15);
    EXPECT_EQ(Engine::JobSystem::GetPendingJobCount(), 0u);

    // 2. Subsequent dispatches and continuations after a throwing job still execute cleanly
    std::atomic<bool> continuationRan{ false };
    auto badJob = Engine::JobSystem::Dispatch([]() {
        throw std::runtime_error("Dispatched job exception");
    });
    auto nextJob = badJob.Then([&]() {
        continuationRan.store(true, std::memory_order_release);
    });

    nextJob.Wait();
    EXPECT_TRUE(badJob.IsComplete());
    EXPECT_TRUE(nextJob.IsComplete());
    EXPECT_TRUE(continuationRan.load(std::memory_order_acquire));

    Engine::JobSystem::Shutdown();
}

TEST(JobSystemTest, Shutdown_WithQueuedJobsAndBlockedWaitersCompletesWithoutHang) {
    Engine::JobSystem::Init(2);

    std::atomic<bool> releaseWorkers{ false };
    std::atomic<int> blockerStarted{ 0 };

    // Pin both workers briefly so the subsequent queued jobs and continuations remain queued until Shutdown
    std::vector<Engine::JobHandle> blockers;
    for (int i = 0; i < 2; ++i) {
        blockers.push_back(Engine::JobSystem::Dispatch([&]() {
            blockerStarted.fetch_add(1, std::memory_order_acq_rel);
            while (!releaseWorkers.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
        }));
    }

    while (blockerStarted.load(std::memory_order_acquire) < 2) {
        std::this_thread::yield();
    }

    constexpr int kQueuedJobs = 100;
    std::atomic<int> completedJobs{ 0 };
    std::vector<Engine::JobHandle> queuedHandles;
    queuedHandles.reserve(kQueuedJobs * 2);

    for (int i = 0; i < kQueuedJobs; ++i) {
        auto h = Engine::JobSystem::Dispatch([&]() {
            completedJobs.fetch_add(1, std::memory_order_relaxed);
        });
        auto cont = h.Then([&]() {
            completedJobs.fetch_add(1, std::memory_order_relaxed);
        });
        queuedHandles.push_back(h);
        queuedHandles.push_back(cont);
    }

    // External waiter thread blocked in JobHandle::Wait() before Shutdown runs
    std::thread waiter([&]() {
        queuedHandles.back().Wait();
    });

    // Release worker blockers slightly after Shutdown() starts so Shutdown() definitely runs
    // while queued jobs and continuations are still pending in worker queues.
    std::thread releaser([&]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
        releaseWorkers.store(true, std::memory_order_release);
    });

    Engine::JobSystem::Shutdown();

    releaser.join();
    waiter.join();
    for (const auto& h : blockers) {
        EXPECT_TRUE(h.IsComplete());
    }
    for (const auto& h : queuedHandles) {
        EXPECT_TRUE(h.IsComplete());
    }
    EXPECT_EQ(completedJobs.load(std::memory_order_relaxed), kQueuedJobs * 2);
    EXPECT_FALSE(Engine::JobSystem::IsInitialized());
}

TEST(JobSystemTest, LifecycleStressInitShutdownCycles) {
    constexpr int kCycles = 50;
    for (int i = 0; i < kCycles; ++i) {
        Engine::JobSystem::Init(4);
        EXPECT_TRUE(Engine::JobSystem::IsInitialized());

        std::atomic<int> counter{ 0 };
        auto h1 = Engine::JobSystem::Dispatch([&counter]() {
            counter.fetch_add(1, std::memory_order_relaxed);
        });
        auto h2 = Engine::JobSystem::Dispatch([&counter]() {
            counter.fetch_add(1, std::memory_order_relaxed);
        });

        // Fast concurrent shutdown
        Engine::JobSystem::Shutdown();
        EXPECT_FALSE(Engine::JobSystem::IsInitialized());
        EXPECT_EQ(counter.load(std::memory_order_relaxed), 2);
    }
}

TEST(JobSystemTest, ParallelForNarrowTypesAndNegativeRanges) {
    Engine::JobSystem::Init(4);

    // 1. int8_t negative to positive
    {
        const int8_t start = -20;
        const int8_t end = 30;
        const size_t count = static_cast<size_t>(end - start);
        std::vector<int> visited(count, 0);

        Engine::JobSystem::ParallelFor(start, end, [&](int8_t idx) {
            const size_t offset = static_cast<size_t>(idx - start);
            visited[offset] += 1;
        }, 7);

        for (size_t i = 0; i < count; ++i) {
            EXPECT_EQ(visited[i], 1) << "Index offset " << i << " was not visited exactly once";
        }
    }

    // 2. int16_t negative to positive with batching
    {
        const int16_t start = -250;
        const int16_t end = 350;
        const size_t count = static_cast<size_t>(end - start);
        std::vector<int> visited(count, 0);

        Engine::JobSystem::ParallelForBatched(start, end, [&](int16_t s, int16_t e) {
            for (int16_t i = s; i < e; ++i) {
                const size_t offset = static_cast<size_t>(i - start);
                visited[offset] += 1;
            }
        }, 33);

        for (size_t i = 0; i < count; ++i) {
            EXPECT_EQ(visited[i], 1);
        }
    }

    // 3. uint8_t
    {
        const uint8_t start = 10;
        const uint8_t end = 120;
        const size_t count = static_cast<size_t>(end - start);
        std::vector<int> visited(count, 0);

        Engine::JobSystem::ParallelFor(start, end, [&](uint8_t idx) {
            const size_t offset = static_cast<size_t>(idx - start);
            visited[offset] += 1;
        }, 11);

        for (size_t i = 0; i < count; ++i) {
            EXPECT_EQ(visited[i], 1);
        }
    }

    Engine::JobSystem::Shutdown();
}

TEST(JobSystemTest, JobFunctionCapturesReleasedOnCompletion) {
    Engine::JobSystem::Init(2);

    std::weak_ptr<int> observer;
    Engine::JobHandle handle;
    {
        auto capturedResource = std::make_shared<int>(12345);
        observer = capturedResource;

        handle = Engine::JobSystem::Dispatch([capturedResource]() {
            EXPECT_EQ(*capturedResource, 12345);
        });
    }

    // capturedResource went out of scope here; only the job lambda inside JobState should hold it
    handle.Wait();
    EXPECT_TRUE(handle.IsComplete());

    // Because handle is still alive, the JobState is alive.
    // However, jobFunction must have been reset to nullptr on completion, releasing the shared_ptr!
    EXPECT_TRUE(observer.expired()) << "Lambda captures should be released immediately upon job completion";

    Engine::JobSystem::Shutdown();
}

TEST(JobSystemTest, DispatchAfterWaitsForDependencyDuringShutdown) {
    Engine::JobSystem::Init(1);

    std::atomic<bool> depStarted{ false };
    std::atomic<bool> allowDepFinish{ false };
    std::atomic<bool> depFinished{ false };
    std::atomic<bool> continuationSawDepFinished{ false };

    auto dep = Engine::JobSystem::Dispatch([&]() {
        depStarted.store(true, std::memory_order_release);
        while (!allowDepFinish.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        depFinished.store(true, std::memory_order_release);
    });

    while (!depStarted.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }

    Engine::JobHandle nextHandle;
    std::thread shutdownThread([&]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        allowDepFinish.store(true, std::memory_order_release);
        Engine::JobSystem::Shutdown();
    });

    // Wait briefly so Shutdown() can flip m_Initialized=false while dep is still running
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    nextHandle = Engine::JobSystem::DispatchAfter(dep, [&]() {
        continuationSawDepFinished.store(depFinished.load(std::memory_order_acquire), std::memory_order_release);
    });

    nextHandle.Wait();
    shutdownThread.join();

    EXPECT_TRUE(depFinished.load(std::memory_order_acquire));
    EXPECT_TRUE(continuationSawDepFinished.load(std::memory_order_acquire));
}

TEST(JobSystemTest, SubmitRawJobsBatchAndParallelForChunkCap) {
    Engine::JobSystem::Init(4);

    struct BatchItem {
        std::atomic<int>* counter;
        std::latch* done;
    };
    std::atomic<int> counter{ 0 };
    std::latch done(32);
    std::array<BatchItem, 32> items{};
    std::array<Engine::QueuedJob, 32> jobs{};
    auto rawFn = [](void* data) {
        auto* item = static_cast<BatchItem*>(data);
        item->counter->fetch_add(1, std::memory_order_relaxed);
        item->done->count_down();
    };
    for (size_t i = 0; i < 32; ++i) {
        items[i] = { &counter, &done };
        jobs[i].callback = rawFn;
        jobs[i].userData = &items[i];
    }
    Engine::JobSystem::SubmitRawJobsBatch(jobs);
    done.wait();
    EXPECT_EQ(counter.load(std::memory_order_relaxed), 32);

    // Verify ParallelFor with 1000 items and chunkSize=1 caps chunks and visits every index once
    std::vector<int> visited(1000, 0);
    Engine::JobSystem::ParallelFor(size_t(1000), [&](size_t idx) {
        visited[idx] += 1;
    }, /*chunkSize=*/1);
    for (int v : visited) {
        EXPECT_EQ(v, 1);
    }

    Engine::JobSystem::Shutdown();
}

TEST(JobSystemTest, ParallelSceneUpdateMatchesSerialDeterminism) {
    auto runScenario = [](bool useWorkers) -> std::pair<float, uint32_t> {
        if (useWorkers) {
            Engine::JobSystem::Init(4);
        }
        Engine::Scene scene("ParallelUpdateTest");
        std::vector<Engine::SquashStretchComponent*> squashes;
        std::vector<Engine::ParticleSystem*> particles;
        for (int i = 0; i < 140; ++i) {
            auto* go = scene.CreateGameObject("Ent");
            go->GetTransform()->position = { static_cast<float>(i) * 0.5f, 0.0f, 0.0f };
            auto* ss = go->AddComponent<Engine::SquashStretchComponent>();
            ss->TriggerImpulse(2.5f, 5.0f);
            squashes.push_back(ss);

            auto* ps = go->AddComponent<Engine::ParticleSystem>();
            ps->AutoEmit = true;
            ps->EmitRate = 30.0f;
            particles.push_back(ps);
        }
        for (int step = 0; step < 10; ++step) {
            scene.Update(1.0f / 60.0f);
        }
        const float scaleY = squashes.back()->GetScaleMultiplier().y;
        const uint32_t activeParticles = particles.back()->GetActiveParticleCount();
        if (useWorkers) {
            Engine::JobSystem::Shutdown();
        }
        return { scaleY, activeParticles };
    };

    const auto serial = runScenario(false);
    const auto parallel = runScenario(true);
    EXPECT_NEAR(parallel.first, serial.first, 1e-5f);
    EXPECT_EQ(parallel.second, serial.second);
}

TEST(JobSystemTest, ConcurrentShutdownAndReaderStressSafe) {
    std::atomic<bool> stop{ false };
    std::atomic<uint64_t> jobsCompleted{ 0 };
    std::mutex handlesMutex;
    std::vector<Engine::JobHandle> delayedHandles;

    auto noopRaw = [](void* ptr) {
        static_cast<std::atomic<uint64_t>*>(ptr)->fetch_add(1, std::memory_order_relaxed);
    };

    std::vector<std::thread> readers;
    readers.reserve(3);
    for (int t = 0; t < 3; ++t) {
        readers.emplace_back([&, t]() {
            while (!stop.load(std::memory_order_acquire)) {
                (void)Engine::JobSystem::IsInitialized();
                (void)Engine::JobSystem::GetWorkerCount();
                (void)Engine::JobSystem::GetPendingJobCount();
                auto h = Engine::JobSystem::Dispatch([&jobsCompleted]() {
                    jobsCompleted.fetch_add(1, std::memory_order_relaxed);
                });
                if (t == 0 && h.IsValid()) {
                    std::lock_guard lock(handlesMutex);
                    if (delayedHandles.size() < 64) {
                        delayedHandles.push_back(std::move(h));
                    }
                }
                Engine::JobSystem::SubmitRawJob(noopRaw, &jobsCompleted);
                (void)Engine::JobSystem::ExecuteOneJob();
                std::this_thread::yield();
            }
        });
    }

    for (int cycle = 0; cycle < 10; ++cycle) {
        Engine::JobSystem::Init(4);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
        Engine::JobSystem::Shutdown();
    }

    stop.store(true, std::memory_order_release);
    for (auto& reader : readers) {
        reader.join();
    }

    // Release delayed JobHandles after Shutdown() to exercise post-shutdown pool recycling safety
    {
        std::lock_guard lock(handlesMutex);
        delayedHandles.clear();
    }
    EXPECT_GT(jobsCompleted.load(std::memory_order_relaxed), 0u);
    EXPECT_FALSE(Engine::JobSystem::IsInitialized());
}

TEST(JobSystemTest, ParallelForExceptionPreservesCompletionAndRethrows) {
    Engine::JobSystem::Init(4);

    std::atomic<int> completedNonThrowing{ 0 };
    EXPECT_THROW(
        Engine::JobSystem::ParallelFor(size_t(512), [&](size_t idx) {
            if (idx == 17) {
                throw std::runtime_error("intentional parallel chunk error");
            }
            completedNonThrowing.fetch_add(1, std::memory_order_relaxed);
        }, 8),
        std::runtime_error);

    const int completed = completedNonThrowing.load(std::memory_order_relaxed);
    EXPECT_GE(completed, 504);
    EXPECT_LE(completed, 511);

    std::atomic<int> completedBatches{ 0 };
    EXPECT_THROW(
        Engine::JobSystem::ParallelForBatched(size_t(0), size_t(512), [&](size_t s, size_t e) {
            if (s <= 17 && 17 < e) {
                throw std::runtime_error("intentional batched chunk error");
            }
            completedBatches.fetch_add(1, std::memory_order_relaxed);
        }, 8),
        std::runtime_error);
    EXPECT_EQ(completedBatches.load(std::memory_order_relaxed), 63);

    Engine::JobSystem::Shutdown();
}

TEST(JobSystemTest, ParallelSceneUpdateFlushesDirtyTransformsAndFiltersRemovedComponents) {
    Engine::JobSystem::Init(4);
    Engine::Scene scene("ParallelSafetyScene");

    auto* parentGo = scene.CreateGameObject("MovingRoot");
    std::vector<Engine::GameObject*> children;
    children.reserve(140);
    for (int i = 0; i < 140; ++i) {
        auto* child = scene.CreateGameObject("Child_" + std::to_string(i));
        child->GetTransform()->SetParent(parentGo->GetTransform(), false);
        child->GetTransform()->position = { static_cast<float>(i % 10), 0.0f, 0.0f };
        child->AddComponent<Engine::SquashStretchComponent>();
        auto* ps = child->AddComponent<Engine::ParticleSystem>();
        ps->AutoEmit = true;
        ps->EmitRate = 120.0f;
        children.push_back(child);
    }

    bool triggered = false;
    auto* scriptGo = scene.CreateGameObject("Mutator");
    auto* mut = scriptGo->AddComponent<Engine::TestHelpers::CallbackLifecycleComponent>();
    mut->onUpdate = [&](Engine::GameObject*, float) {
        if (triggered) {
            return;
        }
        triggered = true;
        parentGo->GetTransform()->position = { 12.0f, 0.0f, -6.0f };
        parentGo->GetTransform()->SetDirty();
        children[10]->RemoveComponent<Engine::ParticleSystem>();
        children[11]->SetActive(false);
        if (auto* ps = children[12]->GetComponent<Engine::ParticleSystem>()) {
            ps->SetEnabled(false);
        }
    };

    scene.Update(1.0f / 60.0f);

    EXPECT_EQ(children[10]->GetComponent<Engine::ParticleSystem>(), nullptr);
    EXPECT_FALSE(children[11]->IsActiveInHierarchy());
    EXPECT_EQ(children[11]->GetComponent<Engine::ParticleSystem>()->GetActiveParticleCount(), 0u);
    EXPECT_EQ(children[12]->GetComponent<Engine::ParticleSystem>()->GetActiveParticleCount(), 0u);
    EXPECT_FLOAT_EQ(children[139]->GetTransform()->GetWorldPosition().x, 12.0f + 9.0f);
    EXPECT_FLOAT_EQ(children[139]->GetTransform()->GetWorldPosition().z, -6.0f);

    Engine::JobSystem::Shutdown();
}

} // namespace

