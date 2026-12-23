# `app`: the `Engine`

[Docs](../../README.md#explanation) · [Oly architecture](README.md)

Code in `engine/runtime/app/`. Specs: `docs/superpowers/specs/2026-11-09-game-engine-design.md` (loop, events, schedule, states), `2026-11-26-phase1-declared-access-design.md` (systems, phases, order), `2026-11-27-phase2-reflection-plugins-design.md` (machines, save and restore) and `2026-12-03-phase3-jobs-determinism-design.md` (dispatch on threads). The order of a frame and every rule a game relies on are in [`reference/contract/`](../../reference/contract/loop.md); this page says how they are built.

`oly::app::Engine` holds the fixed-step clock, the phases and their systems, the pause, the hidden flag, the event queues, the `Scheduler`, the machines, an `ActionMap` ([input.md](input.md)), the phase's `CommandBuffer`, one command buffer and one event staging per system, the `core::JobPool` ([Jobs](jobs.md)), the reflection table and the installed plugins ([plugins.md](plugins.md)). It does **not** own the `World`: it receives `World&` in its constructor, so the ECS stays below and independent of the engine. `EngineConfig` sets the step rate, the step cap, the event round cap and the thread count ([Engine, loop and systems in C++](../../reference/cpp/engine-and-systems.md)).

## The loop

`frame(nowSeconds)` in `engine.cpp`:

```
frame(now):
  if inFrame_ is still set → recoverFromInterruptedFrame()
  first call only:
    closeRegistration()        build the schedule, resolve every parameter, cut the segments
    runRebuild()               the Rebuild phases, in order, each with its flush
    startRootMachines()
  hidden → return
  first call after start, hidden or recovery → record the time, no step
  otherwise advanceClock(now):
    accumulator += now − previous
    while a step fits (within StepTolerance) and steps < maxStepsPerFrame:
      runFixedStep()
    drop what is left beyond a step
  interpolation = accumulator / step
  runExtraction()              the Extraction phases, in order, each with its flush; then front_ = 1 − front_
  the Frame phases (the render phases), in order, no flush

runFixedStep():
  pausedThisStep_ = the pause request at the start of the step
  captureActions()
  runDueSchedule()             only when not paused
  the FixedStep phases, in order, each with its flush
  dispatchEvents()             rounds, up to maxEventRounds
  applyStateTransition()       parent machines first
  ++steps_                     only when not paused, after dispatch, so handlers see the step's time()
  world.collectArchetypes(K)   always, paused or not; K = archetypeIdleCollections
```

- With `EngineConfig::pipelined`, `frame` runs `joinSimulation()` first (the steps of the previous frame; an exception they threw is rethrown here), then the queued host input, the extraction and the swap, `planSteps(now)` (the same accumulator arithmetic as `advanceClock`, without running the steps), and launches `runLaunchedSteps()` on the `SimulationThread` before the render phases. The frame thread owns `accumulator_`, `lastTime_`, the snapshots and the render copies; the simulation thread owns the `World` and everything a step touches. `Engine` calls that reach those first call `waitForSimulation()`, and `onThisThread()` keeps a call from inside a step from waiting for itself. The timings are copied at the two hand-over points.
- A snapshot is two instances behind one index, `front_`. An extraction system fills the instance `1 − front_`, and the swap after the extraction phases makes it the front. An extraction system keeps one last-run tick per instance (`lastRunTickByBuffer`), because the instance it fills was last filled two extractions ago.
- `time()` is `steps_ × fixedDeltaTime`: no accumulated floating-point sum. `StepTolerance` (1e-9 of a step) keeps the accumulator's rounding from losing or duplicating a step.
- The rebuild phases run in the first `frame` call whether or not the `Engine` is hidden, after registration closes and before the root machines start. A new game and a restored one reach them the same way.
- The pause is a resource (`PauseRequest`) a system writes; `runFixedStep` reads it once at the start, so a pause requested during a step applies from the next one. `setHidden(true)` releases every action; `setHidden` in either direction restarts the clock, so the hidden time is discarded.

## Systems

A system is a free function whose parameters declare its access. A compile-time adapter (`detail/system_adapter.hpp`) turns the function pointer into a `SystemDescriptor`: the declared `Access` (component and resource reads and writes, `exclusive`, `allocates`), a resolve step per parameter, and one trampoline of a fixed signature. `app` therefore knows nothing about TypeScript: `capi` registers a script system through a descriptor of its own, which is exclusive ([capi.md](capi.md)).

Registration is `addSystem<&f>(phase, name)` or, by name, the `OLY_SYSTEM(name);` macro after the function, which the C API and the TS client add with `addNativeSystem`. Systems in C++ and in TS mix in one phase.

Parameters resolve once, when registration closes, into the system's slots: the cached `Query`, the resource pointer, the `Lookup` table. A `Res<T>` resolves first against the `Engine`'s controls (`StateRequest<M>` per machine, `PauseRequest`, `input::ActionMap`, `Scheduler`), then against the `World`'s resources, so two `Engine`s on one `World` each have their own controls. A missing resource or an undeclared event becomes an error string at that point.

Handlers, tasks and hooks are not systems. They take a context (`HandlerContext`, `TaskContext`, `StateContext`, all derived from `DirectContext`, itself from `EngineContext`), run outside any phase in registration order, and change the `World` directly.

## The schedule graph

Phases and sets are marker types with a dense key (`scheduleKey<T>()`), in one key space. `before<Q>()` and `after<Q>()` on a phase, a set, a function or a system name record constraints.

Registration closes on the first `frame` call. `detail::buildSchedule` (`detail/schedule_graph.hpp`) is a pure pass over the registered phases, sets and systems: it orders the phases of each schedule (`FixedStep`, `Frame`, `Rebuild`), expands sets into the systems they hold in each phase, orders each phase topologically with ties broken by the system's name, and compares the access of every pair with no path between them. A pair that conflicts and whose state masks never coincide (`detail::neverCoincide`, `detail/state_condition.hpp`) is not an error. It returns a `SchedulePlan` (the dispatch order, per slot its predecessors in the graph, and the pairs that only their states let through) and the list of errors as strings: a cycle, two phases with no order, a constraint naming nothing, a conflict. The `Engine` raises them with one `OLY_ASSERT`, so every problem shows in one run. With asserts off it throws them, because running on would reach a null resource slot or an event queue that does not exist. It keeps the text and leaves `registrationClosed_` false, so every later `frame` throws again from the branch that closes registration, and a warm frame pays no test for it.

The pairs that only their states let through are kept. `setSystemStates` and `setSystemStateMask` set a flag, and `frame` checks the kept pairs again before any system runs when it is set, so a warm frame tests one flag. The flag clears only when no pair overlaps, and this failure is not kept as a registration error: a game that corrects the restriction goes on.

The order never reads registration or install order. The name, not the function, breaks ties, so GCC and Clang, which spell function names differently, give the same order.

## Dispatch of a phase

`runSystems(phase)` walks the phase's segments, cut when registration closes: each system that `runsAlone` (it declares `allocates` through `Commands` or `Tasks`, or is `exclusive`) is a segment of its own, and the systems between two of them form one segment. A segment of several systems runs as one fork–join job on the pool; a lone system runs on the calling thread. After the last segment, `appendPhaseOutput` appends each system's command buffer and event staging to the phase's in dispatch order, and the phase flushes once. The frame schedule never uses the pool. The details, and why the result does not depend on the thread count, are in [Jobs](jobs.md).

With timing on (`setTimingEnabled(true)`), each system run records its thread, start and end, and the blocks of its parallel queries; each phase records its flush time. The `Engine` also copies the records of each fixed step into a `FrameRecord`; it keeps three of them and rotates their indices, so a finished frame is readable for the whole next frame without a copy of the frame, also while the simulation thread fills another one.

## Events

- `declareEvent<T>(name)` gives the `EventTypeId` in declaration order, which is the dispatch order; `declareSchema` declares the schema's events in schema order. `T` is trivially copyable.
- Each type has two byte queues in `detail::EventQueues`: `pending` (receives `emit`) and `dispatching` (the round's batch). A round swaps the queues of every type with pending events and calls each handler of the type once with the whole batch, type by type. What handlers emit lands in `pending` for the next round.
- A system emits into its own `detail::EventStaging`, appended to the queues in dispatch order after the phase; a block of a parallel query has its own staging too.
- Past `maxEventRounds`, `OLY_ASSERT` names the pending types; without asserts the queues are cleared and the step continues.

## Schedule

- `Scheduler::after`, `every`, `cancel`, `isPending` and `scopeTo`, on the game clock. The queue (`detail::TaskQueue`) is a min-heap by (due time, sequence) over slots with a generation and lazy cancellation. It does not know the `Engine`.
- A task is rescheduled (`every`) or removed (`after`) before its function runs, so an exception leaves the queue consistent and an `every` can cancel itself. A task created while due tasks run waits for the next step.
- The payload is copied (trivially copyable, up to 32 B, alignment up to 8), and `payload<P>()` checks the type. The discard runs exactly once when a task leaves the queue without its last run; it never runs after the last firing of an `after`, because a JS exception would unwind the WASM past it and leave the TS closure stuck.

## Machines and scope

- One entry per `MachineId`: declared flag, current and requested index, the parent binding, hooks, and the children per state. Once registration closes, the machines are kept in tree order. A machine has at most 32 states, so a restriction on it is a `StateMask` (`uint32_t`). A machine is `NoStateIndex` until it starts.
- `applyStateTransition` applies the step's requests parent first and discards a request to a machine that stops in the same step. A change runs the `onExit` hooks (children stop first, deepest first), the scope clean-up, the new state, the `onEnter` hooks, then starts the children. When at least one machine changed, one more dispatch runs, and its rounds count toward the step's limit.
- **Scope**: each machine has a scope tag, generated with the machine in the schema. `scopeTo` adds the tag to an entity (deferred in `Commands`, direct in a `DirectContext`) or stores the `MachineId` in a task's slot. When the machine changes state or stops, right after its `onExit` hooks, the `Engine` destroys the entities with its tag through a `QueryById` created once per machine, and cancels the tasks scoped to it, again for the ones a discard schedules.
- Accepted cost of tag-based scope: twin archetypes when a game scopes some entities of a combination and not others.

## Save and restore

- `save()` (`save.cpp`) writes the format of `detail/save_format.hpp`: a header, the description of every saved type from the reflection table, the entity allocator, the `app::Clock`, each active machine's state as a pair of stable ids, the `.oly` resources, the C++ resources given to `saveResource` with the bytes their `write` made, then the archetypes of `World::image()` with one block per column. A type with padding is copied field by field into zeroed memory. `save` asserts between frames, with no pending event, task or state request.
- `restore(bytes)` (`restore.cpp`) needs an `Engine` before its first `frame` and a `World` that never held an entity. It runs in named steps, each returning a refusal or nothing: read the save (`SaveReader`), plan each type against this build's reflection (equal layout, field by field by name, or refused), map the saved machines, prepare the resources, build the merged image, run the `read` of each C++ resource, then write: `World::restore`, the resources, the clock and the machines. Every refusal comes before the first write, and the `LoadReport` lists what was dropped, zeroed or started.
- No observer and no hook runs; restore releases every action. Derived state is rebuilt by the rebuild phases on the first `frame`.
- `setUpGame` declares the reflection table (`declareReflection`); save and restore assert without it.

## Plugins and `setUpGame`

The `Engine` owns the plugin instances ([plugins.md](plugins.md)):

- `installPlugin<P>()` constructs `P`, keeps it and runs its `install` once, and `installPlugin<P>(config)` does the same for a plugin with a `Config`; `plugin<P>()` returns it. Both assert with the type name: installing twice or after the first `frame` call, or reading a plugin that is not installed.
- `~Engine()` first discards the pending tasks, so a discard that reaches a plugin through its payload runs while the plugin lives, then destroys the plugins in reverse install order, while the `World` and the registrations still exist. A plugin's destructor removes the observers it registered, because the `World` outlives the `Engine`.

`oly::app::setUpGame(Engine&, PluginConfigs)` (`oly/app/game.hpp`) is the game's entry point, called once per `Engine` before the first `frame`: by `olyEngineCreate` ([capi.md](capi.md)) and, on native, by `runGame`. The build generates it in `game_setup.generated.cpp`: it calls `declareSchema` (generated by `oly-schema`), then installs the game's plugins in dependency order, each through `installPluginFrom`, which hands a plugin with a `Config` the one the game set in its `PluginConfigs`. It ends by checking that no config is left over. `olyEngineCreate` passes no configs.

## Recovery from an exception

An exception from a system, a handler or a task leaves `frame` with `inFrame_` still set; on the web, a JS exception in a TS system unwinds the WASM without running destructors. The next `frame` calls `recoverFromInterruptedFrame`: it empties the phase's and every system's command buffer and event staging and each system's parallel scratch, clears the event queues and the state requests, returns to the heap the tasks of an interrupted run (`recoverFromInterruptedRun`), unlocks the action declarations and restarts the clock. What earlier phases applied stays, and scheduled tasks survive.
