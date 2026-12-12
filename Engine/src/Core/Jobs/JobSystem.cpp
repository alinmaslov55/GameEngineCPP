#include "Engine/Core/Jobs/JobSystem.h"
#include "Engine/Core/Jobs/JobState.h"
#include "Engine/Utils/Logger.h"
#include <exception>

namespace Engine {

namespace {

thread_local int32_t t_WorkerIndex = -1;
thread_local uint32_t t_StealCursor = 0;

std::mutex s_LifecycleMutex;
alignas(64) std::atomic<uint64_t> s_ActiveReaders{ 0 };
std::atomic<bool> s_AllowStatePooling{ false };

constexpr size_t kMaxPooledJobStates = 256;
struct JobStatePoolStorage {
    std::mutex Mutex;
    std::vector<JobState*> Free;
    std::atomic<bool> Alive{ true };

    JobStatePoolStorage() {
        Free.reserve(kMaxPooledJobStates);
    }

    ~JobStatePoolStorage() {
        Alive.store(false, std::memory_order_release);
        std::lock_guard lock(Mutex);
        for (JobState* state : Free) {
            delete state;
        }
        Free.clear();
    }
};

struct ActiveReaderGuard {
    ActiveReaderGuard() noexcept {
        s_ActiveReaders.fetch_add(1, std::memory_order_seq_cst);
    }
    ~ActiveReaderGuard() noexcept {
        s_ActiveReaders.fetch_sub(1, std::memory_order_release);
    }
    ActiveReaderGuard(const ActiveReaderGuard&) = delete;
    ActiveReaderGuard& operator=(const ActiveReaderGuard&) = delete;
};

JobStatePoolStorage& GetJobStatePool() {
    static JobStatePoolStorage storage;
    return storage;
}

void DrainJobStatePool() noexcept {
    auto& pool = GetJobStatePool();
    if (!pool.Alive.load(std::memory_order_acquire)) {
        return;
    }
    std::vector<JobState*> doomedStates;
    {
        std::lock_guard lock(pool.Mutex);
        if (!pool.Free.empty()) {
            try {
                doomedStates.assign(pool.Free.begin(), pool.Free.end());
                pool.Free.clear();
            } catch (...) {
                for (JobState* state : pool.Free) {
                    delete state;
                }
                pool.Free.clear();
                return;
            }
        }
    }
    if (!doomedStates.empty()) {
        ENGINE_CORE_DEBUG("JobSystem: Drained {} pooled JobState objects", doomedStates.size());
    }
    for (JobState* state : doomedStates) {
        delete state;
    }
}

void RecycleJobState(JobState* state) noexcept {
    if (!state) return;

    auto& pool = GetJobStatePool();
    if (pool.Alive.load(std::memory_order_acquire) && s_AllowStatePooling.load(std::memory_order_acquire)) {
        state->isFinished.store(false, std::memory_order_relaxed);
        state->pendingDependencies.store(0, std::memory_order_relaxed);
        state->jobFunction = nullptr;
        state->continuations.clear();

        std::lock_guard lock(pool.Mutex);
        if (pool.Alive.load(std::memory_order_acquire) &&
            s_AllowStatePooling.load(std::memory_order_acquire) &&
            pool.Free.size() < kMaxPooledJobStates &&
            pool.Free.size() < pool.Free.capacity()) {
            pool.Free.push_back(state);
            return;
        }
    }
    delete state;
}

} // namespace

std::unique_ptr<JobSystem> JobSystem::s_Instance = nullptr;
std::atomic<JobSystem*> JobSystem::s_ActiveInstance{ nullptr };

JobSystem::JobRingBuffer::JobRingBuffer()
    : m_Buffer(128) {
}

void JobSystem::JobRingBuffer::PushBack(QueuedJob job) {
    if (m_Size == m_Buffer.size()) {
        Grow();
    }
    const size_t mask = m_Buffer.size() - 1;
    m_Buffer[(m_Head + m_Size) & mask] = std::move(job);
    ++m_Size;
}

bool JobSystem::JobRingBuffer::PopBack(QueuedJob& outJob) noexcept {
    if (m_Size == 0) return false;
    --m_Size;
    const size_t mask = m_Buffer.size() - 1;
    const size_t tail = (m_Head + m_Size) & mask;
    outJob = std::move(m_Buffer[tail]);
    m_Buffer[tail] = QueuedJob{};
    return true;
}

bool JobSystem::JobRingBuffer::PopFront(QueuedJob& outJob) noexcept {
    if (m_Size == 0) return false;
    const size_t mask = m_Buffer.size() - 1;
    outJob = std::move(m_Buffer[m_Head]);
    m_Buffer[m_Head] = QueuedJob{};
    m_Head = (m_Head + 1) & mask;
    --m_Size;
    return true;
}

bool JobSystem::JobRingBuffer::Empty() const noexcept {
    return m_Size == 0;
}

void JobSystem::JobRingBuffer::Grow() {
    const size_t oldCap = m_Buffer.size();
    const size_t newCap = oldCap * 2;
    ENGINE_CORE_DEBUG("JobSystem::JobRingBuffer growing capacity {} -> {}", oldCap, newCap);
    std::vector<QueuedJob> next(newCap);
    const size_t oldMask = oldCap - 1;
    for (size_t i = 0; i < m_Size; ++i) {
        next[i] = std::move(m_Buffer[(m_Head + i) & oldMask]);
    }
    m_Buffer = std::move(next);
    m_Head = 0;
}

void JobSystem::WorkerQueue::Push(QueuedJob job) {
    std::lock_guard lock(m_Mutex);
    m_Ring.PushBack(std::move(job));
    m_ApproxSize.fetch_add(1, std::memory_order_release);
}

bool JobSystem::WorkerQueue::PopLocal(QueuedJob& outJob) {
    if (m_ApproxSize.load(std::memory_order_acquire) == 0) {
        return false;
    }
    std::lock_guard lock(m_Mutex);
    if (!m_Ring.PopBack(outJob)) {
        return false;
    }
    m_ApproxSize.fetch_sub(1, std::memory_order_release);
    return true;
}

bool JobSystem::WorkerQueue::Steal(QueuedJob& outJob) {
    if (m_ApproxSize.load(std::memory_order_acquire) == 0) {
        return false;
    }
    std::lock_guard lock(m_Mutex);
    if (!m_Ring.PopFront(outJob)) {
        return false;
    }
    m_ApproxSize.fetch_sub(1, std::memory_order_release);
    return true;
}

bool JobSystem::WorkerQueue::Empty() const noexcept {
    return m_ApproxSize.load(std::memory_order_acquire) == 0;
}

void JobSystem::GlobalQueue::Push(QueuedJob job) {
    std::lock_guard lock(m_Mutex);
    m_Ring.PushBack(std::move(job));
    m_ApproxSize.fetch_add(1, std::memory_order_relaxed);
}

bool JobSystem::GlobalQueue::Pop(QueuedJob& outJob) {
    if (m_ApproxSize.load(std::memory_order_relaxed) == 0) {
        return false;
    }
    std::lock_guard lock(m_Mutex);
    if (!m_Ring.PopFront(outJob)) {
        return false;
    }
    m_ApproxSize.fetch_sub(1, std::memory_order_relaxed);
    return true;
}

bool JobSystem::GlobalQueue::Empty() const noexcept {
    return m_ApproxSize.load(std::memory_order_relaxed) == 0;
}

std::shared_ptr<JobState> JobSystem::AcquireJobState() {
    JobState* raw = nullptr;
    auto& pool = GetJobStatePool();
    if (pool.Alive.load(std::memory_order_acquire)) {
        std::lock_guard lock(pool.Mutex);
        if (pool.Alive.load(std::memory_order_acquire) && !pool.Free.empty()) {
            raw = pool.Free.back();
            pool.Free.pop_back();
        }
    }
    if (!raw) {
        raw = new JobState();
    }
    return std::shared_ptr<JobState>(raw, &RecycleJobState);
}

JobSystem::JobSystem(uint32_t workerCount)
    : m_WorkerCount(workerCount) {
    ENGINE_CORE_TRACE_FUNC();
    m_PendingJobs.store(0, std::memory_order_relaxed);
    m_WaitingWorkers.store(0, std::memory_order_relaxed);
    m_QueuesAlive.store(true, std::memory_order_release);
    m_WorkerQueues.reserve(workerCount);
    for (uint32_t i = 0; i < workerCount; ++i) {
        m_WorkerQueues.push_back(std::make_unique<WorkerQueue>());
    }

    m_Workers.reserve(workerCount);
    try {
        for (uint32_t i = 0; i < workerCount; ++i) {
            m_Workers.emplace_back([this, i](std::stop_token stopToken) {
                WorkerLoop(stopToken, i);
            });
        }
    } catch (...) {
        ENGINE_CORE_ERROR("JobSystem: Exception spawning worker threads (created {}/{})",
                          m_Workers.size(), workerCount);
        m_Initialized.store(false, std::memory_order_release);
        for (auto& worker : m_Workers) {
            worker.request_stop();
        }
        {
            std::lock_guard lock(m_WakeMutex);
            m_WakeCV.notify_all();
        }
        m_Workers.clear();
        throw;
    }

    m_Initialized.store(true, std::memory_order_release);
    ENGINE_CORE_INFO("JobSystem initialized with {} worker threads", m_WorkerCount);
}

JobSystem::~JobSystem() {
    ENGINE_CORE_TRACE_FUNC();
    m_Initialized.store(false, std::memory_order_release);
    if (!m_Workers.empty()) {
        for (auto& worker : m_Workers) {
            worker.request_stop();
        }
        {
            std::lock_guard lock(m_WakeMutex);
            m_WakeCV.notify_all();
        }
        m_Workers.clear();
    }
    m_QueuesAlive.store(false, std::memory_order_release);
    DrainQueuedJobsOnShutdown();
    m_WorkerQueues.clear();
    m_PendingJobs.store(0, std::memory_order_relaxed);
    m_WaitingWorkers.store(0, std::memory_order_relaxed);
}

void JobSystem::Init(uint32_t workerCount) {
    ENGINE_CORE_TRACE_FUNC();
    std::unique_lock lifecycleLock(s_LifecycleMutex);
    if (s_Instance && s_Instance->m_Initialized.load(std::memory_order_acquire)) {
        ENGINE_CORE_WARN("JobSystem::Init called while already initialized");
        return;
    }

    if (workerCount == 0) {
        uint32_t numCores = std::thread::hardware_concurrency();
        workerCount = (numCores > 1) ? (numCores - 1) : 1;
        ENGINE_CORE_DEBUG("JobSystem: Auto-detected {} worker threads (hardware_concurrency={})", workerCount, numCores);
    }

    s_AllowStatePooling.store(true, std::memory_order_release);
    s_Instance = std::make_unique<JobSystem>(workerCount);
    s_ActiveInstance.store(s_Instance.get(), std::memory_order_seq_cst);
}

void JobSystem::Shutdown() {
    ENGINE_CORE_TRACE_FUNC();
    std::unique_lock lifecycleLock(s_LifecycleMutex);
    JobSystem* instance = s_ActiveInstance.exchange(nullptr, std::memory_order_seq_cst);
    if (!instance) {
        if (!s_Instance) {
            s_AllowStatePooling.store(false, std::memory_order_release);
            DrainJobStatePool();
            return;
        }
        instance = s_Instance.get();
    }

    instance->m_Initialized.store(false, std::memory_order_release);
    while (s_ActiveReaders.load(std::memory_order_seq_cst) > 0) {
        std::this_thread::yield();
    }
    ENGINE_CORE_INFO("Shutting down JobSystem...");

    // 1. Signal stop to all workers; WorkerLoop will finish draining pending queued jobs before exiting
    for (auto& worker : instance->m_Workers) {
        worker.request_stop();
    }

    // 2. Wake all sleeping workers
    {
        std::lock_guard lock(instance->m_WakeMutex);
        instance->m_WakeCV.notify_all();
    }

    // 3. Join workers before tearing down queues/instance
    instance->m_Workers.clear();

    // 4. Flush any remaining queued items defensively
    instance->m_QueuesAlive.store(false, std::memory_order_release);
    std::unique_ptr<JobSystem> doomed = std::move(s_Instance);

    if (doomed) {
        doomed->DrainQueuedJobsOnShutdown();
        doomed->m_WorkerQueues.clear();
        doomed->m_PendingJobs.store(0, std::memory_order_relaxed);
        doomed->m_WaitingWorkers.store(0, std::memory_order_relaxed);
        doomed.reset();
    }

    s_AllowStatePooling.store(false, std::memory_order_release);
    DrainJobStatePool();
    ENGINE_CORE_INFO("JobSystem shutdown complete");
}

bool JobSystem::IsInitialized() noexcept {
    s_ActiveReaders.fetch_add(1, std::memory_order_seq_cst);
    JobSystem* inst = s_ActiveInstance.load(std::memory_order_seq_cst);
    const bool initialized = (inst != nullptr && inst->m_Initialized.load(std::memory_order_acquire));
    s_ActiveReaders.fetch_sub(1, std::memory_order_release);
    return initialized;
}

uint32_t JobSystem::GetWorkerCount() noexcept {
    s_ActiveReaders.fetch_add(1, std::memory_order_seq_cst);
    JobSystem* inst = s_ActiveInstance.load(std::memory_order_seq_cst);
    const uint32_t workers = (inst && inst->m_Initialized.load(std::memory_order_acquire)) ? inst->m_WorkerCount : 0;
    s_ActiveReaders.fetch_sub(1, std::memory_order_release);
    return workers;
}

size_t JobSystem::GetPendingJobCount() noexcept {
    s_ActiveReaders.fetch_add(1, std::memory_order_seq_cst);
    JobSystem* inst = s_ActiveInstance.load(std::memory_order_seq_cst);
    const size_t pending = (inst && inst->m_Initialized.load(std::memory_order_acquire))
        ? inst->m_PendingJobs.load(std::memory_order_relaxed)
        : 0;
    s_ActiveReaders.fetch_sub(1, std::memory_order_release);
    return pending;
}

uint32_t JobSystem::GetWaitingWorkerCount() noexcept {
    s_ActiveReaders.fetch_add(1, std::memory_order_seq_cst);
    JobSystem* inst = s_ActiveInstance.load(std::memory_order_seq_cst);
    const uint32_t waiting = (inst && inst->m_Initialized.load(std::memory_order_acquire))
        ? inst->m_WaitingWorkers.load(std::memory_order_relaxed)
        : 0;
    s_ActiveReaders.fetch_sub(1, std::memory_order_release);
    return waiting;
}

int32_t JobSystem::GetCurrentWorkerIndex() noexcept {
    return t_WorkerIndex;
}

JobHandle JobSystem::Dispatch(std::function<void()> job) {
    if (!job) {
        ENGINE_CORE_WARN("JobSystem::Dispatch ignored empty job callback");
        return JobHandle{};
    }

    auto jobState = AcquireJobState();
    jobState->jobFunction = std::move(job);

    bool submitted = false;
    {
        ActiveReaderGuard readerGuard;
        JobSystem* inst = s_ActiveInstance.load(std::memory_order_seq_cst);
        if (inst && inst->m_Initialized.load(std::memory_order_acquire)) {
            inst->SubmitJob(jobState);
            submitted = true;
        }
    }
    if (submitted) {
        return JobHandle{ jobState };
    }

    static std::atomic<bool> s_WarnedInlineDispatch{ false };
    if (!s_WarnedInlineDispatch.exchange(true, std::memory_order_relaxed)) {
        ENGINE_CORE_DEBUG("JobSystem::Dispatch executing job inline (JobSystem uninitialized)");
    }
    ExecuteJobState(jobState);
    return JobHandle{ jobState };
}

JobHandle JobSystem::DispatchAfter(const JobHandle& dependency, std::function<void()> job) {
    if (!job) {
        ENGINE_CORE_WARN("JobSystem::DispatchAfter ignored empty job callback");
        return JobHandle{};
    }
    if (!dependency.IsValid() || dependency.IsComplete()) {
        return Dispatch(std::move(job));
    }

    auto jobState = AcquireJobState();
    jobState->jobFunction = std::move(job);
    jobState->pendingDependencies.store(1, std::memory_order_release);

    bool alreadyFinished = false;
    {
        std::lock_guard lock(dependency.m_State->continuationMutex);
        if (dependency.m_State->isFinished.load(std::memory_order_acquire)) {
            alreadyFinished = true;
        } else {
            dependency.m_State->continuations.push_back(jobState);
        }
    }

    if (alreadyFinished) {
        if (jobState->pendingDependencies.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            SubmitOrExecuteJobState(jobState);
        }
    }
    return JobHandle{ jobState };
}

JobHandle JobSystem::DispatchAfter(const std::vector<JobHandle>& dependencies, std::function<void()> job) {
    if (!job) {
        ENGINE_CORE_WARN("JobSystem::DispatchAfter ignored empty job callback");
        return JobHandle{};
    }

    auto jobState = AcquireJobState();
    jobState->jobFunction = std::move(job);

    std::vector<std::shared_ptr<JobState>> pendingDeps;
    pendingDeps.reserve(dependencies.size());

    for (const auto& dep : dependencies) {
        if (dep.IsValid() && !dep.IsComplete()) {
            pendingDeps.push_back(dep.m_State);
        }
    }

    if (pendingDeps.empty()) {
        SubmitOrExecuteJobState(jobState);
        return JobHandle{ jobState };
    }

    jobState->pendingDependencies.store(static_cast<uint32_t>(pendingDeps.size()), std::memory_order_release);

    for (const auto& depState : pendingDeps) {
        bool alreadyFinished = false;
        {
            std::lock_guard lock(depState->continuationMutex);
            if (depState->isFinished.load(std::memory_order_acquire)) {
                alreadyFinished = true;
            } else {
                depState->continuations.push_back(jobState);
            }
        }

        if (alreadyFinished) {
            if (jobState->pendingDependencies.fetch_sub(1, std::memory_order_acq_rel) == 1) {
                SubmitOrExecuteJobState(jobState);
                break;
            }
        }
    }

    return JobHandle{ jobState };
}

void JobSystem::Wait(const JobHandle& handle) {
    handle.Wait();
}

void JobSystem::WaitAll(const std::vector<JobHandle>& handles) {
    for (const auto& handle : handles) {
        handle.Wait();
    }
}

bool JobSystem::PopWorkerJob(uint32_t index, QueuedJob& outJob) {
    if (m_WorkerQueues[index]->PopLocal(outJob)) {
        m_PendingJobs.fetch_sub(1, std::memory_order_acq_rel);
        return true;
    }
    return false;
}

bool JobSystem::StealWorkerJob(uint32_t index, QueuedJob& outJob) {
    if (m_WorkerQueues[index]->Steal(outJob)) {
        m_PendingJobs.fetch_sub(1, std::memory_order_acq_rel);
        return true;
    }
    return false;
}

bool JobSystem::PopGlobalJob(QueuedJob& outJob) {
    if (m_GlobalQueue.Empty()) {
        return false;
    }
    if (m_GlobalQueue.Pop(outJob)) {
        m_PendingJobs.fetch_sub(1, std::memory_order_acq_rel);
        return true;
    }
    return false;
}

void JobSystem::WorkerLoop(std::stop_token stopToken, uint32_t workerIndex) {
    t_WorkerIndex = static_cast<int32_t>(workerIndex);
    t_StealCursor = workerIndex + 1;
    ENGINE_CORE_DEBUG("JobSystem: Worker {} started", workerIndex);

    while (!stopToken.stop_requested() || HasPendingWork()) {
        QueuedJob job = FindWork(workerIndex);
        if (job.IsValid()) {
            job.Execute();
        } else if (stopToken.stop_requested()) {
            if (!HasPendingWork()) {
                break;
            }
            std::this_thread::yield();
        } else {
            std::unique_lock lock(m_WakeMutex);
            m_WaitingWorkers.fetch_add(1, std::memory_order_seq_cst);
            if (stopToken.stop_requested() || m_PendingJobs.load(std::memory_order_seq_cst) > 0) {
                m_WaitingWorkers.fetch_sub(1, std::memory_order_relaxed);
                continue;
            }

            m_WakeCV.wait(lock, [&]() {
                return stopToken.stop_requested() || m_PendingJobs.load(std::memory_order_seq_cst) > 0;
            });
            m_WaitingWorkers.fetch_sub(1, std::memory_order_relaxed);
        }
    }

    ENGINE_CORE_DEBUG("JobSystem: Worker {} exiting", workerIndex);
    t_WorkerIndex = -1;
}

QueuedJob JobSystem::FindWork(uint32_t workerIndex) {
    QueuedJob job;

    // 1. Try local worker queue (LIFO for hot cache)
    if (PopWorkerJob(workerIndex, job)) {
        return job;
    }

    // 2. Work stealing from other workers (rotated cursor + atomic m_ApproxSize fast-exit)
    const uint32_t count = static_cast<uint32_t>(m_WorkerQueues.size());
    if (count > 1) {
        const uint32_t startOffset = t_StealCursor++;
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t victim = (startOffset + i) % count;
            if (victim == workerIndex) {
                continue;
            }
            if (StealWorkerJob(victim, job)) {
                return job;
            }
        }
    }

