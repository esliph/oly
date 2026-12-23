#pragma once

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <type_traits>
#include <vector>

namespace oly::core {

  // Fork-join work: several threads call tryRunOne at once until done() is true.
  class Job {
   public:
    virtual ~Job() = default;

    // Runs one piece and returns true, or returns false when no piece is ready now.
    virtual bool tryRunOne(uint32_t thread) = 0;
    virtual bool done() const noexcept = 0;
    // Hands out no new piece; done() becomes true once the pieces already started return.
    virtual void cancel() noexcept = 0;
  };

  class JobPool {
   private:
    struct Entry;

    uint32_t threadCount_;
    std::vector<std::thread> workers_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::vector<Entry*> active_;
    bool stopping_ = false;

   public:
    // 0 means std::thread::hardware_concurrency(), or 1 when it reports 0.
    explicit JobPool(uint32_t threadCount);
    JobPool(const JobPool&) = delete;
    JobPool& operator=(const JobPool&) = delete;
    ~JobPool();

    uint32_t threadCount() const noexcept;
    // 0 on a thread that is not one of this pool's workers, 1..threadCount() - 1 on a worker.
    uint32_t currentThread() const noexcept;
    // Returns once job.done(). The calling thread works on the job too; a piece may call run again (nested).
    // The first exception a piece throws, on any thread, cancels the job and is rethrown here.
    void run(Job& job);

   private:
    void workerLoop(uint32_t index);
    static bool step(Entry& entry, uint32_t thread) noexcept;
  };

  namespace detail {

    template <class Body>
    class ForJob final : public Job {
     private:
      std::atomic<uint32_t> next_{0};
      std::atomic<uint32_t> finished_{0};
      std::atomic<uint32_t> target_;
      uint32_t count_;
      Body& body_;

     public:
      ForJob(uint32_t count, Body& body)
        : target_(count),
          count_(count),
          body_(body) {}

      bool tryRunOne(uint32_t thread) override {
        if (next_.load(std::memory_order_relaxed) >= count_) {
          return false;
        }

        const uint32_t index = next_.fetch_add(1, std::memory_order_relaxed);

        if (index >= count_) {
          return false;
        }

        struct Finish {
          std::atomic<uint32_t>& finished;

          ~Finish() {
            finished.fetch_add(1, std::memory_order_release);
          }
        } finish{finished_};

        body_(index, thread);

        return true;
      }

      bool done() const noexcept override {
        return finished_.load(std::memory_order_acquire) == target_.load(std::memory_order_acquire);
      }

      // A piece that threw still counts as finished: the claimed pieces are exactly the ones done() waits for.
      // Only the first cancel sees unclaimed pieces; a later one would raise the target back to count_.
      void cancel() noexcept override {
        const uint32_t claimed = next_.exchange(count_, std::memory_order_relaxed);

        if (claimed < count_) {
          target_.store(claimed, std::memory_order_release);
        }
      }
    };

  }

  // Calls body(index, thread) once for each index in [0, count) on the pool's threads.
  template <class Body>
  void parallelFor(JobPool& pool, uint32_t count, Body&& body) {
    detail::ForJob<std::remove_reference_t<Body>> job(count, body);

    pool.run(job);
  }

}
