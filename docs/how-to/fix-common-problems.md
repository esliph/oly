# Fix common problems

[Docs](../README.md#how-to-guides)

Find the cause when a game runs with no message but does not do what you expect, or does not show a change to its schema. This page assumes a game made by `oly new`. For a message on screen, look it up in [Errors](../reference/errors.md).

## 1. Find the symptom

| Symptom | Check |
|---|---|
| a system never runs | its states: a root machine starts in its first state on the first `frame`, and a sub-machine is active only while its parent is in the state it is bound under ([States](../reference/contract/states.md)); `whilePaused`: such a system runs only in paused steps ([The loop](../reference/contract/loop.md)) |
| a handler never runs | its states (`setHandlerStates`, TypeScript `.inState(...)`), and that its event is emitted in the step ([Events](../reference/contract/events.md)) |
| the game stops after a pause | a `whilePaused` system that calls `resume()`: while paused, the fixed-step phases run only `whilePaused` systems ([The loop](../reference/contract/loop.md)) |
| the state after a pause does not move | the pause survives a state change: resume in an `onExit` hook of the paused state ([States](../reference/contract/states.md)) |
| a spawned entity is missing later in the same phase | a system's structural changes apply at the end of its phase ([Changes and validity](../reference/contract/changes.md)) |
| entities disappear on a state change | they were scoped with `scopeTo` to a machine that changed state or stopped; scope only what the state creates ([States](../reference/contract/states.md)) |
| a task stopped firing | it was scoped to a machine that changed state or stopped, or the game is paused: tasks run only in unpaused steps ([Schedule](../reference/contract/schedule.md)) |
| a handler sees the same entity twice | two emitters reported it: batches have no deduplication, so deduplicate in the handler ([Events](../reference/contract/events.md)) |
| an event emitted in `Extract` arrives late | it is dispatched in the next fixed step ([Events](../reference/contract/events.md)) |
| a key does nothing | the binding: `engine.actions().isBound(button)` in C++, `engine.actions.isBound("KeyX")` in TypeScript; on the web, the page must have focus ([Input](../reference/contract/input.md)) |
| `pressed` is never true in a test | input is captured at the start of a step: deliver the input, then call `frame` ([Input](../reference/contract/input.md)) |
| a web game jumps after the tab was hidden | the loop must call `setHidden`: `runInBrowser` does ([The web host in TypeScript](../reference/typescript/web-host.md)) |
| the right-click menu opens over the canvas | bind `MouseRight` to an action: the web host blocks the menu only then |
| the world shows a stale value or a crash far from its cause | run `checkInvariants` after each step ([Debug the world](debug-the-world.md)) |

## 2. Rebuild after a schema change

After you change `<game>.oly`, build again:

```sh
./oly build
```

It regenerates the C++ and TypeScript schemas, builds the executable or the WASM and, for a web game, compiles the TypeScript. Then run the game or reload the page. A web game that loads a WASM built from another schema stops at start-up with `SchemaMismatchError`, which names the declaration that differs.

## 3. Keep the asserts on

A contract violation in C++ stops on `OLY_ASSERT` only when asserts are compiled in. `oly build`, `oly test` and `oly run` build in `Debug`, which has them; `--release` (desktop games only) builds without them, and a violation there is undefined behaviour, except a registration problem that the first `frame` finds, which throws `std::runtime_error` ([The first frame](../reference/contract/loop.md#the-first-frame)). Reproduce a problem without `--release`.

## 4. Check what the engine does not do

The engine does not draw, play audio or detect collisions. A symptom in one of those is in the game's code: [Known limitations](../reference/limits.md).

## See also

- [Errors](../reference/errors.md): every message, its cause and its fix.
- [Debug the world](debug-the-world.md): check that a `World` is consistent.
- [Drive the loop yourself](drive-the-loop-yourself.md): step the game from a test.
- [The loop](../explanation/the-loop.md) and [States and scope](../explanation/states-and-scope.md): why the rules behind these rows exist.
