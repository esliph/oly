#include "oly/app/detail/simulation_thread.hpp"

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <exception>
#include <stdexcept>
#include <string>
#include <thread>

using oly::app::detail::SimulationThread;

namespace {

  struct Probe {
    SimulationThread* thread;
    std::thread::id workThread{};
    bool insideWork = false;
  };

  void recordThread(void* context) {
    auto* probe = static_cast<Probe*>(context);

    probe->workThread = std::this_thread::get_id();
    probe->insideWork = probe->thread->onThisThread();
  }

  void throwStep(void*) {
    throw std::runtime_error("step");
  }

  void sleepThenSet(void* context) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    static_cast<std::atomic<bool>*>(context)->store(true);
  }

}

TEST_SUITE("app.simulation_thread") {
  TEST_CASE("launched work runs on another thread and wait returns after it") {
    SimulationThread thread;
    Probe probe{&thread, {}, false};

    thread.launch(recordThread, &probe);

    const std::exception_ptr error = thread.wait();

    CHECK(error == nullptr);
    CHECK(probe.workThread != std::this_thread::get_id());
    CHECK(probe.insideWork);
    CHECK_FALSE(thread.running());
    CHECK_FALSE(thread.onThisThread());
  }

  TEST_CASE("wait returns the exception the work threw, once") {
    SimulationThread thread;

    thread.launch(throwStep, nullptr);

    const std::exception_ptr first = thread.wait();
    const std::exception_ptr second = thread.wait();

    REQUIRE(first != nullptr);
    CHECK(second == nullptr);

    std::string message;

    try {
      std::rethrow_exception(first);
    } catch (const std::runtime_error& error) {
      message = error.what();
    }

    CHECK(message == "step");
  }

  TEST_CASE("wait without a launch returns null at once") {
    SimulationThread thread;

    CHECK(thread.wait() == nullptr);
    CHECK_FALSE(thread.running());
  }

  TEST_CASE("two launches in a row reuse one thread") {
    SimulationThread thread;
    Probe first{&thread, {}, false};
    Probe second{&thread, {}, false};

    thread.launch(recordThread, &first);
    thread.wait();
    thread.launch(recordThread, &second);
    thread.wait();

    CHECK(first.workThread == second.workThread);
  }

  TEST_CASE("the destructor waits for work in flight") {
    std::atomic<bool> done{false};

    {
      SimulationThread thread;

      thread.launch(sleepThenSet, &done);
    }

    CHECK(done.load());
  }
}
