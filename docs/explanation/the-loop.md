# The loop

[Docs](../README.md#explanation)

A host calls `frame(nowSeconds)` once per display frame. The engine turns the time that passed into a whole number of fixed steps, runs the phases of systems in each step, then runs the frame's phases once. This page explains why gameplay runs on a fixed step, why systems are grouped in phases ordered by constraints, and why a system's structural changes wait for the end of its phase.

The exact order of a frame, the limits and the defaults are in [The loop](../reference/contract/loop.md).

## Why a fixed step

Gameplay code multiplies by `fixedDeltaTime`, and that number is the same in every step: `1 / fixedHz`, 60 Hz by default. A game therefore behaves the same at 60 Hz, at 144 Hz and on a laptop that drops frames. Each `frame` runs as many steps as the elapsed time allows and carries the remainder to the next call.

A fixed step makes a run reproducible. The same input and the same number of steps give the same `World`, which is what a headless test relies on when it feeds `frame` a fake clock, what a replay needs, and what a save and restore must preserve. For the same reason, `time` is not a running sum of floating-point deltas: it is the count of completed unpaused steps times `fixedDeltaTime`, so it never drifts.

The engine caps the steps of one frame (`maxStepsPerFrame`) and discards the time beyond the cap. Without a cap, a slow frame makes the next one run more steps, which makes it slower still, until the game freezes. Discarding the excess makes the game run slower than real time for a moment instead.

Drawing does not need a fixed step, so the frame's phases (`Render`) run once per `frame`, after the steps. A step and a display frame rarely line up; `interpolation` says how far the clock is between the last step and the next, so a renderer can blend the previous and current positions for smooth motion at any refresh rate.

## The parts of a step

A fixed step runs the same parts in the same order every time: input capture, the scheduled tasks that are due, the asset apply point, the fixed-step phases, event dispatch, then the pending state change. The order gives each part a stable view of the others:

- Input is captured once, at the start, so every system of the step reads the same actions ([Input](input.md)).
- The asset apply point runs after the due tasks and before the first phase, paused steps included. It is the one place where finished loads enter the `World`'s asset stores and where assets with no lease are freed, so every system of the step sees the same assets, and a load requested in one step is ready, in deterministic mode, for the systems of the next ([Assets](assets.md)). The leases systems stage are applied at the flush of their phase, with the structural changes.
- Phases run systems, which read the `World` through queries and record structural changes for later.
- Events are dispatched after every phase, outside any iteration, so a handler can change the `World` directly and react to everything the step's systems reported ([Events](events.md)).
- The state change runs last, so a request made anywhere in the step is applied once, after the step's work ([States and scope](states-and-scope.md)).

Pause freezes the clock and the schedule and skips the gameplay systems, but capture, dispatch and state changes keep running. A paused game still reads input, so a system marked to run while paused can read the pause key and resume. A hidden game is different: no step runs at all, every held button is released, and the hidden time is discarded so the game does not jump forward when it returns.

## Phases

A **phase** is a group of systems that ends with one flush of their deferred changes. The engine declares `UpdateBefore`, `Update` and `UpdateAfter` in the fixed step, `Render` in the frame, and `RebuildDerived` in the rebuild schedule; plugins add their own, such as `Physics` from `physics2d` and `Propagation` from `essentials2d`.

Phases and the systems inside them are ordered by constraints (`before` and `after`) and, where no constraint applies, by the system's name. Registration and install order are never used. The reason is plugins: they install before the game registers its systems, in an order the game does not choose, so an order that depended on registration would change whenever a plugin was added. A plugin that must see what the game's `Update` systems did declares a phase after `Update`; it does not ask for a place at the end of `Update`.

Each flush changes what the next phase sees, so the phases of a schedule must form one total order. Two phases with no order between them, a cycle, or two systems in a phase that touch the same data with no order between them are refused when registration closes, at the first `frame`, with every problem listed. Refusing early is cheaper than a result that depends on which plugin installed first ([Parallel systems](parallel-systems.md)).

The rebuild schedule runs once, on the first `frame`, before the root state machines start. It builds derived state, such as a spatial index or a cache, from the true state in the `World`. A new game and a restored one both start with a first `frame`, so they build that state with the same systems, and there is no second code path to keep equal ([Save and reflection](save-and-reflection.md)).

## Why changes are deferred

A system may be in the middle of a query when it decides to destroy an entity or add a component. A structural change moves rows ([The ECS model](ecs-model.md)), so applying it at once would move the rows under the loop that is visiting them. Systems therefore record structural changes through `Commands`, and the engine applies them when the phase ends.

```cpp
void removeDeadEnemies(oly::app::Query<const game::Health, oly::ecs::With<game::Enemy>> enemies, oly::app::Commands commands) {
  enemies.each([&](oly::ecs::Entity entity, const game::Health& health) {
    if (health.value <= 0) {
      commands.destroy(entity);
    }
  });
}
```

Deferring also makes a phase cheaper and safer. The buffer merges the commands of each entity, so one entity makes one move however many changes it received. And while a phase runs, the `World` does not change shape, which is what lets several systems of the phase read it at the same time on different threads.

The cost is that a change is not visible at once. A later system of the same phase still sees the destroyed enemy; a system of the next phase does not. A game uses that boundary on purpose: destroy the bullets that left the screen in `Update`, and a collision system in `UpdateAfter` never meets them. Code that runs outside the phases (event handlers, scheduled tasks and state hooks) runs outside any iteration, and changes the `World` directly.

## When something throws

An exception thrown by a system leaves `frame` and reaches the code that called it. The engine does not catch it, so a game sees its own error. The next `frame` notices the interrupted step and recovers: it drops the step's pending changes, events and state requests and restarts its clock. What earlier phases already applied stays. This matters most on the web, where an exception in a TypeScript system unwinds the WASM stack without running C++ destructors.

## See also

- [The loop](../reference/contract/loop.md), [Changes and validity](../reference/contract/changes.md)
- [Engine, loop and systems in C++](../reference/cpp/engine-and-systems.md)
- [Game clock](game-clock.md): tasks on the same clock
- [`app`: the `Engine`](architecture/app.md): how the loop is implemented