    // 3. Fallback global queue (fast atomic empty check)
    if (PopGlobalJob(job)) {
        return job;
    }

    return {};
}

void JobSystem::SubmitQueuedJob(QueuedJob&& job) {
    m_PendingJobs.fetch_add(1, std::memory_order_seq_cst);

    try {
        const int32_t wIdx = t_WorkerIndex;
        if (wIdx >= 0 && static_cast<size_t>(wIdx) < m_WorkerQueues.size()) {
            m_WorkerQueues[wIdx]->Push(std::move(job));
        } else if (!m_WorkerQueues.empty()) {
            static std::atomic<uint32_t> s_WorkerDispatchIndex{ 0 };
            const uint32_t idx = s_WorkerDispatchIndex.fetch_add(1, std::memory_order_relaxed) % static_cast<uint32_t>(m_WorkerQueues.size());
            m_WorkerQueues[idx]->Push(std::move(job));
        } else {
            m_GlobalQueue.Push(std::move(job));
        }
    } catch (...) {
        ENGINE_CORE_ERROR("JobSystem::SubmitQueuedJob failed to enqueue job");
        m_PendingJobs.fetch_sub(1, std::memory_order_seq_cst);
        throw;
    }

    if (m_WaitingWorkers.load(std::memory_order_seq_cst) > 0) {
        std::lock_guard lock(m_WakeMutex);
        m_WakeCV.notify_one();
    }
}

