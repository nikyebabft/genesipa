#include "simulation_internal.hpp"

#include <condition_variable>
#include <mutex>
#include <thread>

namespace genesis::detail {

namespace {

class RowWorkerPool {
public:
    ~RowWorkerPool() {
        {
            std::scoped_lock lock(mutex_);
            stopping_ = true;
            generation_ += 1;
        }
        workReady_.notify_all();
        for (auto& worker : workers_) {
            if (worker.joinable()) {
                worker.join();
            }
        }
    }

    void Run(int rowCount, int requestedThreads, const std::function<void(int, int, int)>& fn) {
        int threads = requestedThreads > 0 ? requestedThreads : static_cast<int>(std::thread::hardware_concurrency());
        threads = std::clamp(threads, 1, 32);
        if (rowCount < 96 || threads == 1) {
            fn(0, rowCount, 0);
            return;
        }

        EnsureThreads(threads - 1);

        {
            std::scoped_lock lock(mutex_);
            task_ = fn;
            rowCount_ = rowCount;
            rowsPerThread_ = (rowCount + threads - 1) / threads;
            activeWorkers_ = threads - 1;
            activeThreadCount_ = threads;
            generation_ += 1;
        }
        workReady_.notify_all();

        const int mainBegin = 0;
        const int mainEnd = std::min(rowsPerThread_, rowCount);
        if (mainBegin < mainEnd) {
            fn(mainBegin, mainEnd, 0);
        }

        std::unique_lock lock(mutex_);
        workDone_.wait(lock, [&] { return activeWorkers_ == 0; });
        task_ = nullptr;
        activeThreadCount_ = 1;
        rowCount_ = 0;
        rowsPerThread_ = 0;
    }

private:
    void EnsureThreads(int count) {
        while (static_cast<int>(workers_.size()) < count) {
            const int workerIndex = static_cast<int>(workers_.size()) + 1;
            workers_.emplace_back([this, workerIndex]() { WorkerLoop(workerIndex); });
        }
    }

    void WorkerLoop(int workerIndex) {
        std::size_t seenGeneration = 0;
        std::unique_lock lock(mutex_);
        while (true) {
            workReady_.wait(lock, [&] { return stopping_ || generation_ != seenGeneration; });
            if (stopping_) {
                break;
            }

            const std::size_t generation = generation_;
            const int activeThreads = activeThreadCount_;
            const int rowCount = rowCount_;
            const int rowsPerThread = rowsPerThread_;
            auto task = task_;
            seenGeneration = generation;

            if (workerIndex >= activeThreads) {
                continue;
            }

            const int begin = workerIndex * rowsPerThread;
            const int end = std::min(begin + rowsPerThread, rowCount);
            lock.unlock();
            if (begin < end && task) {
                task(begin, end, workerIndex);
            }
            lock.lock();
            activeWorkers_ -= 1;
            if (activeWorkers_ == 0) {
                workDone_.notify_one();
            }
        }
    }

    std::mutex mutex_;
    std::condition_variable workReady_;
    std::condition_variable workDone_;
    std::vector<std::thread> workers_;
    std::function<void(int, int, int)> task_;
    int rowCount_ = 0;
    int rowsPerThread_ = 0;
    int activeWorkers_ = 0;
    int activeThreadCount_ = 1;
    std::size_t generation_ = 0;
    bool stopping_ = false;
};

}  // namespace

void ParallelForRows(int rowCount, int requestedThreads, const std::function<void(int, int, int)>& fn) {
    static RowWorkerPool pool;
    pool.Run(rowCount, requestedThreads, fn);
}

}  // namespace genesis::detail
