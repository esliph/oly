#pragma once

#include <atomic>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <thread>

namespace oly::app::detail {
  // One engine-owned thread that runs the work of the fixed steps while the frame thread renders. The work is a plain
  // function and a context, so a launch never allocates.
  class SimulationThread {
   private:
    std::thread thread_;
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    void (*work_)(void* context) = nullptr;
    void* context_ = nullptr;
    std::exception_ptr error_;
    std::atomic<std::thread::id> workerId_{};
    bool pending_ = false;
    bool busy_ = false;
    bool started_ = false;
    bool stopping_ = false;

   public:
    SimulationThread() = default;
    SimulationThread(const SimulationThread&) = delete;
    SimulationThread& operator=(const SimulationThread&) = delete;
    // Waits for the launched work, then stops and joins; a pending exception is dropped.
    ~SimulationThread();

    // Starts the thread on the first call. A launch while one runs is an OLY_ASSERT.
    void launch(void (*work)(void* context), void* context);
    // Returns once the launched work is done, with the exception it threw (null when none); never throws. Called from
    // inside the work it returns null at once, because waiting for itself would never end.
    std::exception_ptr wait() noexcept;
    // The launched work calls it once it has begun; waitUntilStarted returns then, or when the work ends without calling it.
    // The frame thread waits so that what it does next, its render, cannot come before the steps it launched.
    void signalStarted() noexcept;
    void waitUntilStarted() noexcept;
    bool running() const noexcept;
    bool onThisThread() const noexcept;

   private:
    void loop();
  };
}
