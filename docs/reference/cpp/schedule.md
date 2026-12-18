# Schedule in C++

[Reference](../../README.md#reference) · Contract: [Schedule](../contract/schedule.md) · TypeScript: [Schedule in TypeScript](../typescript/schedule.md)

Headers: `oly/app/scheduler.hpp`, `oly/app/task.hpp` and `oly/app/task_context.hpp`. When a task runs, and what cancels and discards it: [Schedule](../contract/schedule.md). A system reaches the `Engine`'s `Scheduler` through the `Tasks` parameter (`after`, `every`, `schedule`) or `Res<Scheduler>`; a context with `context.schedule()`; the code that owns the `Engine` with `engine.schedule()`.

## `after` and `every`

### `Engine::schedule`

```cpp
auto& schedule(this auto& self) noexcept; // Scheduler&, const on a const Engine
```

The `Engine`'s `Scheduler`, usable inside and outside `frame`.

### `Scheduler::after`

```cpp
TaskHandle after(double delaySeconds, TaskFunction function);
template <class P>
TaskHandle after(double delaySeconds, TaskFunction function, const P& payload, TaskDiscardFunction discard = nullptr);
```

Runs `function` once, `delaySeconds` of game time from now, and returns its handle ([`after` and `every` timing](../contract/schedule.md#after-and-every-timing)). The delay must be finite and not negative (`OLY_ASSERT`: `schedule: delay=<delay> negative or not finite`), and `function` not null (`schedule: null function`). The second form copies `payload` into the task ([Payloads](#payloads)).

```cpp
void spawnEnemy(oly::app::TaskContext& context) {
  context.spawn(game::Enemy{}, oly::essentials2d::Position{0.0f, 0.0f});
}

void startRound(oly::app::Tasks tasks) {
  tasks.after(2.0, spawnEnemy);
}

OLY_SYSTEM(startRound);
```

### `Scheduler::every`

```cpp
TaskHandle every(double intervalSeconds, TaskFunction function);
template <class P>
TaskHandle every(double intervalSeconds, TaskFunction function, const P& payload, TaskDiscardFunction discard = nullptr);
```

Runs `function` every `intervalSeconds`, the first run `intervalSeconds` from now. The interval must be positive and finite (`OLY_ASSERT`: `every: interval=<interval> must be positive and finite`).

```cpp
void startWaves(oly::app::Tasks tasks) {
  tasks.every(5.0, spawnWave);
}

OLY_SYSTEM(startWaves);
```

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&startRound>(oly::app::Update{}, "startRound");
engine.schedule().every(5.0, spawnWave);
```

**On the web**, the client schedules from TypeScript: [TypeScript](../typescript/schedule.md).

### `Scheduler::schedule`

```cpp
TaskHandle schedule(double delaySeconds, double intervalSeconds, TaskFunction function, const TaskPayload& payload = {}, TaskDiscardFunction discard = nullptr);
```

What `after` and `every` call. An `intervalSeconds` of 0 schedules an `after`; a positive one schedules an `every` whose first run is `delaySeconds` from now. Stops with `OLY_ASSERT` (`schedule: delay=<delay> negative or not finite`, `schedule: interval=<interval> negative or not finite`, `schedule: null function`). For a first run at another time than the interval, or with a [`TaskPayload`](#taskpayload) built by hand.

```cpp
tasks.schedule(1.0, 5.0, spawnWave);
```

### `TaskFunction`

```cpp
using TaskFunction = void (*)(TaskContext& context);
```

The function a task runs.

### `TaskHandle`

```cpp
struct TaskHandle {
  bool operator==(const TaskHandle&) const = default;
};
```

The handle of one task, a value to copy and compare; its fields are internal. `TaskHandle{}` names no task.

## The task context

A task receives a `TaskContext`: the calls of [`EngineContext` and `DirectContext`](engine-and-systems.md#the-contexts), and the members below. It is valid only during the call ([The task context](../contract/schedule.md#the-task-context)).

### `TaskContext`

```cpp
TaskHandle handle() const noexcept;
bool lastRun() const noexcept;
template <class P>
const P& payload() const;
```

`handle()` is the running task's handle. `lastRun()` is `true` on the run of an `after`: the task does not run again, and no discard comes. `payload<P>()` is the payload the task was scheduled with; another `P` stops with `OLY_ASSERT` (`payload: type "<P>" differs from the scheduled "<scheduled>"`, with `(none)` for a task scheduled without one).

```cpp
void countDown(oly::app::TaskContext& context) {
  game::Countdown& countdown = std::get<1>(context.query<game::Countdown>().single());

  countdown.remaining -= 1;

  if (countdown.remaining == 0) {
    context.schedule().cancel(context.handle());
  }
}
```

## Cancel and check

### `Scheduler::cancel`

```cpp
bool cancel(TaskHandle task);
```

Removes the task and runs its discard. Returns `true` if the task was pending, and `false` for a task that ended or was cancelled, for `TaskHandle{}` and for an `after` during its run ([Cancel and discard](../contract/schedule.md#cancel-and-discard)). A handle with a slot out of range, such as one from another `Engine`, stops with `OLY_ASSERT` (`cancel: slot=<slot> out of range (<n> slots)`), and the same in `isPending` and `scopeTo`.

### `Scheduler::isPending`

```cpp
bool isPending(TaskHandle task) const;
uint32_t pendingCount() const noexcept;
```

`isPending` is `true` while the task may still run, with the same `false` cases as `cancel`. `pendingCount()` is the number of tasks that may still run: every `every` not cancelled and every `after` that has not run.

### `Scheduler::scopeTo`

```cpp
bool scopeTo(TaskHandle task, Machine machine);
```

Ties a pending task to the machine: when the machine changes state or stops, the task is cancelled with its discard ([Scope and clean-up](../contract/states.md#scope-and-clean-up)). Returns `false` if the task is not pending. Stops with `OLY_ASSERT` for a machine the `Engine` did not declare (`scopeTo: machine "<name>" is not declared in this Engine`) or that is not active (`scopeTo: machine "<name>" is not active`).

```cpp
void startRoundWaves(oly::app::Tasks tasks, oly::app::Res<oly::app::Scheduler> scheduler) {
  scheduler->scopeTo(tasks.every(5.0, spawnWave), game::game);
}
```

## Payloads

A payload is a value copied into the task when it is scheduled, returned by `payload<P>()` and passed to the discard.

### `MaxTaskPayloadSize`

```cpp
inline constexpr std::size_t MaxTaskPayloadSize = 32;
inline constexpr std::size_t MaxTaskPayloadAlignment = 8;
```

The largest size and alignment of a payload, in bytes. A payload must also be trivially copyable. A payload that breaks a rule does not compile (`TaskPayload: payload larger than 32 bytes`, `TaskPayload: payload alignment larger than 8`, `TaskPayload: the payload must be trivially copyable`).

```cpp
struct DashTarget {
  oly::ecs::Entity player;
};

void endDash(oly::app::TaskContext& context) {
  const oly::ecs::Entity player = context.payload<DashTarget>().player;

  if (context.isAlive(player)) {
    context.get<game::Dash>(player).active = 0;
  }
}

void startDash(oly::app::Query<game::Dash, oly::ecs::With<game::Player>> players, oly::app::Tasks tasks) {
  auto [player, dash] = players.single();

  dash.active = 1;
  tasks.after(dash.duration, endDash, DashTarget{player});
}

OLY_SYSTEM(startDash);
```

### `TaskPayload`

```cpp
struct TaskPayload {
  template <class P>
  static TaskPayload of(const P& value);
};
```

A payload and its type, for `Scheduler::schedule`. `TaskPayload::of(value)` copies `value`, with the same rules as `after`. `TaskPayload{}` is no payload.

### `TaskDiscardFunction`

```cpp
using TaskDiscardFunction = void (*)(void* payload);
```

Runs once with the task's payload when the task leaves the queue without its last run: cancelled, cleaned with a machine's scope, or discarded when the `Engine` is destroyed ([Cancel and discard](../contract/schedule.md#cancel-and-discard)). It never runs after the run of an `after`: there, release what the payload holds when `context.lastRun()` is `true`.

```cpp
void releaseSlot(void* payload) {
  const SlotPayload* slot = static_cast<const SlotPayload*>(payload);

  slotPool.release(slot->index);
}

context.schedule().after(5.0, useSlot, SlotPayload{index}, releaseSlot);
```