void JobSystem::SubmitQueuedJobsBatch(std::span<const QueuedJob> jobs, size_t* outPushed) {
    if (outPushed) {
        *outPushed = 0;
    }
    if (jobs.empty()) {
        return;
    }
    const size_t batchSize = jobs.size();
    m_PendingJobs.fetch_add(batchSize, std::memory_order_seq_cst);

    size_t pushed = 0;
    try {
        const size_t qCount = m_WorkerQueues.size();
        const int32_t wIdx = t_WorkerIndex;
        if (wIdx >= 0 && static_cast<size_t>(wIdx) < qCount) {
            for (; pushed < batchSize; ++pushed) {
                QueuedJob copy = jobs[pushed];
                m_WorkerQueues[wIdx]->Push(std::move(copy));
            }
        } else if (qCount > 0) {
            static std::atomic<uint32_t> s_BatchDispatchIndex{ 0 };
            uint32_t baseIdx = s_BatchDispatchIndex.fetch_add(static_cast<uint32_t>(batchSize), std::memory_order_relaxed);
            for (; pushed < batchSize; ++pushed) {
                QueuedJob copy = jobs[pushed];
                m_WorkerQueues[(baseIdx + pushed) % qCount]->Push(std::move(copy));
            }
        } else {
            for (; pushed < batchSize; ++pushed) {
                QueuedJob copy = jobs[pushed];
                m_GlobalQueue.Push(std::move(copy));
            }
        }
        if (outPushed) {
            *outPushed = pushed;
        }
    } catch (...) {
        ENGINE_CORE_ERROR("JobSystem::SubmitQueuedJobsBatch failed after pushing {}/{} jobs", pushed, batchSize);
        if (outPushed) {
            *outPushed = pushed;
        }
        if (pushed < batchSize) {
            m_PendingJobs.fetch_sub(batchSize - pushed, std::memory_order_seq_cst);
        }
        if (pushed > 0 && m_WaitingWorkers.load(std::memory_order_seq_cst) > 0) {
            std::lock_guard lock(m_WakeMutex);
            if (pushed == 1) {
                m_WakeCV.notify_one();
            } else {
                m_WakeCV.notify_all();
            }
        }
        throw;
    }

    if (m_WaitingWorkers.load(std::memory_order_seq_cst) > 0) {
        std::lock_guard lock(m_WakeMutex);
        if (batchSize == 1) {
            m_WakeCV.notify_one();
        } else {
            m_WakeCV.notify_all();
        }
    }
}

