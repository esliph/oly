#include "oly/core/job_pool.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <ctime>
#include <stdexcept>
#include <thread>
#include <vector>

#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
#define OLY_TEST_WITHOUT_THREADS 1
#endif

namespace {

  // A chain of pieces: piece i + 1 is ready only after piece i finished.
  class ChainJob final : public oly::core::Job {
   private:
    std::atomic<uint32_t> claimed_{0};
    std::atomic<uint32_t> finished_{0};
    std::atomic<bool> cancelled_{false};
    uint32_t count_;
    std::vector<uint32_t> order_;

   public:
    explicit ChainJob(uint32_t count)
      : count_(count) {}

    bool tryRunOne(uint32_t) override {
      const uint32_t index = finished_.load(std::memory_order_acquire);

      if (index >= count_ || cancelled_.load(std::memory_order_acquire)) {
        return false;
      }

      uint32_t expected = index;

      if (!claimed_.compare_exchange_strong(expected, index + 1, std::memory_order_acq_rel)) {
        return false;
      }

      order_.push_back(index);
      finished_.store(index + 1, std::memory_order_release);

      return true;
    }

    bool done() const noexcept override {
      if (cancelled_.load(std::memory_order_acquire)) {
        return claimed_.load(std::memory_order_acquire) == finished_.load(std::memory_order_acquire);
      }

      return finished_.load(std::memory_order_acquire) == count_;
    }

    void cancel() noexcept override {
      cancelled_.store(true, std::memory_order_release);
    }

    const std::vector<uint32_t>& order() const {
      return order_;
    }
  };

}

TEST_CASE("parallelFor calls each index once") {
#ifdef OLY_TEST_WITHOUT_THREADS
  oly::core::JobPool pool(1);
#else
  oly::core::JobPool pool(4);
#endif

  std::vector<std::atomic<uint32_t>> calls(10000);

  oly::core::parallelFor(pool, 10000, [&](uint32_t index, uint32_t) { calls[index].fetch_add(1, std::memory_order_relaxed); });

  for (const std::atomic<uint32_t>& count : calls) {
    CHECK(count.load() == 1);
  }
}

TEST_CASE("one thread runs every index in order on the calling thread") {
  oly::core::JobPool pool(1);
  std::vector<uint32_t> indices;
  std::vector<uint32_t> threads;

  oly::core::parallelFor(pool, 100, [&](uint32_t index, uint32_t thread) {
    indices.push_back(index);
    threads.push_back(thread);
  });

  REQUIRE(indices.size() == 100);
  CHECK(pool.threadCount() == 1);

  for (uint32_t index = 0; index < 100; ++index) {
    CHECK(indices[index] == index);
    CHECK(threads[index] == 0);
  }
}

TEST_CASE("threadCount 0 means the hardware's threads, or 1 when it reports none") {
#ifdef OLY_TEST_WITHOUT_THREADS
  oly::core::JobPool pool(0);

  CHECK(pool.threadCount() == 1);
#else
  oly::core::JobPool pool(0);

  CHECK(pool.threadCount() == std::max(1u, std::thread::hardware_concurrency()));
#endif
}

#ifndef OLY_TEST_WITHOUT_THREADS

TEST_CASE("currentThread is 0 outside the pool and the body's thread argument inside it") {
  oly::core::JobPool pool(4);
  std::atomic<uint32_t> mismatches{0};
  std::atomic<uint32_t> outOfRange{0};

  oly::core::parallelFor(pool, 4000, [&](uint32_t, uint32_t thread) {
    if (thread != pool.currentThread()) {
      mismatches.fetch_add(1, std::memory_order_relaxed);
    }

    if (thread >= 4) {
      outOfRange.fetch_add(1, std::memory_order_relaxed);
    }
  });

  CHECK(pool.currentThread() == 0);
  CHECK(mismatches.load() == 0);
  CHECK(outOfRange.load() == 0);
}

TEST_CASE("an index that throws cancels the job, reaches the caller and leaves the pool usable") {
  oly::core::JobPool pool(4);
  constexpr uint32_t Count = 4000;
  std::atomic<bool> thrown{false};
  std::atomic<uint32_t> startedAfter{0};

  CHECK_THROWS_WITH(oly::core::parallelFor(pool, Count,
                                           [&](uint32_t index, uint32_t) {
                                             if (index == 7) {
                                               thrown.store(true);
                                               throw std::runtime_error("block 7");
                                             }

                                             std::this_thread::sleep_for(std::chrono::microseconds(50));

                                             if (thrown.load()) {
                                               startedAfter.fetch_add(1, std::memory_order_relaxed);
                                             }
                                           }),
                    "block 7");

  CHECK(startedAfter.load() < Count / 2);

  std::vector<std::atomic<uint32_t>> calls(1000);

  oly::core::parallelFor(pool, 1000, [&](uint32_t index, uint32_t) { calls[index].fetch_add(1, std::memory_order_relaxed); });

  for (const std::atomic<uint32_t>& count : calls) {
    CHECK(count.load() == 1);
  }
}

TEST_CASE("several indices that throw at once still end the job and leave the pool usable") {
  oly::core::JobPool pool(4);

  CHECK_THROWS(oly::core::parallelFor(pool, 4000, [&](uint32_t, uint32_t) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    throw std::runtime_error("every block");
  }));

  std::atomic<uint32_t> calls{0};

  oly::core::parallelFor(pool, 1000, [&](uint32_t, uint32_t) { calls.fetch_add(1, std::memory_order_relaxed); });

  CHECK(calls.load() == 1000);
}

TEST_CASE("a piece may run a job of its own on the same pool") {
  oly::core::JobPool pool(4);
  std::atomic<uint64_t> sum{0};

  oly::core::parallelFor(pool, 8, [&](uint32_t, uint32_t) {
    oly::core::parallelFor(pool, 8, [&](uint32_t, uint32_t) { sum.fetch_add(1, std::memory_order_relaxed); });
  });

  CHECK(sum.load() == 64);
}

TEST_CASE("a job whose pieces become ready one at a time runs all of them in order") {
  oly::core::JobPool pool(4);
  ChainJob job(50);

  pool.run(job);

  REQUIRE(job.order().size() == 50);

  for (uint32_t index = 0; index < 50; ++index) {
    CHECK(job.order()[index] == index);
  }
}

#ifndef _WIN32
// std::clock is the process's CPU time on POSIX; on Windows it is wall time, which no idle pool could pass.
TEST_CASE("an idle pool sleeps and is destroyed without a hang") {
  {
    oly::core::JobPool pool(4);

    oly::core::parallelFor(pool, 100, [](uint32_t, uint32_t) {});

    const std::clock_t before = std::clock();

    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    const std::clock_t after = std::clock();

    CHECK(after - before < CLOCKS_PER_SEC / 100);
  }

  CHECK(true);
}
#endif

#endif
