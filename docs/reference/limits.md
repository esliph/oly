# Known limitations, not yet and out of scope

- **Not yet**, with the phase of the [roadmap](../superpowers/specs/2026-11-24-aaa-roadmap-design.md): physics (`physics2d` declares the `Physics` phase and integrates `Body` velocity into `Position`; collision and separation are not done yet, which the roadmap's rule 7 re-measures first), assets (phase 5), render (`render2d`, phase 6). Render and collision belong to the game until their phase.
- **Not planned yet**: audio, UI and gamepad. No phase of the roadmap plans them.
- **Out of scope**: networking, a 3D render and an editor beyond the in-game inspector.
- **No shared library for foreign clients yet.** The C API headers are valid C and a C test drives an engine through them (`capi.foreign_client`), but nothing builds a `.so` or `.dll` that another language could load.
- **Windows is checked under Wine and by hand only.** The whole test suite runs under Wine (`./spur windows-test`), but no real Windows machine runs it, and the `.exe` is opened by hand only.
- **The Linux window is checked by hand only.** The tests use SDL's dummy video driver; the X11 and Wayland backends are checked to be compiled in, not to open a window.
- **A phase a plugin declares is not reachable from the C API or TS.** They register in the four built-in phases by number.
- **Event handlers, state hooks, scheduled tasks and observers keep registration order.** Only systems are ordered by constraints and names; the others run in the order they were registered, and a plugin's install order moves them.
- **A query filter never makes two accesses disjoint.** `With` and `Without` do not separate two systems: systems that write one component in one phase are ordered, even when their filters select different entities. Phase 3 relies on the declared access alone, so a disjointness proof from filters is not available to it ([the spec](../superpowers/specs/2026-11-26-phase1-declared-access-design.md)).
- **Threads on `web`.** The web build runs the same scheduler on one thread: `threadCount` above 1 stops with `OLY_ASSERT`, and `olyEngineCreate` takes 0 as 1 there. A pthreads build, which needs the COOP and COEP headers on the page, is not done.
- **A resource that holds a pointer to the `World` or the `Engine` bypasses the declared access.** A system that reaches the world through such a pointer does what its parameters did not declare, and the engine cannot see it.
- **A plugin system in a built-in phase cannot be ordered from a TS game.** A script system is exclusive, so it conflicts with every other system of its phase, and TS can only order it against the registrations it holds. A web game with a script system in a phase where a plugin also has a system stops at the first `frame`. A plugin gives its systems a phase of its own.
- **A save holds what the schema reflects, and nothing else.** Scheduled tasks are not saved (`Engine::save` stops while one is pending), nor are observers, systems, handlers, a C++ resource a plugin inserts, the time of the last frame or the interpolation. Keep what must survive a save in a component or a `.oly` resource ([Save and restore](../how-to/save-and-restore.md)).
- **Time per system is C++ only.** The C API and the TypeScript client do not expose it.
- **`--release` builds desktop games only.** `oly build --release` on a web game exits 64.
- **ECS v1**: no fixed-size chunks, no enableable components, no sparse storage. `ComponentId` is only valid inside the process.
- **`Changed<T>` is C++ only, and coarse in places.** A query takes one `Changed<T>`, of a data component; it filters rows, not spans (`eachBlock`, `single` refuse it); the C API and TypeScript cannot use it. A write through `olyComponentGet` (and so a TS `world.get`) or a write column of `olyQueryBegin` always marks the component, even if nothing is written: an extra change, never a missed one.
- **Observers do not see direct field writes.** A write through `get`, `tryGet` or a query runs no observer; only `add`, `remove`, `destroy`, `spawn` and the flush do.
- **A cycle of observers can loop forever.** Commands an observer records are applied until nothing is pending; observers that always record more commands never stop. Nothing guards it.
- **An implied component leaves with its last implier**, even when the game added it explicitly before.
- **With implications, a flush can differ from applying its commands one by one.** The flush works on the net change, which keeps no order between components: an implied component present before and after keeps its value (one by one, losing its last implier and getting a new one value-initializes it), and a component the buffer adds stays even when the buffer removes its implier after it.
- **`essentials` ends a transform chain at a parent with no `Position`.** A group with no `Position` counts as the identity, and its own `Parent` does not reach its children ([plugins.md](../explanation/architecture/plugins.md#essentials)).
- **A child can read a parent's zero `WorldTransform`.** If the parent gets its `Position` after the child, in the same command buffer, the child's `WorldTransform` is wrong until the next propagation phase.
- **TS cannot read or write a `resource`.** The descriptor of a resource reaches TS for the load check only: `loadRuntime` compares its size, alignment and fields, and the generated module holds a `resourceType` that no `World` call accepts.
- **A machine has at most 32 states.** One bit of a `StateMask` per state of a machine; the number of machines is not limited.
- **The C API and TS parts of a plugin have no build support yet.** Their shape is defined ([plugins.md](../explanation/architecture/plugins.md#parts)); the support comes with the first plugin that needs it.
- **NF-P5** is not met at N = 100000 ([Benchmark results](benchmarks/README.md)).
- **Two `Engine`s on the same `World`** share the scope tag of each machine: a change of state of a machine in one cleans up the entities scoped to that machine in the other. `capi` avoids this by creating one `World` per `OlyEngine`.
- **Publishing supports Linux and Windows in Git Bash only.** No MSVC (a Windows native game builds with MinGW), no macOS, and no PowerShell or `cmd`: `oly` is a shell script ([Publishing](../explanation/architecture/publishing.md)).
- **`FetchContent` at a real tag is first exercised by games, after publishing.** The tag is created last, so the consumer test fetches the engine from the commit being released (`OLY_ENGINE_SOURCE_DIR`) instead.
- **`oly` has no help text of its own.** Bare `oly` inside a game lists the tasks through `spur`; the commands are described in [The `oly` command](cli.md).
- **No visual inspector on `web`.** The inspector is C++ only; a web game reads its world through the TypeScript `World` and `Engine.save`.

## The callback of a parallel query

The callback of `Query::eachParallel` and `eachBlockParallel` ([Iterate in parallel](cpp/queries.md#iterate-in-parallel)) runs on several threads, and the engine has no way to check it:

- **A write outside the block is a data race.** The engine declares and orders the access of whole systems; inside one system, the blocks are yours. Write only the rows of the block through the references and spans the callback receives, or through a `Lookup<T>` on an entity of the block. A write to a resource, a captured variable or a row of another block corrupts the result without a message.
- **A type the callback names is registered before the first `frame`.** `componentId<T>()` and the event key register on first use into a process-wide table, which two threads cannot fill together. A schema registers its own types; a type outside a schema is named once, for example `oly::ecs::componentId<T>()` in a plugin's `install`, before the loop can run.