void JobSystem::SubmitJob(std::shared_ptr<JobState> job) {
    if (!job) return;
    QueuedJob entry;
    entry.retainedState = std::move(job);
    SubmitQueuedJob(std::move(entry));
}

void JobSystem::SubmitOrExecuteJobState(std::shared_ptr<JobState> jobState) {
    if (!jobState) return;
    bool submitted = false;
    {
        ActiveReaderGuard readerGuard;
        JobSystem* inst = s_ActiveInstance.load(std::memory_order_seq_cst);
        if (inst && inst->m_Initialized.load(std::memory_order_acquire)) {
            inst->SubmitJob(jobState);
            submitted = true;
        }
    }
    if (!submitted) {
        ExecuteJobState(jobState);
    }
}

void JobSystem::SubmitRawJob(QueuedJob::RawCallback callback, void* userData) {
    if (!callback) return;
    bool submitted = false;
    {
        ActiveReaderGuard readerGuard;
        JobSystem* inst = s_ActiveInstance.load(std::memory_order_seq_cst);
        if (inst && inst->m_Initialized.load(std::memory_order_acquire)) {
            QueuedJob entry;
            entry.callback = callback;
            entry.userData = userData;
            inst->SubmitQueuedJob(std::move(entry));
            submitted = true;
        }
    }
    if (!submitted) {
        static std::atomic<bool> s_WarnedInlineRaw{ false };
        if (!s_WarnedInlineRaw.exchange(true, std::memory_order_relaxed)) {
            ENGINE_CORE_TRACE("JobSystem::SubmitRawJob executing callback inline (JobSystem uninitialized)");
        }
        callback(userData);
    }
}

