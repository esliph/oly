# Phase 2c — save, restore and the rebuild phase Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An `Engine` saves everything the schema reflects (entities, `.oly` resources, its clock and its machines) to
bytes and restores them into a fresh `World` and `Engine`, exactly in the same build and tolerantly by name in another;
a rebuild phase makes derived state again on the first frame; the Enxame runs S4 and records its baseline (row 7, save
half).

**Architecture:** `declareSchema` registers every schema component, tag and resource and hands the reflection table to
the `Engine`. The `World` exposes its storage as a `WorldImage` (views of the allocator, archetypes in creation order,
entities and column blocks) and rebuilds itself from one. `Engine::save` writes a self-describing, little-endian
format around that image; `Engine::restore` reads it, takes the one-copy-per-column path when every type matches and
converts field by field by name when one does not, and refuses a save it cannot read without touching the `World`. A
third schedule, `Rebuild`, runs once on the first frame, before the root machines start, so derived state is built by
the same systems after a new game and after a restore.

**Tech Stack:** C++20, CMake ≥ 3.25, doctest, TypeScript (ES2022), POSIX sh, Python 3 (the compare harness), Docker
through `./spur`.

**Spec:** `docs/superpowers/specs/2026-11-27-phase2-reflection-plugins-design.md` (called *the spec*): §5.8, §5.9,
§5.10 (nothing to build, only what not to break), §5.11, the 2c row of §5.12, §5.13, the save part of §5.15, §6 and §7.
Phase 2 of `docs/superpowers/specs/2026-11-24-aaa-roadmap-design.md` (called *the roadmap*). Plans 2a
(`plans/2026-11-30-phase2a-identity-plugins.md`) and 2b (`plans/2026-12-01-phase2b-grammar-reflection.md`) have
landed; their "Decisions this plan adds to the spec" still hold, except where the list below replaces one. Read the
spec sections and the 2b list before any task.

## Decisions this plan adds to the spec

The spec leaves these to the builder (§8) or does not cover them. Each is fixed here so every task uses the same names.

- **Phase 2 has four plans** **[user decision, 2026-12-01]**. 2c: save, restore, the rebuild phase, the tolerant load,
  the C API and TS, the Enxame's save work and S4. 2d: the `inspector` and `inspector_imgui` plugins, the host surface
  and the SDL event forwarding (§5.14), and the desktop Enxame turning the inspector on. 2c closes the save half of row
  7 (a save from a build with one plugin less loads); 2d closes row 7 and phase 2.
- **The engine's own `.oly`** (§5.8, moved here by plan 2b) is `engine/runtime/app/app.oly`:
  ```
  struct Clock { steps: u64, accumulator: f64, paused: u8 }
  ```
  `steps` is `Engine::steps_` (so `time()` resumes), `accumulator` is `accumulator_`, `paused` is the pause request
  (`u8`: the grammar has no `bool`). `lastTime_`, `hasLastTime_` and `interpolation_` are not saved: the first is wall
  time and means nothing in another process, the last is computed from `accumulator_` every frame. After a restore
  `hasLastTime_` is `false`, so the next frame only takes its time, as the first frame of a new game does.
  **[user decision, 2026-12-01]**
- **How `app.oly` reaches code.** `oly-schema` gains `--app <file.oly>`: the file's namespace is `app`, it is merged
  first, and every file sees `app` (the 2b rule "a reference to `app::...` is refused" goes away). The `app` module
  generates `oly/app/schema.generated.hpp` from it with the `cpp-plugin` emitter, as an engine plugin does (C++
  namespace `oly::app`, `oly::app::Clock`, identity `app::Clock`). `oly_add_game`, `oly_add_engine_plugin`,
  `oly_add_plugin` and `oly_add_engine_test_game` always pass `--app`; a game's generated header includes
  `oly/app/schema.generated.hpp` like a plugin's and does not re-emit `app`'s types; the game's reflection table lists
  `app`'s descriptors first. The release ships `app.oly` wherever it ships the plugins' `.oly`.
