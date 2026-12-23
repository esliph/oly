#include "oly/core/job_pool.hpp"

#include <algorithm>
#include <exception>

#include "oly/core/assert.hpp"

namespace oly::core {

  namespace {

    constexpr bool HasThreads = OLY_HAS_THREADS != 0;

    thread_local const JobPool* workerPool = nullptr;
    thread_local uint32_t workerIndex = 0;

    [[maybe_unused]] constexpr uint32_t MaxThreads = 1024;

    uint32_t resolveThreadCount(uint32_t requested) {
      if (requested == 0) {
        if (!HasThreads) {
          return 1;
        }

        const uint32_t hardware = std::thread::hardware_concurrency();

        return hardware == 0 ? 1 : hardware;
      }

      OLY_ASSERT(HasThreads || requested == 1, "JobPool: threadCount={} needs threads, which this web build lacks", requested);
      OLY_ASSERT(requested <= MaxThreads, "JobPool: threadCount={} exceeds the limit of {}", requested, MaxThreads);

      return HasThreads ? requested : 1;
    }

  }

  struct JobPool::Entry {
    Job* job;
    std::atomic<uint32_t> inside{0};
    std::mutex errorMutex;
    std::exception_ptr error;

    explicit Entry(Job& target)
      : job(&target) {}
  };

  JobPool::JobPool(uint32_t threadCount)
    : threadCount_(resolveThreadCount(threadCount)) {
    workers_.reserve(threadCount_ - 1);

    for (uint32_t index = 1; index < threadCount_; ++index) {
      workers_.emplace_back([this, index] { workerLoop(index); });
    }
  }

  JobPool::~JobPool() {
    {
      std::lock_guard<std::mutex> lock(mutex_);

      stopping_ = true;
    }

    wake_.notify_all();

    for (std::thread& worker : workers_) {
      worker.join();
    }
  }

  uint32_t JobPool::threadCount() const noexcept {
    return threadCount_;
  }

  uint32_t JobPool::currentThread() const noexcept {
    return workerPool == this ? workerIndex : 0;
  }

  void JobPool::run(Job& job) {
    Entry entry(job);

    const uint32_t thread = currentThread();
    const bool shared = threadCount_ > 1;

    if (shared) {
      {
        std::lock_guard<std::mutex> lock(mutex_);

        active_.push_back(&entry);
      }

      wake_.notify_all();
    }

    while (!job.done()) {
      if (!step(entry, thread)) {
        std::this_thread::yield();
      }
    }

    if (shared) {
      {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto position = std::find(active_.begin(), active_.end(), &entry);

        active_.erase(position);
      }

      while (entry.inside.load(std::memory_order_acquire) != 0) {
        std::this_thread::yield();
      }
    }

    if (entry.error) {
      std::rethrow_exception(entry.error);
    }
  }

  bool JobPool::step(Entry& entry, uint32_t thread) noexcept {
    try {
      return entry.job->tryRunOne(thread);
    } catch (...) {
      {
        std::lock_guard<std::mutex> lock(entry.errorMutex);

        if (!entry.error) {
          entry.error = std::current_exception();
        }
      }

      entry.job->cancel();

      return true;
    }
  }

  // A worker spins on the active jobs instead of sleeping: a job's ready queue releases pieces without telling the pool.
  void JobPool::workerLoop(uint32_t index) {
    workerPool = this;
    workerIndex = index;

    size_t attempt = 0;

    while (true) {
      Entry* entry = nullptr;

      {
        std::unique_lock<std::mutex> lock(mutex_);

        wake_.wait(lock, [this] { return stopping_ || !active_.empty(); });

        if (stopping_) {
          return;
        }

        entry = active_[active_.size() - 1 - attempt % active_.size()];
        entry->inside.fetch_add(1, std::memory_order_relaxed);
      }

      bool ran = false;

      while (!entry->job->done() && step(*entry, index)) {
        ran = true;
      }

      entry->inside.fetch_sub(1, std::memory_order_release);

      if (ran) {
        attempt = 0;
      } else {
        ++attempt;
        std::this_thread::yield();
      }
    }
  }

}