void JobSystem::SubmitRawJobsBatch(std::span<const QueuedJob> jobs) {
    if (jobs.empty()) return;
    bool submitted = false;
    {
        ActiveReaderGuard readerGuard;
        JobSystem* inst = s_ActiveInstance.load(std::memory_order_seq_cst);
        if (inst && inst->m_Initialized.load(std::memory_order_acquire)) {
            inst->SubmitQueuedJobsBatch(jobs);
            submitted = true;
        }
    }
    if (!submitted) {
        for (const auto& job : jobs) {
            if (job.callback) {
                job.callback(job.userData);
            }
        }
    }
}

size_t JobSystem::TrySubmitRawJobsBatch(std::span<const QueuedJob> jobs, std::exception_ptr& outError) noexcept {
    if (jobs.empty()) {
        return 0;
    }

    size_t submittedCount = 0;
    bool handledByPool = false;
    {
        ActiveReaderGuard readerGuard;
        JobSystem* inst = s_ActiveInstance.load(std::memory_order_seq_cst);
        if (inst && inst->m_Initialized.load(std::memory_order_acquire)) {
            handledByPool = true;
            try {
                inst->SubmitQueuedJobsBatch(jobs, &submittedCount);
            } catch (...) {
                ENGINE_CORE_ERROR("JobSystem::TrySubmitRawJobsBatch caught exception during batch submission");
                outError = std::current_exception();
            }
        }
    }

    if (!handledByPool) {
        for (const auto& job : jobs) {
            ++submittedCount;
            if (job.callback) {
                try {
                    job.callback(job.userData);
                } catch (...) {
                    ENGINE_CORE_ERROR("JobSystem::TrySubmitRawJobsBatch caught exception during inline fallback");
                    if (!outError) {
                        outError = std::current_exception();
                    }
                }
            }
        }
    }

    return submittedCount;
}