- **Dense ids exist when the schema is declared** (the spec's §5.9 step 2 relies on it). The generated `declareSchema`
  calls `ecs::componentId<T>()` for every component and tag (machine scope tags included) and `ecs::resourceId<T>()` for
  every `.oly` resource, in reflection-table order, then `engine.declareReflection(reflectionTable())`. The C API's
  `schemaComponentIds()` stays as it is.
- **Resources get an identity.** `ecs` gains `ResourceInfo { name, stableId, size, alignment }`, filled like
  `TypeInfo`: a type with `core::Identity` gets its qualified name and stable id, any other `NoStableId`.
  `findResourceId(StableId)` finds a registered one. Only a resource with a stable id is saved; generated resource
  structs are trivially copyable, so restore copies bytes.
- **`WorldImage`** (`oly/ecs/snapshot.hpp`) is the boundary between `ecs` and the save format:
  ```cpp
  struct ColumnImage {
    ComponentId component;
    const std::byte* data; // rowCount * typeInfo(component).size bytes, row order
  };

  struct ArchetypeImage {
    std::vector<ComponentId> signature; // sorted, tags included
    std::span<const Entity> entities; // row order
    std::vector<ColumnImage> columns; // the data components of the signature, in ComponentId order
  };

  struct WorldImage {
    std::span<const uint32_t> generations; // [entity index]; UINT32_MAX marks a retired slot
    std::span<const uint32_t> freeList; // the EntityStore's order: the next allocate takes the back
    std::vector<ArchetypeImage> archetypes; // creation order; [0] is the empty archetype
  };
  ```
  `World::image() const` builds one that points into the `World`, valid until its next structural change.
  `World::restore(const WorldImage&)` requires a `World` that never held an entity (`slotCount() == 0`) and has only
  the empty archetype (OLY_ASSERT naming the operation); it recreates the allocator, the archetypes in the given order
  (two images with the same signature are a contract error), the rows and the cached queries, runs no observer, and
  leaves `checkInvariants` true. Every component it names must be trivially copyable (schema types are), checked by
  OLY_ASSERT naming the type. A slot that is neither alive, in the free list nor retired would be reserved; `image()`
  asserts there is none (commands are flushed between frames).
  `World::restoreResource(ResourceId, std::span<const std::byte>)` overwrites an inserted resource or inserts one, for a
  resource with a stable id and a matching size (OLY_ASSERT otherwise). `World::insertedResources()` lists the inserted
  `ResourceId`s in insertion order.
- **`Engine::save` and `Engine::restore`** (`oly/app/save.hpp` holds `LoadReport`):
  ```cpp
  std::vector<std::byte> save() const;
  LoadReport restore(std::span<const std::byte> bytes);

  struct LoadReport {
    std::string refusal; // empty when the save was loaded; otherwise why, and the World and Engine are unchanged
    std::vector<std::string> droppedTypes; // qualified names the loading build does not know
    std::vector<std::string> droppedFields; // "<type>.<field>": saved, absent now
    std::vector<std::string> zeroedFields; // "<type>.<field>": absent from the save, zero (or the null entity) now
    std::vector<std::string> droppedMachines; // saved machines the loading build does not know
    std::vector<std::string> startedMachines; // machines the save lacks: they start in their first state

    bool loaded() const noexcept {
      return refusal.empty();
    }
  };
  ```
  A broken precondition is an OLY_ASSERT naming the operation: `save` inside a frame, with an event, a state request or
  a scheduled task pending (the task's name), with no reflection table declared, or on an archetype that holds a
  component without a stable id (the type's name); `restore` after the first frame call, on a `World` that held an
  entity, or twice. A problem in the bytes is a refusal in the report, never an assert: wrong magic, another format
  version, truncated data, a field whose type changed, a saved enum value whose name no longer exists, a saved state
  that no longer exists. Everything is validated before the first write, so a refusal changes nothing.
- **Exact or tolerant.** A saved type *matches* the loading build when its descriptor is equal field for field (kind,
  size, alignment, field names, types, offsets and lengths, nested types by stable id, recursively, and enum value
  names in order). When every saved type matches and is known, the load hands the save's column blocks to
  `World::restore` as they are. Otherwise each archetype's signature is mapped to the loading build's types (unknown
  ones dropped), archetypes whose mapped signatures are equal are merged in saved order, and each non-matching column
  is converted row by row into a buffer laid out for the loading build: fields copied by name, a new field zero, a new
  `entity` field the null entity, enums by value name. An empty archetype that mapping makes equal to another is
  dropped.
- **The format**, version 1, little-endian, fixed width (the spec's six sections, in order): magic `OLYS`, `u32`
  version; the type table (every component, tag and resource present, `app::Clock`, and every struct and enum they
  name: stable id, qualified name, kind, size, alignment, padding flag, fields, enum values); the allocator
  (generations, free list); the engine part (`app::Clock` as its bytes, then the machines as (machine, state) stable-id
  pairs in declaration order, only the machines that exist); the `.oly` resources as (stable id, bytes) in insertion
  order; the archetypes in creation order (signature as stable ids, row count, entities as `u32` index and generation,
  each column as one block). A type with padding is written row by row into a zeroed buffer. Strings are a `u32` length
  and the bytes. The byte layout inside a section is the builder's, written in the format's own header comment.
- **The rebuild schedule** is `ScheduleKind::Rebuild`, with the schedule tag `app::Rebuild` and one built-in phase,
  `app::RebuildDerived`. It runs once, in the first `frame` call, right after `closeRegistration` and before
  `startRootMachines`, whether or not the `Engine` is hidden, then flushes like any phase. It follows phase 1's rules
  (declared access, the conflict check, a total order of its phases); `whilePaused` is refused there as for a frame
  phase. The C API numbers it 4 (`0..4`); TS adds `Phase.RebuildDerived: 4`.
- **Machines after a restore.** `restore` sets each saved machine's state with no hook; `startRootMachines` starts only
  the root machines `restore` did not set. A sub-machine the save lacks whose parent is restored into a bound state
  starts in its first state, also with no hook, and is reported.
- **`HasChildren`** becomes `tag HasChildren` in `essentials2d.oly` and `essentials3d.oly`
  (`oly::essentials2d::HasChildren`). The children index is rebuilt by a system in `RebuildDerived`. Because a rebuilt
  list cannot know the order in which children were added, the cascade that destroys a parent's children destroys them
  in ascending entity index, on every path; then a restored world and an uninterrupted one free the same slots in the
  same order. If that changes an `enxame.hash.*` value, the task stops and reports it: rule 7 needs the user.
- **The Enxame's true state.** The map's seed is `resource MapSeed { seed: u64 }` in `enxame.oly`; a new world draws the
  map from it with a copy of the seed, then hands the advanced state to `game::Random`, exactly as the map consumes the
  generator today, so every world hash stays. `TileMap`, `FlowField` and `Belts::assemblerOfBelt` are rebuilt in
  `RebuildDerived` (the map from `MapSeed` and the tiles of the `Turret` entities). `waves::WaveClock` becomes
  `resource WaveClock { stepsPerWave: u32, stepInWave: u32, wavesCompleted: u32 }` in `waves.oly`, since a step writes
  it and nothing rebuilds it. `StatusToggles.lastStep` stays C++: it is a measurement of the last step, rewritten
  every step. `setUpScenario` splits into `configureScenario` (resources from configuration, systems, bindings) and
  `createWorld` (true state).
- **S4** (`enxame --headless`): `--save-at <frame>` with `--save <file>` saves after that frame and exits;
  `--restore <file>` replaces `createWorld` by `restore` and resumes at the saved step; `--resave <file>` saves right
  after the restore, before any frame. The test `enxame.save.<S1|S2>` runs the straight run, the split run and the
  resave, and checks the straight run's hash against the value `enxame.hash.<S1|S2>` recorded before plan 2c (rule 5),
  the restored run's hash against it, and the resave byte for byte against the save. `--scenario S4 --size <n>` is the
  measurement: S1's world at `<n>` and S2's at 50 000, each run to the end of its warmup, then saved and restored into a
  fresh `World` and `Engine` in the same process; it writes `measures.horde` and `measures.factory`, each with
  `saveNanoseconds`, `restoreNanoseconds` and `bytes`. S4's sizes are S1's.
- **The compare harness.** `compare.sh <A> <B>` runs only the runs both commits list and names the others (phase 0
  cannot run S4); `compare.sh --single <commit> <scenario>` runs one commit's runs of one scenario, 10 repetitions, and
  `summarize.py` writes the median of each numeric measure. The S4 baseline is recorded with it, with no ratio.
- **Checked against the later phases** (roadmap; the spec's §7). `WorldImage` describes tables only; phase 4's sparse
  storage and archetype removal add to it and write format version 2. Phase 3's change detection treats `restore` as a
  change of every restored column and of every restored resource. The rebuild schedule runs before any thread of phase
  3 exists and follows the declared-access rules. Nothing here depends on the dense ids' values.

## Global Constraints

- Toolchain only in Docker through `./spur` from Git Bash; there is no C++ compiler on the host. Git and `compare.sh`
  run on the host.
- Code follows `docs/reference/contributor/code-style.md`. Glossary names only, no aliases or compatibility `using`.
  Game names never in `engine/` or `plugins/`; `engine/` never depends on `plugins/`; a plugin never depends on its game.
- No 2D-only type or rule in `core`, `ecs`, `input`, `app` or `capi` (roadmap rule 1). `essentials3d`'s tests stay green
  in every task, and every change to `essentials2d` is made to `essentials3d` in the same task.
- The identity string never carries `oly::`: `app::Clock`, `essentials2d::HasChildren`.
- A task that changes `table`, `archetype`, `query*`, `command_buffer` or `world` (Task 6) keeps `checkInvariants`
  covering the change and runs the `spec-conformance-reviewer` and `perf-reviewer` agents before its commit. No other
  task touches those files.
- New tests use the `add-test-case` skill. Every test that runs a frame or changes a `World` ends with
  `CHECK_INVARIANTS(...)` (or `checkInvariants` with its message) after its last change, a restored `World` included; a
  TS test that makes a `World` checks `world.checkInvariants()` is `null` before `dispose`.
- `OLY_ASSERT` messages name the operation and the qualified name (or the entity and the type); `SchemaError` messages
  start with the file, line and column; TS `ContractError` messages follow `values.ts`.
- A public API change updates `docs/` and `CHANGELOG.md` `## Unreleased` in the same commit, following
  `docs/reference/contributor/docs-style.md`: a new call under `### Migration` with "A game keeps working without it",
  a changed one under `### Breaking`.
- Engine tests: `./spur test` (preset `debug-asan`; it builds the native fixture games and the plugins); a subset with
  `./spur test -R '<regex>'`. Expected end: `100% tests passed`.
- Web tests: `./spur games-test`. Expected end: `100% tests passed`.
- Native host and Windows: `./spur native-games-test` and `./spur windows-test`, each to `100% tests passed`.
- Enxame tests: `./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'`. Expected
  end: `100% tests passed`, with every `enxame.hash.*` and `enxame.replay_determinism` value unchanged.
- Template: `./spur consumer-test`. Format check: `./spur format-check $(git ls-files -co --exclude-standard '*.cpp' '*.hpp')`.
- Every shell block is self-contained: it starts at the repository root and defines its own variables. A worktree a
  step creates is removed by the same step or by the one it names.
- Commits: English, conventional prefix, short subject, no spec or plan citation. Each message ends with
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus

1. **A query created before `restore`.** Expected: `world.query<const A>()` taken before `World::restore` iterates every
   restored row of every archetype with `A`, in row order. Test: Task 6.
2. **A component with padding** (the fixture's `Crate`, which holds `struct Pair { small: u8, large: u32 }`). Expected:
   the bytes of the save are the same whatever the padding bytes held in memory, so `save(restore(save(w)))` equals
   `save(w)`. Test: Task 7.
3. **Two saved archetypes that differ only by a type the loading build does not know.** Expected: their rows land in one
   archetype, in saved order, the loading build has no duplicate signature, and `checkInvariants` holds. Test: Task 8.
4. **`compare.sh <phase 0> <head>` once head lists S4.** Expected: it compares every other run and names S4 as listed by
   one commit only; it does not stop. Test: Task 1.
5. **A restored parent destroyed with four children.** Expected: the slots freed and the entities spawned next are the
   same as in the run that never saved, so the world hash after the destroy and a spawn is equal. Test: Task 9.

---

### Task 1: The compare harness runs one commit and skips runs one side lacks

**Files:**
- Modify: `games/enxame/compare/compare.sh`, `games/enxame/compare/inside.sh`, `games/enxame/compare/summarize.py`
- Test: `games/enxame/compare/test_summarize.py`

**Interfaces:**
- Produces: `sh games/enxame/compare/compare.sh --single <commit> <scenario>`; results in
  `games/enxame/build/compare-results/<stamp>-<c7>-single/`, with `a/` holding the runs and `summary.md` the medians.

- [ ] **Step 1: Write the failing tests** in `test_summarize.py`:
  - `test_single_reports_the_median_of_each_measure`: three runs of `S4-1000` in `a/` whose `measures.horde.bytes` are
    10, 30, 20 and whose `measures.horde.saveNanoseconds` are 5, 1, 3; `summarize.main([results, "--single"])` writes
    `summary.md` holding the rows `horde.bytes | 20` and `horde.saveNanoseconds | 3`, and no ratio column.
  - `test_compare_names_runs_one_side_lacks`: `a/` has `S1-1000` and `S4-1000`, `b/` has `S1-1000` only; the summary
    compares `S1-1000` and lists `S4-1000` under "Listed by one commit only".
- [ ] **Step 2: Run them and see both fail**

  Run: `./spur dev python3 -I -m unittest -v games/enxame/compare/test_summarize.py`
  Expected: the two new tests FAIL, the others pass.
- [ ] **Step 3: Implement.** `summarize.py` gains `--single` (one side, medians of every numeric leaf of `measures`,
  named by its dotted path, in `summary.md` and in one `<scenario>-<size>.json` per run key, as the compare mode
  writes) and the one-side list. `inside.sh` gains a `single` mode (build one checkout, run each
  listed `<scenario> <size>` of the given scenario 10 times after a warm-up run) and, in `compare`, takes the runs both
  binaries list instead of stopping when the lists differ, writing the others to `one-side.txt`. `compare.sh` gains
  `--single <commit> <scenario>` (one worktree, removed by the existing cleanup trap).
- [ ] **Step 4: Run the tests and see them pass** (the command of Step 2): every test passes.
- [ ] **Step 5: Check the shell on the real commits**

  Run (host): `ENXAME_REPETITIONS=1 ENXAME_STEPS=3 sh games/enxame/compare/compare.sh 5eec212 HEAD && git worktree list`
  Expected: exit 0, a `summary.md` comparing S1–S3, S5, S6 and S8, and no worktree left besides the main checkout.
- [ ] **Step 6: Commit**

  ```bash
  git add games/enxame/compare
  git commit -m "feat(enxame): compare runs both commits list and run one commit alone

  Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
  ```

### Task 2: Resources get an identity

**Files:**
- Modify: `engine/runtime/ecs/include/oly/ecs/resource.hpp`, `engine/runtime/ecs/src/resource.cpp`,
  `engine/runtime/ecs/include/oly/ecs/world.hpp` (only `insertedResources`, a read of `resources_`; no structural code),
  `docs/reference/cpp/world-and-entities.md` (resources), `CHANGELOG.md`
- Test: `engine/runtime/ecs/tests/resources.cpp`

**Interfaces:**
- Produces:
  ```cpp
  struct ResourceInfo {
    std::string_view name; // the qualified name for a schema resource, the C++ name otherwise
    core::StableId stableId; // NoStableId outside the schema
    uint32_t size;
    uint32_t alignment;
  };

  const ResourceInfo& resourceInfo(ResourceId id); // id < registeredResourceCount(), not checked
  std::optional<ResourceId> findResourceId(core::StableId stableId) noexcept;
  std::span<const ResourceId> World::insertedResources() const noexcept; // insertion order
  ```
  `resourceName(id)` stays and returns `resourceInfo(id).name`.

- [ ] **Step 1: Write the failing tests**: `"a resource with an identity is found by its stable id"` (a test type with a
  `core::Identity` specialization named `"tests::Wallet"`: `findResourceId(core::stableIdOf("tests::Wallet"))` equals
  `resourceId<Wallet>()`, `resourceInfo` gives that name, `sizeof` and `alignof`); `"a resource without an identity has
  no stable id"` (`Score`: `stableId == core::NoStableId`, name is the C++ name, `findResourceId` of an unknown id is
  `std::nullopt`); `"insertedResources lists the insertion order"` (insert `Score`, then `Wallet`; the span is
  `{resourceId<Score>(), resourceId<Wallet>()}`; ends with `CHECK_INVARIANTS(world)`).
- [ ] **Step 2: Run them and see them fail**: `./spur test -R 'ecs.resources'` fails to compile on `resourceInfo`.
- [ ] **Step 3: Implement** `resourceIdOf<U>` registering a `ResourceInfo` built like `makeTypeInfo<U>` (identity when
  `core::HasIdentity<U>`), the registry keeping a `std::deque<ResourceInfo>` and a map from stable id to id.
- [ ] **Step 4: Run `./spur test -R 'ecs\.'` and see every ecs suite pass.**
- [ ] **Step 5: Commit** with docs and `CHANGELOG.md` (`### Migration`: "A game keeps working without it").

  ```bash
  git add engine/runtime/ecs docs CHANGELOG.md
  git commit -m "feat(ecs): give schema resources a stable id

  Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
  ```

### Task 3: The engine's own schema, and the schema declared up front

**Files:**
- Create: `engine/runtime/app/app.oly`
- Modify: `engine/schema/codegen/src/generator.cpp` (`--app`), `merge.cpp` and `resolution.cpp` (namespace `app`,
  merged first, seen by every file), `cpp_emitter.cpp` (`declareSchema` registers types and declares the table; the
  game header includes `oly/app/schema.generated.hpp`; `app`'s descriptors first in the table),
  `engine/runtime/app/CMakeLists.txt` (generates the header), `cmake/OlyGame.cmake`, `cmake/OlyPlugin.cmake` (pass
  `--app`), the install rules that ship plugin `.oly` files, `engine/runtime/app/include/oly/app/engine.hpp` and
  `src/engine.cpp` (`declareReflection`, `reflection()`), `engine/schema/format/README.md`,
  `docs/explanation/architecture/schema-and-codegen.md`, `docs/reference/cli.md`, `CHANGELOG.md`
- Test: the `oly-schema` corpus (`engine/schema/codegen/tests/`), `engine/testing/fixture/plugins/namespaces/namespaces_test.cpp`

**Interfaces:**
- Produces: `oly::app::Clock { uint64_t steps; double accumulator; uint8_t paused; }` from
  `oly/app/schema.generated.hpp`;
  ```cpp
  // Engine. Once, before the first frame call (OLY_ASSERT naming the operation otherwise).
  void declareReflection(std::span<const core::TypeDescriptor> table);
  std::span<const core::TypeDescriptor> reflection() const noexcept; // empty until declared
  ```
  After `setUpGame`, `ecs::findComponentId` and `ecs::findResourceId` resolve every schema component, tag and resource.

- [ ] **Step 1: Write the failing tests.** Corpus: a merge with `--app` puts `app::Clock` first in the table with size 24,
  alignment 8, `hasPadding` true, fields `steps U64 0`, `accumulator F64 8`, `paused U8 16`; a game field `clock:
  app::Clock` is accepted; a plugin named `app` is still refused. Fixture (`namespaces_test.cpp`): `"setUpGame resolves
  every schema type before its first use"` — after `setUpGame(engine)`,
  `ecs::findComponentId(core::stableIdOf("thruster::Body"))` has a value, and
  `engine.reflection().front().qualifiedName == "app::Clock"`. `thruster` has no `install`, so only `declareSchema` can
  have registered its `Body`; the check holds only if no earlier code in the process named the type, so the case runs
  alone (Step 3).
- [ ] **Step 2: Run** `./spur test -R 'schema\.|fixture\.namespaces'` and see the new cases fail.
- [ ] **Step 3: Implement** the flag, the merge rule, the emitter changes, `declareReflection`, and the CMake wiring.
  `ctest` registers the fixture check as its own test, `fixture.namespaces.resolution`, running
  `namespaces_fixture_game --test-case="setUpGame resolves every schema type before its first use"`.
- [ ] **Step 4: Run `./spur test`, `./spur games-test` and `./spur consumer-test`**; each ends at `100% tests passed`
  (the consumer test proves the release ships `app.oly`).
- [ ] **Step 5: Commit** with the docs and `CHANGELOG.md` (`### Migration`; the 2b line "a reference to `app::` is
  refused" in the schema docs is rewritten).

  ```bash
  git add engine cmake docs CHANGELOG.md
  git commit -m "feat(schema): declare the engine's own schema and every schema type up front

  Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
  ```

### Task 4: The rebuild schedule

**Files:**
- Modify: `engine/runtime/app/include/oly/app/phase.hpp` (`ScheduleKind::Rebuild`, `Rebuild`, `RebuildDerived`),
  `src/engine.cpp` (declare the phase; run it in `frame`), `src/schedule_graph.cpp` (order the third schedule; name it
  "the rebuild" in errors), `engine/runtime/capi/include/oly/capi/engine_api.h` and `src/engine_api.cpp` (phase 4),
  `engine/environments/web/clients/typescript/core/src/engine.ts` (`Phase.RebuildDerived`), `docs/explanation/architecture/app.md`,
  `docs/reference/c-api.md`, the TS engine guide, `docs/reference/glossary.md` (the rebuild phase), `CHANGELOG.md`
- Test: `engine/runtime/app/tests/loop.cpp`, `engine/runtime/app/tests/contract_death.cpp`,
  `engine/runtime/capi/tests/engine_api.cpp`, the TS engine tests

**Interfaces:**
- Produces: `engine.addSystem<&f>(app::RebuildDerived{}, "name")`; `olyEngineAddNativeSystem(engine, 4, name)`;
  `engine.addSystem(Phase.RebuildDerived, name, f)`.

- [ ] **Step 1: Write the failing tests** (`loop.cpp`): `"a rebuild system runs once, on the first frame, before any
  step and before the root machines start"` — a rebuild system appends `"rebuild"`, an `Update` system `"update"`, an
  `onEnter` hook of a root machine's first state `"enter"`; after `frame(0.0)`, `frame(1.0 / 60)`, `frame(2.0 / 60)` the
  log is `{"rebuild", "enter", "update", "update"}`; `"a rebuild system runs on a hidden first frame"`
  (`setHidden(true)` before the first frame, then one frame: the log is `{"rebuild", "enter"}`, as the root machines
  already start on a hidden first frame). `contract_death.cpp`: `whilePaused` on a
  `RebuildDerived` system dies naming the system. C API and TS: a system registered at phase 4 runs once.
- [ ] **Step 2: Run** `./spur test -R 'app\.|capi\.'` and see them fail.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run `./spur test` and `./spur games-test`.**
- [ ] **Step 5: Commit** (`### Migration`).

  ```bash
  git add engine docs CHANGELOG.md
  git commit -m "feat(app): add the rebuild schedule, run once on the first frame

  Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
  ```

### Task 5: `HasChildren` in the schema, children destroyed in index order

**Files:**
- Modify: `plugins/essentials2d/essentials2d.oly`, `plugins/essentials2d/native/include/oly/essentials2d/plugin.hpp`,
  `plugins/essentials2d/native/src/observers.cpp`, `plugin.cpp`; the same four in `plugins/essentials3d/`;
  `CHANGELOG.md` (`### Breaking`: `detail::HasChildren` is `HasChildren`)
- Test: the essentials2d and essentials3d hierarchy suites

**Interfaces:**
- Produces: `oly::essentials2d::HasChildren` and `oly::essentials3d::HasChildren`, reflected tags.

- [ ] **Step 1: Write the failing test** (`hierarchy.cpp`, each dimension): `"destroying a parent destroys its children
  in ascending index order"` — spawn a parent and four children `c0..c3` (ascending indices), add their `Parent` in the
  order `c2, c0, c3, c1`, destroy the parent and run a frame; the next four `world.spawn()` return the indices of
  `c3, c2, c1, c0` (the free list is LIFO, so ascending destroys hand them back descending). Today the order follows
  the add order and the test fails. Ends with `CHECK_INVARIANTS(world)` and `checkHierarchy`.
- [ ] **Step 2: Run** `./spur test -R 'essentials'` and see it fail.
- [ ] **Step 3: Implement**: the tag moves to the `.oly`; `onHasChildrenRemoved` copies the list, sorts it by index and
  records the destroys in that order.
- [ ] **Step 4: Run `./spur test` and the Enxame command**: every `enxame.hash.*` and `enxame.replay_determinism` value
  unchanged. If one changes, stop and report it (Decisions, `HasChildren`).
- [ ] **Step 5: Commit**

  ```bash
  git add plugins CHANGELOG.md
  git commit -m "feat(essentials): reflect HasChildren and destroy children in index order

  Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
  ```

### Task 6: The World's image and its restore

**Files:**
- Create: `engine/runtime/ecs/include/oly/ecs/snapshot.hpp`, `engine/runtime/ecs/src/snapshot.cpp`
- Modify: `engine/runtime/ecs/include/oly/ecs/world.hpp`, `src/world.cpp`, `include/oly/ecs/detail/entity_store.hpp`
  (rebuild records and free list), `include/oly/ecs/detail/table.hpp` and `src/table.cpp` (append rows from a block),
  `docs/explanation/architecture/ecs.md`, the ecs C++ reference, `CHANGELOG.md`
- Test: `engine/runtime/ecs/tests/snapshot.cpp` (new suite), `engine/runtime/ecs/tests/contract_death.cpp`

**Interfaces:**
- Consumes: `resourceInfo`, `findResourceId`, `insertedResources` (Task 2).
- Produces: `WorldImage`, `ArchetypeImage`, `ColumnImage` (Decisions); `WorldImage World::image() const`;
  `void World::restore(const WorldImage& image)`; `void World::restoreResource(ResourceId id, std::span<const std::byte> bytes)`.

- [ ] **Step 1: Write the failing tests** (`snapshot.cpp`; each restores `source.image()` into a fresh `World target`
  and ends with `CHECK_INVARIANTS(target)`):
  - `"restore keeps the entity ids, generations and free list"`: spawn 5, destroy indices 1 and 3; in `target`, the same
    entities are alive, 1 and 3 are dead with their generation, and the next two `target.spawn()` equal the next two
    `source.spawn()`.
  - `"restore keeps the archetypes in creation order, empty ones included"`: `oly::ecs::stats` lists the same signatures
    in the same order in both, an archetype emptied in `source` included.
  - `"restore keeps the row order of each archetype"`: `query<const Position>().each` visits the same entities in the
    same order in both.
  - `"a query created before restore sees the restored rows"` (Review Focus 1).
  - `"restore runs no observer"`: an `onAdd<Position>` observer registered on `target` before `restore` is not called.
  - `"a retired slot stays retired"`: a slot driven to generation `UINT32_MAX` in `source` is neither alive nor reused
    in `target`.
  - `"restoreResource inserts a missing resource and overwrites an inserted one"`, with the test type of Task 2.
  - `contract_death.cpp`: `restore` on a `World` that spawned once, `restore` of an image with a non-trivially-copyable
    component, `restoreResource` with a wrong size, `image` with a reserved entity: each dies naming the operation.
- [ ] **Step 2: Run** `./spur test -R 'ecs\.'` and see them fail.
- [ ] **Step 3: Implement.** `restore` creates archetypes through the path `findOrCreate` uses (so the component index,
  the observed flags and the cached queries are updated), appends each archetype's rows with one copy per column, and
  writes the records last.
- [ ] **Step 4: Run `./spur test`**, then the `spec-conformance-reviewer` and `perf-reviewer` agents on the diff, and fix
  what they confirm. `perf-reviewer` checks that the spawn, add and flush paths are unchanged in the generated code.
- [ ] **Step 5: Commit** (`### Migration`).

  ```bash
  git add engine docs CHANGELOG.md
  git commit -m "feat(ecs): expose the World's storage as an image and restore one

  Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
  ```

### Task 7: `Engine::save` and the exact restore

**Files:**
- Create: `engine/runtime/app/include/oly/app/save.hpp` (`LoadReport`), `engine/runtime/app/src/save_format.hpp`
  (the format's constants, the byte writer and reader, the header comment describing every section),
  `engine/runtime/app/src/save.cpp`, `engine/runtime/app/src/restore.cpp`,
  `engine/testing/fixture/plugins/saves/` (`CMakeLists.txt`, `saves.oly`, `saves_test.cpp`)
- Modify: `engine/runtime/app/include/oly/app/engine.hpp` and `src/engine.cpp`, `src/engine_states.cpp`
  (`startRootMachines` skips restored machines), `engine/runtime/app/tests/contract_death.cpp`,
  `engine/testing/CMakeLists.txt`, `docs/reference/limits.md` (scheduled tasks are not saved), `CHANGELOG.md`
- Create docs: `docs/how-to/save-and-restore.md`; modify `docs/README.md` (index), `docs/reference/errors.md`

**Interfaces:**
- Consumes: Tasks 2, 3, 4 and 6.
- Produces: `std::vector<std::byte> Engine::save() const`, `LoadReport Engine::restore(std::span<const std::byte>)`
  (Decisions); internal to `app`: `detail::SaveReader` with `readTypeTable`, used by Task 8.

The fixture game `saves_full_game` (`DEPENDS ecs app input`, `PLUGINS counting doubling kinematics lights`) declares in
`saves.oly`:
```
enum Mood { calm, angry }
struct Pair { small: u8, large: u32 }
component Crate { weight: u32, mood: Mood, pair: Pair, owner: entity }
tag Sealed
resource Seed { value: u64 }
machine game { menu, playing }
```

- [ ] **Step 1: Write the failing tests** (`saves_test.cpp`; each builds the world in one `World`/`Engine`, saves, and
  restores into a fresh pair after `setUpGame`, ending with `CHECK_INVARIANTS` on the restored `World`):
  - `"a restored world hashes like the saved one and continues like it"`: entities with `Crate`, `Sealed`, `Counter`,
    `oly::kinematics::Body` and a `Ledger`; 30 frames with a system that changes them; save; restore; run 30 more frames
    in both pairs; the per-entity values and ids are equal.
  - `"the clock and the pause come back"`: after 7 steps and `pause()`, the restored engine has `time() == 7 /
    fixedHz`, `paused()`, and its first two frames run one step only after `resume()`.
  - `"machines come back without hooks"`: `game` in `playing`, `lights::light` in `on`; the restored engine reports the
    same states, its `onEnter` hooks are not called, and the first frame does not restart `game` at `menu`.
  - `"a .oly resource comes back and a configuration resource stays"`: `game::Seed{UINT64_MAX}` restored exactly; a C++
    resource inserted by configuration in the fresh pair keeps its value.
  - `"saving a restored world gives the same bytes"` with a `Crate` whose padding bytes were set to `0xAB` through
    `memset` before the value was written (Review Focus 2).
  - `"restore reports no change when the build is the same"`: every list of the report is empty and `loaded()`.
  - `"a broken save is refused and changes nothing"`: wrong magic, version 2, and the save cut at half each give a
    `refusal` naming the cause, and the `World` still has `slotCount() == 0`.
  - `contract_death.cpp` (app): `save` with a pending scheduled task, with a pending state request, inside a system, and
    with a component that has no stable id; `restore` after the first frame and on a `World` that spawned; each dies
    naming the operation.
- [ ] **Step 2: Run** `./spur test -R 'fixture\.saves|app\.contract_death'` and see them fail.
- [ ] **Step 3: Implement** the format, `save`, the exact path of `restore` (validate the whole save, map stable ids,
  build the `WorldImage` over the save's bytes, `World::restore`, `restoreResource` per resource, the `Clock`, the
  machines, `actions_.releaseAll()`). A save whose types do not all match returns the refusal `"needs the tolerant
  load"` until Task 8 replaces it.
- [ ] **Step 4: Run `./spur test`.**
- [ ] **Step 5: Commit** with the how-to page, `limits.md`, `errors.md` and `CHANGELOG.md` (`### Migration`).

  ```bash
  git add engine docs CHANGELOG.md
  git commit -m "feat(app): save and restore an Engine and its World

  Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
  ```

### Task 8: A save from another build

**Files:**
- Create: `engine/runtime/app/src/conversion.cpp` (field-by-field conversion, archetype merge, machine policy),
  `engine/testing/fixture/plugins/saves/saves_v2.oly`, `saves_reader_test.cpp`
- Modify: `engine/runtime/app/src/restore.cpp`, `engine/testing/fixture/plugins/saves/CMakeLists.txt`,
  `saves_test.cpp` (a writer case), `docs/how-to/save-and-restore.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: `detail::SaveReader` (Task 7).

`saves_reader_game` has one plugin more and one less than `saves_full_game` (`PLUGINS counting doubling thruster
bells`: `thruster` and `bells` are new, `kinematics` and `lights` gone) and `saves_v2.oly`:
```
enum Mood { angry, calm, bored }
struct Pair { large: u32, small: u8 }
component Crate { pair: Pair, mood: Mood, label: u16, owner: entity, friend: entity }
tag Sealed
resource Seed { value: u64 }
machine game { menu, playing }
```
`saves_full_game` gains the test case `"write the cross-build save"`, which writes `saves.bin` into the test's working
directory; ctest runs it as `fixture.saves.write` with `FIXTURES_SETUP saves_file`, and `fixture.saves.read` (the
reader game) with `FIXTURES_REQUIRED saves_file`. The written world holds two archetypes that differ only by
`kinematics::Body` (Review Focus 3) and `Crate.mood = calm`.

- [ ] **Step 1: Write the failing tests** (`saves_reader_test.cpp`, ending with `CHECK_INVARIANTS`):
  - `"a save from a build with one plugin less loads"` (row 7): `loaded()`; `thruster::Body` is in no archetype; the
    `bells::bell` machine is in `startedMachines` and in its first state.
  - `"a type the loading build does not know is dropped and reported"`: `kinematics::Body` and `lights::light` are in
    `droppedTypes` and `droppedMachines`; each entity keeps its other components.
  - `"archetypes that differ only by a dropped type merge in saved order"`: the rows of both land in one archetype, the
    first saved archetype's rows first.
  - `"a changed type is copied field by field by name"`: `weight` in `droppedFields`, `label` in `zeroedFields` and 0,
    `friend` in `zeroedFields` and the null entity, `owner` and `pair` equal, `mood` read by name as `Mood::calm`.
  - `"a field whose type changed refuses the load"` and `"a saved enum value with no name now refuses the load"`, from
    copies of `saves.bin` the test edits in memory, finding the bytes through `detail::SaveReader` (`Crate.pair.large`
    rewritten as `f32`; the value name `calm` changed to `cool`), each leaving `slotCount() == 0`.
  - `"a saved state that no longer exists refuses the load"`.
- [ ] **Step 2: Run** `./spur test -R 'fixture\.saves'` and see them fail.
- [ ] **Step 3: Implement** the conversion behind the "needs the tolerant load" refusal of Task 7, which goes away. The
  equal-layout path stays one copy per column: assert it in `saves_test.cpp` with a counter of converted columns that
  `restore` exposes only to tests (`detail::lastConvertedColumnCount()`), 0 for a same-build save and above 0 in the
  reader.
- [ ] **Step 4: Run `./spur test`.**
- [ ] **Step 5: Commit**

  ```bash
  git add engine docs CHANGELOG.md
  git commit -m "feat(app): load a save from another build by name, with a load report

  Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
  ```

### Task 9: The essentials rebuild their children index

**Files:**
- Modify: `plugins/essentials2d/native/src/plugin.cpp` and a new `plugins/essentials2d/native/src/rebuild.cpp`; the same
  in `essentials3d`; `docs/reference/cpp/transforms.md`
- Test: `plugins/essentials2d/native/tests/hierarchy.cpp` and its `essentials3d` twin. They need no save: an engine test
  game cannot turn the essentials on, and `World::image`/`World::restore` (Task 6) restore exactly what the save does
  for these types, with no observer, which is the case the rebuild exists for.

**Interfaces:**
- Produces: a system `rebuildHierarchy` in `app::RebuildDerived` that clears `detail::Hierarchy` and fills it from every
  `Parent` in row order, with `orderDirty = true`.

- [ ] **Step 1: Write the failing tests.** Each builds a hierarchy in a `World`/`Engine` pair with the plugin, runs one
  frame, restores `source.image()` into a fresh pair with the plugin installed, runs the target's first frame (the
  rebuild), and ends with `CHECK_INVARIANTS` and `checkHierarchy` on the target:
  `"a restored hierarchy passes checkHierarchy"`; `"a restored world propagates WorldTransform like the saved one"`
  (after two more frames in both pairs, every `WorldTransform` is equal); `"destroying a restored parent frees the same
  slots as the uninterrupted run"` (Review Focus 5: children parented in an order that is not their index order, the
  parent destroyed in both pairs and flushed, then four spawns in each; the spawned entities are equal).
- [ ] **Step 2: Run** `./spur test -R 'essentials'` and see them fail.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run `./spur test` and the Enxame command** (hashes unchanged).
- [ ] **Step 5: Commit**

  ```bash
  git add plugins docs
  git commit -m "feat(essentials): rebuild the children index in the rebuild phase

  Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
  ```

### Task 10: Save and restore from the C API and TS

**Files:**
- Modify: `engine/runtime/capi/include/oly/capi/engine_api.h`, `src/engine_api.cpp`,
  `engine/environments/web/clients/typescript/core/src/engine.ts`, `index.ts`, `docs/reference/c-api.md`, the TS engine
  guide, `docs/how-to/save-and-restore.md`, `docs/reference/limits.md` (no visual inspector on `web`, written in 2d
  terms: "the inspector is C++ only"), `CHANGELOG.md`
- Test: `engine/runtime/capi/tests/engine_api.cpp`, the TS engine tests against the fixture game's WASM module

**Interfaces:**
- Produces:
  ```c
  // The save stays owned by the engine until the next olyEngineSave or olyEngineDestroy.
  OLY_API uint32_t olyEngineSave(OlyEngine* engine);
  OLY_API const uint8_t* olyEngineSaveData(OlyEngine* engine);
  // Returns 1 when loaded; the report stays readable until the next olyEngineRestore or olyEngineDestroy.
  OLY_API int32_t olyEngineRestore(OlyEngine* engine, const uint8_t* bytes, uint32_t size);
  OLY_API const char* olyEngineLoadRefusal(OlyEngine* engine); // "" when loaded
  // list: 0 droppedTypes, 1 droppedFields, 2 zeroedFields, 3 droppedMachines, 4 startedMachines
  OLY_API uint32_t olyEngineLoadReportCount(OlyEngine* engine, uint32_t list);
  OLY_API const char* olyEngineLoadReportItem(OlyEngine* engine, uint32_t list, uint32_t index);
  ```
  ```ts
  save(): Uint8Array; // a copy
  restore(bytes: Uint8Array): LoadReport;
  interface LoadReport { readonly refusal: string; readonly droppedTypes: readonly string[]; readonly droppedFields:
    readonly string[]; readonly zeroedFields: readonly string[]; readonly droppedMachines: readonly string[];
    readonly startedMachines: readonly string[]; }
  ```

- [ ] **Step 1: Write the failing tests**: C API `"olyEngineSave and olyEngineRestore round-trip a world"` and `"a
  refused restore names the cause"`; TS `"engine.save and engine.restore round-trip a world"` (a second engine of the
  same module, restored before its first frame, sees the same components) and `"restore returns the refusal of a
  broken save"`.
- [ ] **Step 2: Run** `./spur test -R 'capi\.'` and `./spur games-test`; see them fail.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run `./spur test` and `./spur games-test`.**
- [ ] **Step 5: Commit** (`### Migration`).

  ```bash
  git add engine docs CHANGELOG.md
  git commit -m "feat(capi): save and restore from the C API and TypeScript

  Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
  ```

### Task 11: The Enxame keeps true state in the schema and rebuilds the rest

**Files:**
- Modify: `games/enxame/enxame.oly` (`MapSeed`), `games/enxame/plugins/waves/waves.oly` (`WaveClock`) and the waves
  plugin sources, `games/enxame/native/scenario.cpp` and `scenario.hpp` (`configureScenario`, `createWorld`),
  `games/enxame/native/headless.cpp`, `games/enxame/desktop/*.cpp`, a new `games/enxame/native/rebuild.cpp` (the
  rebuild systems), `games/enxame/native/systems.hpp`, `games/enxame/tests/unit.cpp`
- Modify: `templates/game/native/desktop/main.cpp` (its setup split the same way: configuration, then the new world)

**Interfaces:**
- Produces: `void configureScenario(ScenarioId, uint32_t size, oly::app::Engine&)`; `void createWorld(ScenarioId,
  uint32_t size, oly::app::Engine&)`; rebuild systems `rebuildMap` (from `game::MapSeed` and the `Turret` tiles),
  `rebuildFlowField` (after `rebuildMap`) and `rebuildBelts` (from `Assembler::belt`), registered by
  `configureScenario` for the scenarios that use them.

- [ ] **Step 1: The guard is already there.** `enxame.hash.S1`, `.S2`, `.S6`, `.S8` and `enxame.replay_determinism`
  hold the values recorded before plan 2c. Once `createWorld` stops building the map, the flow field and `Belts`, a
  missing or wrong rebuild changes a hash or trips an assert. No new test.
- [ ] **Step 2: Implement** the split, the two resources, the three rebuild systems, and `WaveClock` in the schema. A new
  world computes the map from a copy of the seed, hands the advanced state to `game::Random{...}`, and spawns with that
  map; `rebuildMap` draws it again from `MapSeed` and marks the turret tiles.
- [ ] **Step 3: Run the Enxame command**: `100% tests passed`, every `enxame.hash.*` and `enxame.replay_determinism`
  value unchanged. Run `./spur consumer-test` for the template.
- [ ] **Step 4: Commit**

  ```bash
  git add games templates
  git commit -m "refactor(enxame): keep true state in the schema and rebuild derived state

  Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
  ```

### Task 12: S4 runs, and its baseline is recorded

**Files:**
- Modify: `games/enxame/native/command_line.cpp`, `command_line.hpp`, `headless.cpp`, `scenario.cpp` (S4's row: S1's
  sizes, not blocked), `games/enxame/cmake/game.cmake`
- Create: `games/enxame/tests/check_save.cmake`, `games/enxame/native/workloads/s4_save.hpp`
- Create: `docs/reference/benchmarks/enxame/<commit7>-S4-<size>.json` (one per size) and the S4 row of the benchmarks
  page

**Interfaces:**
- Consumes: `Engine::save`, `Engine::restore` (Task 7), `configureScenario`, `createWorld` (Task 11).

- [ ] **Step 1: Replace the blocked test.** `enxame_expect_exit(blocked_s4 ...)` goes; new usage cases:
  `save_needs_save_at` (`--save` without `--save-at`: exit 64, "--save needs --save-at"),
  `restore_with_save_at` (`--restore` with `--save-at`: exit 64, "--restore and --save-at exclude each other"),
  `restore_missing_file` (exit 1, "cannot read").
- [ ] **Step 2: Write `check_save.cmake`** and register `enxame.save.S1` (`--scenario S1 --size 1000 --steps 120`, the
  arguments of `enxame.hash.S1`, so 180 frames with the warmup; split after frame 60; expected hash
  `0xa32813f53bc7a507`) and `enxame.save.S2` (`--scenario S2 --size 50000 --steps 120`, split after frame 60, expected
  `0xf66e1e60dd9ed320`). The script runs the straight run (its hash must equal the expected value), the run
  with `--save-at 60 --save <a>`, the run with `--restore <a> --resave <b>` (its hash must equal the expected value),
  and compares `<a>` and `<b>` byte for byte (`cmake -E compare_files`).
- [ ] **Step 3: Run** the Enxame command and see the new tests fail.
- [ ] **Step 4: Implement** the flags (a restored run starts its frame counter at the restored step count, and its first
  `frame` call takes the time of that frame) and `--scenario S4` (Decisions), with `S4Seed`, `S4Run` and `S4Sizes` in
  `s4_save.hpp`.
- [ ] **Step 5: Run the Enxame command**: `100% tests passed`.
- [ ] **Step 6: Record the baseline** (host, release build through the harness):

  Run: `sh games/enxame/compare/compare.sh --single HEAD S4`
  Expected: exit 0, `summary.md` with the medians of `horde.*` and `factory.*` for each S4 size. Copy each run's
  summary JSON to `docs/reference/benchmarks/enxame/<commit7>-S4-<size>.json` and add the S4 row (time and size, no
  ratio, "baseline: phase 0 cannot run S4") to the benchmarks page.
- [ ] **Step 7: Run the cost of the other scenarios** (recorded, not gated, rule 4):

  Run: `sh games/enxame/compare/compare.sh 5eec212 HEAD`
  Expected: exit 0; S4 listed as "one commit only"; the ratios go to the benchmarks page next to the phase 2a rows.
- [ ] **Step 8: Commit**

  ```bash
  git add games docs
  git commit -m "feat(enxame): run S4 and record its baseline

  Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
  ```

### Task 13: Close plan 2c

**Files:**
- Modify: `docs/explanation/architecture/decisions.md` (rows: the exact snapshot, the tolerant load, the rebuild phase,
  the engine's own schema; the internal/external id row already exists from 2a), `docs/reference/glossary.md`
  (snapshot, restore, load report, rebuild phase, `WorldImage`), `docs/reference/limits.md`, `CHANGELOG.md`
- Modify: `docs/superpowers/specs/2026-11-27-phase2-reflection-plugins-design.md`: none; the split lives in this plan's
  "Decisions", and plan 2d reads it.

- [ ] **Step 1: Search for stale text**

  Run: `git grep -n -e "detail::HasChildren" -e "needs stable ids" -e "app::.*refused" -e "S4.*blocked" -- docs engine plugins games templates CHANGELOG.md`
  Expected: no line outside `docs/superpowers/`.
- [ ] **Step 2: Run every suite**: `./spur test`, `./spur games-test`, `./spur native-games-test`, `./spur windows-test`,
  `./spur consumer-test`, the Enxame command and the format check, each to its expected end.
- [ ] **Step 3: Commit**

  ```bash
  git add docs CHANGELOG.md
  git commit -m "docs: record the save, the tolerant load and the rebuild phase

  Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
  ```
