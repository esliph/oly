#include "oly/app/detail/simulation_thread.hpp"

#include <utility>

#include "oly/core/assert.hpp"

namespace oly::app::detail {

  SimulationThread::~SimulationThread() {
    wait();

    if (thread_.joinable()) {
      {
        std::lock_guard<std::mutex> lock(mutex_);

        stopping_ = true;
      }

      changed_.notify_all();
      thread_.join();
    }
  }

  void SimulationThread::launch(void (*work)(void* context), void* context) {
    {
      std::lock_guard<std::mutex> lock(mutex_);

      OLY_ASSERT(!busy_, "SimulationThread::launch: the previous work is still running");

      work_ = work;
      context_ = context;
      pending_ = true;
      busy_ = true;
      started_ = false;
    }

    if (!thread_.joinable()) {
      thread_ = std::thread([this] { loop(); });
    }

    changed_.notify_all();
  }

  std::exception_ptr SimulationThread::wait() noexcept {
    if (onThisThread()) {
      return nullptr;
    }

    std::unique_lock<std::mutex> lock(mutex_);

    changed_.wait(lock, [this] { return !busy_; });

    return std::exchange(error_, nullptr);
  }

  void SimulationThread::signalStarted() noexcept {
    {
      std::lock_guard<std::mutex> lock(mutex_);

      started_ = true;
    }

    changed_.notify_all();
  }

  void SimulationThread::waitUntilStarted() noexcept {
    std::unique_lock<std::mutex> lock(mutex_);

    changed_.wait(lock, [this] { return started_ || !busy_; });
  }

  bool SimulationThread::running() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return busy_;
  }

  bool SimulationThread::onThisThread() const noexcept {
    return workerId_.load() == std::this_thread::get_id();
  }

  void SimulationThread::loop() {
    workerId_.store(std::this_thread::get_id());

    std::unique_lock<std::mutex> lock(mutex_);

    while (true) {
      changed_.wait(lock, [this] { return pending_ || stopping_; });

      if (!pending_) {
        return;
      }

      pending_ = false;

      void (*work)(void*) = work_;
      void* context = context_;

      lock.unlock();

      std::exception_ptr error;

      try {
        work(context);
      } catch (...) {
        error = std::current_exception();
      }

      lock.lock();
      error_ = error;
      busy_ = false;
      changed_.notify_all();
    }
  }

}