void JobSystem::ExecuteJobState(const std::shared_ptr<JobState>& jobState) {
    if (!jobState) return;

    struct CompletionGuard {
        const std::shared_ptr<JobState>& state;
        ~CompletionGuard() noexcept {
            state->jobFunction = nullptr;
            state->isFinished.store(true, std::memory_order_release);
            state->isFinished.notify_all();

            std::vector<std::shared_ptr<JobState>> pendingContinuations;
            {
                std::lock_guard lock(state->continuationMutex);
                pendingContinuations.swap(state->continuations);
            }

            for (auto& cont : pendingContinuations) {
                if (cont && cont->pendingDependencies.fetch_sub(1, std::memory_order_acq_rel) == 1) {
                    try {
                        SubmitOrExecuteJobState(cont);
                    } catch (...) {
                        ENGINE_CORE_ERROR("JobSystem: Failed to submit continuation job; executing inline");
                        ExecuteJobState(cont);
                    }
                }
            }
        }
    } completionGuard{ jobState };

    if (jobState->jobFunction) {
        try {
            jobState->jobFunction();
        } catch (const std::exception& e) {
            ENGINE_CORE_ERROR("JobSystem: Unhandled exception in dispatched job: {}", e.what());
        } catch (...) {
            ENGINE_CORE_ERROR("JobSystem: Unhandled unknown exception in dispatched job");
        }
    }
}

