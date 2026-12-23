#pragma once

#include <cstdint>

#include "oly/app/detail/task_queue.hpp"
#include "oly/app/task.hpp"

namespace oly::app {

  class Engine;

  // Due time = Engine::time() + delay: inside a step, time() is the start of the step; outside frame (and in the render phase), the start
  // of the next one. Due tasks run in stage 2 of unpaused steps, by due time and then creation; one created during stage 2 waits for the next step.
  class Scheduler {
   private:
    friend class Engine;

    Engine& engine_;
    detail::TaskQueue queue_;

   public:
    explicit Scheduler(Engine& engine) noexcept
      : engine_(engine) {}
    Scheduler(const Scheduler&) = delete;
    Scheduler& operator=(const Scheduler&) = delete;

    // intervalSeconds 0 schedules an after; greater than 0, an every with the first firing at time() + delaySeconds. The discard, if any, runs once
    // with the payload when the task leaves the queue without its last run (cancel, Engine destruction); never after the last firing of an after.
    TaskHandle schedule(double delaySeconds, double intervalSeconds, TaskFunction function, const TaskPayload& payload = {}, TaskDiscardFunction discard = nullptr);

    TaskHandle after(double delaySeconds, TaskFunction function) {
      return schedule(delaySeconds, 0.0, function);
    }
    template <class P>
    TaskHandle after(double delaySeconds, TaskFunction function, const P& payload, TaskDiscardFunction discard = nullptr) {
      return schedule(delaySeconds, 0.0, function, TaskPayload::of(payload), discard);
    }

    // The next due time does not drift and each task fires at most once per step.
    TaskHandle every(double intervalSeconds, TaskFunction function) {
      requirePositiveInterval(intervalSeconds);
      return schedule(intervalSeconds, intervalSeconds, function);
    }
    template <class P>
    TaskHandle every(double intervalSeconds, TaskFunction function, const P& payload, TaskDiscardFunction discard = nullptr) {
      requirePositiveInterval(intervalSeconds);
      return schedule(intervalSeconds, intervalSeconds, function, TaskPayload::of(payload), discard);
    }

    // false for a task already finished or cancelled and for TaskHandle{} (no task); an after that cancels itself
    // has already left the queue.
    bool cancel(TaskHandle task) {
      return queue_.cancel(task);
    }
    bool isPending(TaskHandle task) const {
      return queue_.isPending(task);
    }
    // When the machine changes state or stops, the task is cancelled with discard. False if the task is not pending.
    bool scopeTo(TaskHandle task, Machine machine);
    uint32_t pendingCount() const noexcept {
      return queue_.pendingCount();
    }

   private:
    static void requirePositiveInterval(double intervalSeconds);
  };

}
