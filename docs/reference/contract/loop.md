# The loop

[Reference](../../README.md#reference) · Why: [The loop](../../explanation/the-loop.md)

What one call of `frame(nowSeconds)` runs, in which order, and what pause, hiding and an exception change. The calls: [Engine and systems in C++](../cpp/engine-and-systems.md), [Engine and systems in TypeScript](../typescript/engine-and-systems.md).

## The order of a frame

A host calls `frame` once per display frame, with the time in seconds. One call runs, in this order:

| Order | What runs | When |
|---|---|---|
| 1 | recovery from an exception ([A system that throws](#a-system-that-throws)) | the previous `frame` ended with an exception |
| 2 | [the first frame](#the-first-frame): registration closes, the rebuild phases run, the root machines start | the first call only |
| 3 | the pairs of systems that only their states keep apart are checked again; a pair that may run in one state fails the call before any system ([Restrictions](states.md#systems-and-handlers-restricted-to-states)) | after a restriction of a system changed |
| 4 | nothing more | while the `Engine` is hidden |
| 5 | the time is recorded and no step runs | the first call, and the first call after showing, after a recovery or after a restore |
| 6 | [fixed steps](#the-fixed-step), as many as the elapsed time holds, at most `maxStepsPerFrame` | every other call |
| 7 | the extraction phases (`ExtractBefore`, `Extract` and those a plugin adds), once, in phase order, each ending with its flush; then the snapshots swap | every call that did not stop at 3 or 4, even with no step |
| 8 | the render phases (`Render` and the other `Frame` phases), once, in phase order. When a `GpuDevice` resolved, `beginFrame()` runs before the first of them and `present()` after the last; `present()` also hands the image to the [frame receiver](../cpp/engine-and-systems.md#framereceiver), if one is set. A `beginFrame` that returns `false` skips the phases and the `present`, not rows 6 and 7 | the same calls as 7 |

`nowSeconds` never goes backwards: a time below the previous one is a contract error.

## The first frame

The first `frame` call, before anything else:

1. Registration closes. The order of every schedule is built and checked; every problem found is reported at once, as one contract error with one line per problem ([Errors](../errors.md)). The checks: the order of the phases and of the systems ([Phases and their order](#phases-and-their-order)), the access conflicts ([Parallel systems](parallel.md#conflicts)), a resource a system reads or writes that is not inserted, an event a system emits that is not declared, a `whilePaused` system outside a fixed-step phase, and the bindings of the sub-machines ([States](states.md#sub-machines)).
2. The phases of the `Rebuild` schedule run, in phase order, each ending with its flush.
3. The root machines start in their first state, with their `onEnter` hooks ([States](states.md#when-a-change-applies)). A machine that a restore set keeps its state.

Then the call goes on with row 3 of [the order of a frame](#the-order-of-a-frame) and records the time, so the first call runs no step, and still extracts and renders. Steps 1 to 3 run even while the `Engine` is hidden.

A problem that the checks of step 1 find fails the first `frame` in every build, before a system, a hook or a step runs. With asserts on it stops on `OLY_ASSERT`. With asserts off, `frame` throws `std::runtime_error` with the same text, one line per problem. Registration is not tried again: every later `frame` throws the same text, also after the cause is fixed. The `Engine` can still be destroyed. A web build differs ([`olyEngineFrame`](../c-api.md#olyengineframe)).

The choice of a provider is a separate check. A role with several providers and no choice, or with a choice nobody provided, stops on `OLY_ASSERT` when it resolves; with asserts off it resolves to null, and `frame` reports it only as a missing resource, when a system takes the resource of the role ([Services](../cpp/engine-and-systems.md#services)).

## The fixed step

| Stage | What runs | In a paused step |
|---|---|---|
| 1 | input capture ([Input](input.md#when-input-is-captured)) | runs |
| 2 | the due scheduled tasks ([Schedule](schedule.md)) | skipped |
| 3 | the fixed-step phases, in phase order, each ending with one flush of its deferred changes | only the `whilePaused` systems run |
| 4 | event dispatch, in rounds ([Events](events.md#rounds)) | runs |
| 5 | the pending state requests apply; when a machine changed, event dispatch again ([States](states.md#when-a-change-applies)) | runs |
| end | the clock advances one step | the clock does not advance |
| end | the `World` collects its archetypes once ([World](../cpp/world-and-entities.md#worldcollectarchetypes)): one that stayed empty for `archetypeIdleCollections` collections is removed (0 never removes) | runs |

A step is paused when the pause is requested at its start ([Pause](#pause)).

## Steps per frame

- One step is `1 / fixedHz` seconds of game time.
- `frame` adds the time since the previous call to an accumulator and runs one step per whole step it holds, at most `maxStepsPerFrame` steps per call.
- When the limit stops the steps, the whole steps left are discarded and only the fraction of a step stays.
- A call whose time holds no whole step runs no step and still runs the extraction and the render phases.
- A paused step counts against `maxStepsPerFrame`.

## Phases and their order

A phase is a group of systems that runs together and ends with one flush of their deferred changes ([Changes and validity](changes.md#direct-and-deferred-changes)). Its schedule says when it runs.

| Phase | Schedule | Runs |
|---|---|---|
| `RebuildDerived` | `Rebuild` | once, in the first frame, before the root machines start |
| `UpdateBefore` | `FixedStep` | in stage 3 of each step, first |
| `Update` | `FixedStep` | after `UpdateBefore` |
| `UpdateAfter` | `FixedStep` | after `Update` |
| `ExtractBefore` | `Extraction` | once per frame, after the steps |
| `Extract` | `Extraction` | once per frame, after `ExtractBefore` and before the render phases |
| `Render` | `Frame` | once per frame, after the extraction |

- **Extraction phases** fill the snapshots, and the **render phases** (the phases of the `Frame` schedule) read them ([Snapshots](../cpp/engine-and-systems.md#snapshots)). Both run on the calling thread, once per frame, in this order: the extraction phases, the swap of the snapshots, the render phases. A constraint between an extraction phase and a render phase is an error, because the extraction always runs first.
- **Phases** of one schedule run in the order of their constraints. Every two phases of one schedule need a path of constraints between them; two that have none, a cycle, and a constraint between phases of two schedules are first-frame errors. A phase a plugin adds takes its place from its constraints (`after<Update>().before<UpdateAfter>()`).
- **Systems** of one phase run in the order of their constraints. Two systems that no path of constraints orders run in the order of their names (byte order). Registration order and plugin install order never change the order.
- A constraint names a phase, a set (each member, in every phase it is in), a function (each registration of it) or one system (by name or `SystemId`). A set or a function never orders a system against itself; a system ordered against its own name is a cycle.
- A constraint between two systems of different phases adds no order inside a phase, and it must agree with the order of the phases: otherwise it is a first-frame error. A constraint whose target names no system (a set with no member, a function never registered, a name that is not registered) is a first-frame error.
- Systems, phases, sets and constraints register before the first `frame` call; one after it is a contract error. Handlers, state hooks and event types register outside `frame`, before or after the first call; inside `frame` it is a contract error. Handlers and state hooks run in registration order ([Events](events.md#handler-order), [States](states.md#the-order-of-a-change)).
- Systems of one phase may run side by side on several threads, with the same result as one thread ([Parallel systems](parallel.md)).

## Which systems run

| Schedule | Pause | States |
|---|---|---|
| `FixedStep` | a `whilePaused` system runs only in paused steps, every other system only in unpaused steps | a restricted system runs only in its states ([States](states.md#systems-and-handlers-restricted-to-states)) |
| `Frame` | runs paused or not; `whilePaused` is a contract error | the same |
| `Rebuild` | runs once; `whilePaused` is a contract error | the same; in a new game no machine is active yet |

## Time and interpolation

- `time` is the number of unpaused steps run so far times the step length. It counts steps, not a sum of durations.
- Inside a step (its tasks, systems, handlers and hooks), `time` is the start of the step. Outside `frame` and in the frame phases, it is the start of the next step.
- `interpolation` is the fraction of a step the accumulator holds after the steps of a frame, from 0 up to, not including, 1. It is set before the frame phases run.
- `StepInfo` holds the values at the start of the phase that runs the system: `time`, `fixedDeltaTime`, `interpolation`, `paused` and the state of each machine. They do not change while the phase runs.

## Pause

- `pause` and `resume` set the pause request; `paused` reads it. A step reads the request at its start, so a request made during a step takes effect from the next step.
- `StepInfo::paused` is the request read at the start of the phase: a system in `Update` sees a pause that `UpdateBefore` requested in the same step, while that step still runs unpaused.
- In a paused step the clock stops, the scheduled tasks wait, and only the `whilePaused` systems of the fixed-step phases run. Input capture, event dispatch, state changes and the frame phases go on.
- Hiding the `Engine` does not change the pause.

## Hidden

- While hidden, `frame` runs nothing, except the first-frame work of a first call and the check of row 3 of [the order of a frame](#the-order-of-a-frame).
- `setHidden(true)` releases every held button ([Input](input.md#when-a-button-action-is-true)).
- After `setHidden(false)`, the next `frame` only records the time: the time spent hidden is discarded and the game goes on from the step where it stopped.

## The pipelined mode

With `EngineConfig::pipelined` the order of a frame changes: frame k joins the steps that frame k − 1 launched, replays the host input, runs the extraction phases and the swap, launches the steps its time holds on the simulation thread, and runs the render phases while they run, on the extracted state. The screen shows the state after the steps of frame k − 1: one frame of latency, and a render phase sees `StepInfo::launchedSteps`, the number of steps launched. The first call still records the time and extracts the first `World`; it launches no step.

- The steps, the host input and the interpolation they read are the same as with the mode off, so a replay gives the same `World` and the same hash in both modes, as long as no extraction system writes what the steps read: the first steps follow two extractions instead of one.
- `interpolation` between frames and in the render phases of frame k is the one frame k − 1 left when it launched its steps, the fraction of the state the render draws.
- A frame that launches steps runs its render phases once the simulation thread has begun them, so the render overlaps the steps however short it is.
- An exception in the steps reaches the next `frame` call, which rethrows it before it runs anything; the call after that recovers ([A system that throws](#a-system-that-throws)).
- After `frame` returns, the simulation thread owns the `World` until `Engine::waitForSimulation()` ([The pipelined mode](../cpp/engine-and-systems.md#the-pipelined-mode)).

## A system that throws

- An exception from a system, a handler, a task, a state hook or an observer leaves `frame` and reaches its caller. Every change applied before it stays.
- The next `frame` call first discards the pending deferred changes, the pending events and the pending state requests, including those made after the exception, then records the time and runs no step.
- Scheduled tasks stay, including the tasks created in the interrupted stage 2.
- With several threads, a system that throws starts no system after it; the systems already running finish ([Parallel systems](parallel.md#exceptions)).
