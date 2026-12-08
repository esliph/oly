# Oly — phase 5: assets and services — design

Date: 2026-12-08. Written on `feature/engine-AAA` at `c1f6100`, after phase 4 closed. Phase 5 of
`2026-11-24-aaa-roadmap-design.md` (called *the roadmap* below). Its gate is row 10 of the roadmap's acceptance matrix.

Marking as in the roadmap: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**, **[hypothesis]**.

## 1. Intent

A game loads data that is not code (an atlas, the chunks of a map) at run time, without a step spike, and sees a changed
file without a restart. Today the engine reads no file at run time: only `oly-schema` reads the `.oly` **[fact]**, and the
Enxame generates its map in memory from the seed (`games/enxame/core/tile_map.hpp`, `TileMap::generate`) **[fact]**.

A plugin can also offer an implementation of an engine role (where asset bytes come from, the inspector's front end), and
another plugin can offer a second one, with no rule that depends on install order.

## 2. Scope: this phase changes the roadmap

The roadmap's phase 5 has resources (row 9), services, and assets (row 10).

- **Row 9 is already met.** Phase 1 brought typed resources into the conflict graph (`Res<const T>`, `Res<T>`;
  `2026-11-26-phase1-declared-access-design.md`, row "i") **[fact]**. This phase does not touch it.
- **Phase 5's gate is row 10 alone**, plus the services mechanism the roadmap names for this phase.
- **World streaming becomes a new phase** **[user decision]**: a plugin that loads and unloads cells in a radius around a
  source (the shape of Unreal's World Partition). It has no fixed place in the order, like the sparse storage and
  relations phase (`2026-12-07-phase4-archetype-removal-design.md`, §2). In phase 5 the game decides which chunks load.
- `docs/reference/limits.md` gets the new phase's row; the roadmap is not rewritten (`docs/superpowers/README.md`).

## 3. Goals, non-goals, anti-goals

Goals:

- Generic assets in the engine: a handle, a server that answers a load at once and loads in the background, loaders per
  asset type, load states that include dependencies, and hot reload.
- Services: a plugin offers a named implementation of a role; the game chooses when there is more than one.
- S7 runs, with its baseline taken before the engine changes, and row 10 passes in the Enxame.

Non-goals:

- Drawing the atlas or the chunks: phase 6. Here the atlas is data (pixels and sprite rectangles).
- A web asset source (`fetch`), hot reload on `web`, assets in TypeScript **[user decision]**.
- An import pipeline (asset processing, `.meta` files), audio, fonts.
- World streaming in the engine (§2).

Anti-goals:

- A chunk, a tile, a camera or any 2D notion in the asset module or in `core`, `ecs`, `app` (roadmap rule 1). The asset
  server knows paths, bytes, types and dependencies only.
- A component that holds a handle stops being trivially copyable.
- An asset that becomes ready changes the `World` hash of a replay (row 3 must keep its value).
- Which provider of a service wins depends on install order.

## 4. Constraints

- **[fact]** The ECS moves components with `memcpy`; a component that is not trivially copyable is accepted but is left
  out of the save by bytes (`engine/runtime/ecs/include/oly/ecs/resource.hpp:21`, `component.hpp:45`) and takes the slow
  path of the command buffer (`command_buffer.hpp:122`).
- **[fact]** Phase 2 promised that asset handles become a field type of the `.oly`, with a reflection descriptor and a
  save encoding, and left to phase 5 the choice between providers of one role, such as the inspector's front end
  (`2026-11-27-phase2-reflection-plugins-design.md`, §7). `.oly` resources are data only; services stay C++ objects,
  outside the save (same section).
- **[fact]** `core::JobPool` is fork-join: `run(Job&)` returns when the job is done (`job_pool.hpp`). It has no
  fire-and-forget task, so background loading needs threads of its own.
- **[fact]** `World::insertResource` asserts when the resource is already there (`world.hpp:546`).
- **[fact]** The save format is version 2 (`engine/runtime/app/include/oly/app/detail/save_format.hpp:45`).
- **[fact]** `web` runs a phase's systems on one thread; Docker on WSL2 is the measuring environment, with the noise the
  roadmap records (rule 4).
- Roadmap rules 1–7 hold. `CLAUDE.md`'s rules hold: `docs/` and `CHANGELOG.md` `## Unreleased` change with the public
  API; a change to `world` keeps `checkInvariants` covering it and goes through `spec-conformance-reviewer` and
  `perf-reviewer`.

## 5. Approaches

**How a handle counts references.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | RAII handle, Bevy's model (`Handle::Strong(Arc<…>)` in Bevy 0.20.1): each copy increments an atomic count, each destruction decrements it | automatic; a component that holds one is not trivial, leaves the save by bytes and pays an atomic on every archetype move; the order of destructions across threads decides when an asset leaves | rejected |
| B | POD handle (slot and generation, 8 bytes) and an explicit lease: the count lives in the server and changes only through `acquire` and `release`, applied at the flush | a component stays trivial, enters the save and the reflection; the count is deterministic; the game releases by hand, and a stale handle is caught by its generation | **chosen [user decision]** |
| C | POD handle counted by the engine from the components that hold it, through the reflection, on spawn, despawn and write | automatic and trivial; every write of a handle field becomes extra work tangled with change detection | rejected |

A C++ RAII wrapper over B for code outside the `World` (tools, tests) is allowed; it is not a component.

**Who decides when a chunk loads.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | The game: a system of the Enxame computes the chunks near the camera and acquires or releases their handles (Bevy, Godot) | no spatial notion in the engine; each game writes its own policy | **chosen [user decision]** |
| B | A streaming plugin in this phase | reusable; the phase grows | moved to a new phase **[user decision]** |

**Who wins when two plugins provide one service.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | The game chooses: each provider is registered under a name; with one provider it is used; with more than one, the game names it, or the start stops with an error | explicit, one rule, no order | **chosen [user decision]** |
| B | A plugin declares that it replaces another provider, ordered like phase 1's `before`/`after` | works without the game knowing; one more graph and its cycles | rejected |
| C | No general mechanism; only the asset source is replaceable, through its own API | smaller; half of the roadmap's "services" | rejected |

**Where the chunks of S7 come from.** Files on disk, so the phase measures real I/O and hot reload has a file to watch
**[user decision]**. Generating each chunk from the seed in a job was rejected: it measures CPU work only.

## 6. The design

### 6.1 Services

- A **role** is a C++ interface type the engine or a plugin declares. A **provider** is a named implementation a plugin
  registers for a role in `install`.
- A role resolves the first time it is needed (a `load`, a `restore` that holds handles) or at the first `frame`,
  whichever comes first; after that no provider can be registered or chosen for it **[author decision]**. One provider
  is used; more than one needs the game's choice (a call in `setUpGame` or `onStart` that names the provider), or the
  resolution stops with an `OLY_ASSERT` naming the role and the providers **[user decision]**. A role with no provider
  is not an error until something needs it: a `load` with no asset source stops on `OLY_ASSERT`, so games, tests and
  `web` that load nothing need no change **[author decision]**.
- The choice is made once, before the first frame. A service is not replaced while the game runs **[author decision]**.
- A system reaches a service through the `World` (a resource the engine inserts once the role resolves), so access is
  declared like any resource **[author decision]**.
- The role in this phase is the **asset source**, with two providers that already differ: the native file source and
  an in-memory source for tests. The engine registers both itself (engine code, not a plugin, so `engine/` keeps not
  depending on `plugins/`); the file source exists on `native` only. A test that registers both proves the
  more-than-one path **[author decision]**.
- The inspector front end, which phase 2 left here, is not a role yet: `inspector` is the data model and
  `inspector_imgui` its only front end, and nothing consumes a front end **[fact]**. It becomes one when a second front
  end exists **[author decision]**.

### 6.2 Asset server

- A typed handle, `Handle<T>`: slot and generation, 8 bytes, trivially copyable. `Handle<T>{}` is the null handle.
- `load<T>(path)` returns a handle at once and starts the load in the background. A path already known returns its
  handle and starts nothing.
- `acquire(handle)` and `release(handle)` go through `Commands`, so they apply at the flush, in the command buffer's
  deterministic order. Each `load` is one lease: it returns the handle at once (a known path returns the same handle)
  and adds 1 to the count at the flush, like an `acquire`, so each owner releases once **[author decision]**. At 0 the asset's memory is freed at the next apply point and the
  slot's generation is bumped; a handle with an old generation reads as not loaded.
- States, as in Bevy: `NotLoaded`, `Loading`, `Loaded`, `Failed`, for the asset itself and for its dependencies taken
  recursively. A system asks whether a handle is loaded with its dependencies.
- **Loaders.** A loader is registered per asset type and file extension. It receives the bytes and a context through
  which it declares the dependencies it loads.
- **Threads.** The server owns one or more loader threads, outside `JobPool` (§4). A loader thread reads through the
  asset source and runs the loader. A finished load goes into a queue. The queue is applied at one fixed point of each
  step, on the main thread, before the first phase's systems run: there the asset enters the store and its state
  changes **[author decision]**.
- **Access.** The loaded data sits in a `World` resource per asset type (`Assets<T>` in Bevy's naming), so reading it is
  `Res<const Assets<T>>`, and writing it is in the conflict graph like any resource. The apply point is the only writer
  outside systems.
- **Deterministic mode** **[author decision]**. The apply point of step N+1 waits for every load requested up to step
  N. Replay, tests and S5 use it; a game does not by default. Without it, a step in which an asset becomes ready is a
  matter of timing, and a simulation that reads it diverges between runs.
- Module: assets depend on `ecs` and `core`, and the engine (`app`) owns the server and the apply point. Whether this is
  a new runtime module or part of `app` is the builder's (§9).

### 6.3 Hot reload

- The native asset source watches the files of loaded assets by polling their modification time on a loader thread,
  at an interval the configuration sets **[author decision]**: it works the same under Docker on WSL2, where `inotify`
  on a mounted folder is not reliable, and under MinGW.
- A changed file reloads through the same loader. At the apply point the new data replaces the old one behind the same
  handle and slot, and the engine sends an event naming the handle (Bevy's `AssetEvent::Modified`). A load that fails
  on reload keeps the old data and reports the error.
- An asset whose dependency reloads is notified too; whether it reloads itself is its loader's choice (§9).

### 6.4 Schema, reflection and save

- A handle becomes a field type of the `.oly`, naming the asset type by its qualified name **[fact]** (phase 2's
  promise).
- An asset type is declared in the `.oly` with no fields (`asset Atlas;`): it gets a qualified name and a stable id like
  any reflected type, and its C++ type is written by hand and bound when its loader is registered. A plugin's `.oly`
  declares asset types under the same namespace rules **[author decision]**. Its layout is not reflected: an asset holds
  what its loader makes (pixels, vectors), not plain data.
- Reflection: the field has its own kind. The inspector shows the path and the state, read only **[author decision]**.
- Save: format version 3. The save holds a table of the live assets: path, type and lease count. A handle field is
  written as an index into that table, not as its slot. On restore, the paths load again with their counts, every handle
  field is rewritten to its new slot, and the restore waits for those loads in deterministic mode, so `LoadReport`
  reports a path that fails **[author decision]**. A null handle stays null. A lease held by state that is not saved
  (a C++ resource with no qualified name) is restored as a count with no holder: the game keeps the handles it releases
  in saved data, or rebuilds and releases them after restore; `save-and-restore.md` says so **[author decision]**.
- TypeScript: a handle field reaches the layout check as two `u32` and is not read or written (roadmap risk "64-bit
  integers in TS") **[author decision]**.

### 6.5 Environments

- `native`: everything in this spec.
- `web`: the asset code builds; the tests that use an in-memory source pass. No `fetch` source, no hot reload; written in
  `limits.md` **[user decision]**.
- C API: the reflection reports the handle field kind; no asset calls in this phase **[author decision]**. Written in
  `limits.md`.

### 6.6 The Enxame

- **Files.** A task of the game's `Spurfile` generates the map from the seed into region files: each region holds a
  square of chunks with an index of offsets at its start, as Minecraft's region files do, so S7 does not open thousands
  of small files **[author decision]**. A chunk is 32 × 32 tiles; a tile holds four `u16` layers (terrain, overlay,
  variant, flags); a chunk also holds the list of its resource deposits **[author decision]**. This makes a chunk weigh
  what a layered tile map weighs, so streaming carries data: the 1-byte `TileMap` of today fits the whole map in 4 MiB,
  which a real 2D game would keep resident **[inference]**. The chunk depends on a tileset asset, which exercises
  dependencies.
- **The atlas.** An atlas file (pixels and sprite rectangles) with its loader in the game: the engine-level atlas type
  belongs to `render2d` in phase 6 **[author decision]**. The pixels are read with SDL3's BMP loader, already linked
  natively, so no new dependency enters **[author decision]**.
- **Chunks near the camera.** A game system in `UpdateBefore` computes the chunks within a radius of the camera, loads
  and acquires the new ones and releases those that left.
- **The simulation does not read the chunks** **[user decision]**. The horde and the flow field keep the `TileMap`
  generated from the seed (`games/enxame/native/rebuild.cpp`), so S1's frozen workload (rule 7), `enxame.hash.*` and
  `enxame.save.*` do not change. Chunks are loaded, kept resident and freed, ready for phase 6 to draw. The region
  files hold the same map the seed generates, extended to 2048 × 2048 with the extra layers; S7 alone uses that size.
- **The playable game** streams the chunks around its camera the same way; it draws nothing from them until phase 6.

### 6.7 S7 and the gate

S7 (camera across the 2048 × 2048 map): headless, fixed seed, the camera on a recorded path at a fixed speed, the
horde of S1 at 10 000 enemies running beside it so the step has real work **[author decision]**. It records the time of
each step, the worst step while chunks load, and resident memory at the end.

1. **Baseline, before the engine changes** (roadmap rule 5). S7 is added to the Enxame with a naive loader: the chunk
   system reads each region entry synchronously inside its step, with plain file calls of the game. It runs on the
   phase-start commit. It is expected to show the spike.
2. **The phase's S7.** The same path and workload through the asset server.

S7 runs two segments in one process **[author decision]**: a **resident** segment, in which every chunk the path
touches is loaded before the clock starts and the radius keeps them all, and a **streaming** segment over the same path
with the normal radius. The baseline of step 1 runs both segments with the naive loader.

Row 10's criteria in this phase **[author decision]**:

- **No step spike.** In the asynchronous S7, the worst step of the streaming segment is within a ratio of the step p99
  of the resident segment of the same run. A ratio measured within one run is robust to the WSL2 noise. The bound is
  set after the baseline (roadmap rule 4); until then it is a **[hypothesis]**.
- **Stable memory.** Resident memory after the path is within a bound of resident memory after its first lap; chunks
  that left the radius are freed.
- **Atlas hot reload.** A test changes the atlas file while the engine runs; within a bounded number of steps the same
  handle reads the new rectangles, the event arrives, and no restart happens.
- **No behavior change elsewhere.** `enxame.hash.*`, `enxame.waves.*` and `enxame.save.*` keep their values (the
  save tests at format version 3), on 1 and 8 threads. S1–S6 and S8 ratios against phase 4 are recorded, not gated.

## 7. Checked against the later phases

- **Phase 6 (extraction and `render2d`).** `render2d` reads the atlas through a handle and owns the engine atlas type;
  the Enxame's atlas loader moves there or is replaced. An extraction that holds handles across steps acquires them.
- **World streaming (new phase).** It builds on `load`, `acquire` and `release`; its cells are assets.
- **Sparse storage and relations.** A relation's target is an `Entity`, not a handle; no interaction.
- **Phase 7 (release).** Shipping builds need the asset files beside the binary; packaging is phase 7's.

## 8. Risks

| Risk | Effect | Answer |
|---|---|---|
| A released handle kept by a component | the field reads as not loaded, or worse, as another asset in a reused slot | the generation is bumped on free, so a stale handle never reads another asset |
| A load that finishes on a different step in each run | replay diverges | deterministic mode (§6.2) |
| Loader threads compete with `JobPool` workers for cores | step time grows on 8 threads | S1–S6, S8 recorded on 8 threads; the number of loader threads is configurable |
| The naive baseline shows no spike | the gate measures nothing | the chunk weight of §6.6; the baseline is read before the asset server is built, and the chunk weight is raised if needed |
| Polling cost with many loaded files | loader thread busy | the interval is configurable; only loaded files are polled |

## 9. Left to the builder

- The exact names: `Handle`, `Assets`, the server, the role and provider calls, the event, the configuration fields, the
  task that writes the region files, S7's flags.
- Whether assets are a new runtime module or part of `app`, under §6.2's dependency rule.
- The region size, the camera radius and path, the number of steps of S7, the polling interval.
- Whether a loader reloads itself when a dependency reloads.
- The test cases, through the `add-test-case` skill.