void JobSystem::DrainQueuedJobsOnShutdown() noexcept {
    ENGINE_CORE_TRACE_FUNC();
    bool drainedAny = true;
    while (drainedAny) {
        drainedAny = false;
        QueuedJob job;
        while (PopGlobalJob(job)) {
            drainedAny = true;
            job.Execute();
        }
        for (size_t i = 0; i < m_WorkerQueues.size(); ++i) {
            while (PopWorkerJob(static_cast<uint32_t>(i), job)) {
                drainedAny = true;
                job.Execute();
            }
        }
    }
}

bool JobSystem::HasPendingWork() const {
    return m_PendingJobs.load(std::memory_order_acquire) > 0;
}

bool JobSystem::ExecuteOneJob() {
    QueuedJob job;
    {
        ActiveReaderGuard readerGuard;
        JobSystem* inst = s_ActiveInstance.load(std::memory_order_seq_cst);
        if (inst &&
            inst->m_QueuesAlive.load(std::memory_order_acquire) &&
            inst->m_PendingJobs.load(std::memory_order_acquire) > 0)
        {
            const int32_t wIdx = t_WorkerIndex;
            if (wIdx >= 0 && static_cast<size_t>(wIdx) < inst->m_WorkerQueues.size()) {
                job = inst->FindWork(static_cast<uint32_t>(wIdx));
            } else {
                const uint32_t count = static_cast<uint32_t>(inst->m_WorkerQueues.size());
                if (count > 0) {
                    const uint32_t startOffset = t_StealCursor++;
                    for (uint32_t i = 0; i < count; ++i) {
                        if (inst->StealWorkerJob((startOffset + i) % count, job)) {
                            break;
                        }
                    }
                }
                if (!job.IsValid()) {
                    inst->PopGlobalJob(job);
                }
            }
        }
    }

    if (job.IsValid()) {
        job.Execute();
        return true;
    }

    return false;
}

} // namespace Engine
