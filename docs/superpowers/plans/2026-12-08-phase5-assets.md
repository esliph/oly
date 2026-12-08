# Phase 5 — assets and services Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A game loads data that is not code (an atlas, the chunks of a map) in the background without a step spike, sees
a changed file without a restart, and a plugin can offer a named implementation of an engine role that the game chooses.

**Architecture:** A new runtime module `assets` (depends on `ecs`, `core`) holds a POD `Handle<T>`, the `AssetSource`
role, two sources (file, memory), loaders, the `Assets<T>` stores and the `AssetServer`, which owns its loader threads.
The `Engine` owns one server, reachable as `Res<AssetServer>`, applies finished loads at one point at the start of each
fixed step, and applies leases (`Commands::acquire`/`release`) at each phase flush. Services are a registry in `app`:
providers by name per role, resolved once. The `.oly` gains `asset` declarations and `handle<T>` fields; the save
(format 3) carries a table of live assets and rewrites handle fields through it. The Enxame streams chunks from region
files through the server; its simulation does not read them.

**Tech Stack:** C++20, doctest, CMake, Docker through `./spur`; SDL3 (BMP loader, already linked natively); TypeScript.

**Spec:** `docs/superpowers/specs/2026-12-08-phase5-assets-design.md` (called *the design*). Read it before any task.
Background: the roadmap `docs/superpowers/specs/2026-11-24-aaa-roadmap-design.md` (row 10, rules 1, 4, 5, 7) and phase 2's
design `docs/superpowers/specs/2026-11-27-phase2-reflection-plugins-design.md` §7.

## Decisions this plan adds to the design

**[author decision]** unless marked otherwise. The names are the builder's (design §9); these are the ones every task uses.

- **Module.** `engine/runtime/assets/`, target `oly_assets`, namespace `oly::assets`, `oly_add_module(NAME assets DEPENDS
  ecs core)`. `app` adds `assets` to its `DEPENDS`. No file of `table`, `archetype`, `query*`, `command_buffer` or `world`
  changes in this phase: leases do not go through `ecs::CommandBuffer` (below). If a task finds it must change one, it
  runs `spec-conformance-reviewer` and `perf-reviewer` (`CLAUDE.md`).
- **Handle.** `struct UntypedHandle { uint32_t slot = 0; uint32_t generation = 0; }` and
  `template <class T> struct Handle { UntypedHandle untyped; }`; both 8 bytes, alignment 4, trivially copyable. A
  generation is never 0, so `{0, 0}` is the null handle. `Handle<T>` compiles with an incomplete `T`.
- **Leases do not enter the ECS command buffer.** `Commands::acquire`/`release` write a per-system `std::vector<assets::LeaseChange>`
  (`struct LeaseChange { UntypedHandle handle; int32_t delta; }`), appended in dispatch order at the phase's end like
  `systemEvents_`, and handed to `AssetServer::applyLeases` at the phase's flush. `load` stages its `+1` in the same
  pending list. `applyLeases` applies every `+1` before every `-1`, so a count never dips below 0 for a valid sequence;
  a count below 0 after the batch is an `OLY_ASSERT` naming the path and the handle. Counts are sums, so the result does
  not depend on order inside the batch, and freeing is decided only at the apply point.
- **Slots are assigned on the calling thread, never on a loader thread.** `load` needs `Res<AssetServer>` (a write), so
  two systems that load are ordered by the conflict graph and slots follow the dispatch order. A dependency is not given a
  handle on the loader thread: the loader names it (`LoadContext::dependOn<D>(path)` returns its index), and the apply
  point creates the handles in (parent slot, index) order. Read one with `AssetServer::dependency<D>(handle, index)`.
- **Free slots are reused lowest first**, like phase 4's archetype ids, so the slot a path gets depends only on the
  sequence of loads and frees.
- **The asset event is a list, not an engine event.** The generated `declareSchema` asserts that the `Engine` declares no
  event before it **[fact]** (`engine/schema/codegen/src/cpp_emitter.cpp:673`), so the engine cannot declare one in its
  constructor. `AssetServer::events()` holds the `AssetEvent { UntypedHandle handle; AssetEventKind kind; }` of the last
  apply point (`Loaded`, `Failed`, `Modified`, `DependencyModified`), read through `Res<const AssetServer>` until the next
  apply point, as Bevy's `Messages`.
- **A loader reads through its context, not a byte span.** The design says a loader receives the bytes. A chunk lives
  inside a region file, so a path may carry a label, `regions/r.0.0.region#12.7`, and the loader reads the range it needs:
  `LoadContext::read(offset, size, bytes)`, `readAll(bytes)`, `label()`. The extension of the file part picks the loader.
  Hot reload watches the file part.
- **Providers of the asset source.** The `Engine` constructor provides `"file"` (`FileSource` rooted at
  `EngineConfig::assetRoot`) on native builds only (`#if !defined(__EMSCRIPTEN__)`). `MemorySource` is engine code that a
  test or a game provides itself under `"memory"`; on native that makes two providers, so the test chooses, which is the
  design's "more than one" test.
- **Loader threads.** `EngineConfig::assetLoaderThreads = 1`. 0 runs every load on the main thread inside the apply point;
  under Emscripten without `__EMSCRIPTEN_PTHREADS__` the value is forced to 0. Threads start on the first load, so an
  `Engine` that loads nothing starts none.
- **Configuration.** `EngineConfig` gains `uint32_t assetLoaderThreads = 1`, `bool deterministicAssets = false`,
  `uint32_t assetPollMilliseconds = 250` (0 turns hot reload off) and `std::string assetRoot = "assets"`. The C API's
  engine creation keeps the defaults (no asset calls in the C API, design §6.5).
- **Saved lease counts.** A lease is an *owner lease* (a `load` or `acquire`) or a *dependency lease* (held by a parent
  asset). The save's table holds every live asset with its owner count only; a restored parent takes its dependency leases
  again when it reloads, and a dependency path already in the table returns its restored handle.
- **Saved handle encoding.** A handle field is written as `{table index + 1, 0}`; the null handle and a stale handle are
  written as `{0, 0}`. The `assets` section goes after `engine` and before `resources`, so resources and components are
  rewritten after the table is read. A build reads versions 1, 2 and 3 and writes 3.
- **Schema spelling.** `asset Atlas` (no `;`: no declaration of the grammar ends with one, like `tag Enemy`) and a field
  type `handle<Atlas>` (also `handle<plugin::Atlas>`, and as an array element). `<` and `>` become tokens. A handle field
  is 8 bytes, alignment 4. The generator emits, for an asset type, a forward declaration `struct Atlas;` in its namespace
  and its `core::Identity` specialization; the game writes the struct. `core::FieldType::Handle = 13`,
  `core::DescriptorKind::Asset = 6`, `OLY_FIELD_HANDLE 13u`, `OLY_DESCRIPTOR_ASSET 6u`.
- **The Enxame has no `Spurfile` of its own** **[fact]** (`games/enxame/oly` runs `tools/oly/Spurfile`). The region files,
  tileset and atlas are written by the Enxame binary, `--write-assets <dir>`, which the game's CMake runs once after the
  build into `<build>/assets` (a stamp file makes it run only when the writer changes). S7 and the playable game read
  `--assets <dir>`, default `<executable dir>/assets`.
- **The Enxame's asset files.** A region is 16 × 16 chunks: 4 × 4 region files `r.<rx>.<ry>.region` for the 2048 × 2048
  map. Region layout: magic `ENXR`, `u32` version 1, `u32` chunks per side (16), then 256 entries of `u32` offset and `u32`
  size (row-major), then the payloads. A chunk payload: 32 × 32 tiles of four `u16` (terrain, overlay, variant, flags),
  row-major, then `u32` deposit count and per deposit four `u16` (x, y, kind, amount). `enxame.tileset`: magic `ENXT`,
  `u32` terrain count, one `u16` sprite index per terrain, then the atlas path as a `u32` length and bytes (its dependency).
  `enxame.atlas`: magic `ENXA`, `u32` sprite count, per sprite `u16` x, y, width, height, then the bytes of a BMP to the
  end. A chunk depends on the tileset, the tileset on the atlas.
- **S7's shape.** Seed 7, size 10 000 (S1's horde, S1's map and parameters), camera on the closed path of tiles
  (256, 256) → (1792, 256) → (1792, 1792) → (256, 1792) → (256, 256) of the 2048 × 2048 map at 4 tiles per step: 1536 steps
  per lap. Radius 3 chunks (the 7 × 7 square around the camera's chunk). Resident segment: 1 lap, every chunk within the
  radius of any point of the path loaded before the clock starts and none released. Streaming segment: 2 laps from a
  state with no chunk held. Run `{0, 4608}`. A chunk is ~8.2 KiB, 49 resident ≈ 400 KiB.
- **What S7 records.** Per segment: step p50, p99, max. Streaming: `residentBytes` and live chunk count after each lap.
  Plus `ratio = streaming.max / resident.p99`. The gate's bounds (design §6.7) are set in Task 2 from the baseline:
  they are **[measured]** (`docs/reference/benchmarks/enxame/README.md`, "Baseline with the naive loader"): `ratio`
  median of 10 repetitions at most 4.5 for the asset run (naive medians 6.89 on default threads, 15.41 on 8; the largest
  no-spike `max / p99` was 3.76), live chunk count equal after both laps (49 and 49 in 20 of 20 naive runs) and resident
  bytes of lap 2 within 5 % of lap 1 (the naive loader grew at most 1.80 %). A chunk's decode also builds its openness
  lookup (radius 16), so the weight is the same for any loader.

## Global Constraints

- Roadmap rule 1: no chunk, tile, camera or 2D notion in `engine/runtime/assets`, `core`, `ecs`, `app`. The server knows
  paths, bytes, types and dependencies only.
- A component holding a `Handle<T>` stays trivially copyable (`static_assert` in `handle.hpp`).
- An asset becoming ready never changes the `World`: `Assets<T>` and the server have no stable id, so they are not hashed
  or saved. `enxame.hash.*`, `enxame.waves.*` and `enxame.save.*` keep their values on 1 and 8 threads.
- Which provider of a service is used never depends on install order: one provider is used; more than one needs
  `chooseService`, or resolution stops with `OLY_ASSERT` naming the role and every provider.
- A role resolves at the first `frame`, at the first `load`, or at a `restore` whose save holds assets, whichever is first;
  after that `provideService` and `chooseService` for it are `OLY_ASSERT`.
- A `load` with no asset source stops on `OLY_ASSERT` naming the path; nothing else needs a source.
- The apply point runs once per fixed step, paused steps included, before the first phase's systems and after
  `runDueSchedule`. It is the only writer of `Assets<T>` outside systems.
- Deterministic mode (`EngineConfig::deterministicAssets`): the apply point of step N+1 waits for every load requested up
  to the end of step N, dependencies requested by that apply point excluded.
- `OLY_ASSERT` messages name the operation, the path or handle (`slot:generation`) and the type.
- Public API changes update `docs/` and `CHANGELOG.md` `## Unreleased` in the same commit
  (`docs/reference/contributor/docs-style.md`); new terms go in `docs/reference/glossary.md` (asset, asset source, handle,
  lease, loader, apply point, service, role, provider).
- New tests go through the `add-test-case` skill.
- S1–S6, S8 and S8w workloads stay frozen (roadmap rule 7). S7's workload is frozen at Task 1.
- Code style: `docs/reference/contributor/code-style.md`; `./spur format <files>`. Blank lines separate steps; tests are
  Arrange, Act, Assert; comments only for a reason or a non-local contract.

## Review Focus

1. **A release in the step of its load.** The count returns to 0 before the bytes arrive: the result must be dropped
   when it arrives (its generation is old), the slot freed once, and a later `load` of the path gets a new handle. Test
   in Task 5.
2. **A stale handle after slot reuse.** Free path A, load path B into the same slot: A's old handle reads `nullptr` and
   `NotLoaded`, never B's data. Test in Task 5.
3. **The `Engine` destroyed with loads in flight.** The destructor stops and joins the loader threads before the stores
   die; ASan and TSan stay clean. Test in Task 6.
4. **A reload whose new bytes fail.** The old data stays behind the handle, the state stays `Loaded`, a `Failed` event
   and the error are reported, and a later good write reloads. Test in Task 8.
5. **A restore whose asset file is missing.** The save loads, `LoadReport::failedAssets` names the path, the handle
   fields point to a `Failed` slot, nothing crashes. Test in Task 10.

---

### Task 1: S7 with a naive loader, and the Enxame's asset files

This commit changes no engine file: it is S7's baseline (roadmap rule 5, design §6.7 step 1).

**Files:**
- Create: `games/enxame/native/workloads/s7_streaming.hpp` (frozen constants of S7, as in the decisions)
- Create: `games/enxame/core/chunk_format.hpp`, `games/enxame/core/chunk_format.cpp` (region, chunk, tileset and atlas
  layouts; encode and decode; no I/O)
- Create: `games/enxame/native/asset_writer.cpp`, `games/enxame/native/asset_writer.hpp` (`--write-assets`)
- Create: `games/enxame/native/streaming.cpp`, `games/enxame/native/streaming.hpp` (camera path, chunk set near the
  camera, the naive store)
- Modify: `games/enxame/native/scenario.cpp` (S7 row: `{"S7", S7Sizes, S7Seed, S7Run, ""}`; configure and create)
- Modify: `games/enxame/native/command_line.hpp/.cpp` (`--write-assets <dir>`, `--assets <dir>`)
- Modify: `games/enxame/native/headless.cpp` (segments, laps, JSON)
- Modify: `games/enxame/cmake/game.cmake` (write the assets after the build; tests)
- Modify: `games/enxame/tests/unit.cpp`
- Modify: `docs/reference/benchmarks/enxame/README.md` (S7's definition)

**Interfaces:**
- Produces: `enxame::ChunkCoordinate { int32_t x; int32_t y; }`; `std::vector<ChunkCoordinate>
  chunksNear(float cameraX, float cameraY, float tileSize, uint32_t radius)` (sorted by y, then x, clipped to the map);
  `CameraPath::positionAt(uint32_t step) -> std::pair<float, float>`; `decodeChunk(std::span<const std::byte>) ->
  std::optional<ChunkData>` with `ChunkData { std::vector<uint16_t> layers; std::vector<Deposit> deposits; }`;
  `regionPath(ChunkCoordinate) -> std::string` and `regionEntry(ChunkCoordinate) -> uint32_t`; `writeAssets(const
  std::filesystem::path& directory, uint64_t seed) -> bool`.

- [ ] **Step 1: Write the failing unit tests** in `games/enxame/tests/unit.cpp`:

```cpp
TEST_CASE("chunksNear clips to the map and keeps row order") {
  const std::vector<enxame::ChunkCoordinate> chunks = enxame::chunksNear(0.0f, 0.0f, 1.0f, 3);

  CHECK(chunks.size() == 16);
  CHECK(chunks.front().x == 0);
  CHECK(chunks.back().y == 3);
}

TEST_CASE("a chunk survives encode and decode") {
  const enxame::ChunkData chunk = enxame::generateChunk(7, {12, 5});

  const std::optional<enxame::ChunkData> decoded = enxame::decodeChunk(enxame::encodeChunk(chunk));

  REQUIRE(decoded.has_value());
  CHECK(decoded->layers == chunk.layers);
  CHECK(decoded->deposits.size() == chunk.deposits.size());
}

TEST_CASE("the camera path closes after one lap") {
  const enxame::CameraPath path;

  CHECK(path.positionAt(0) == path.positionAt(enxame::workloads::S7StepsPerLap));
}
```

  Also: `decodeChunk` of a truncated payload returns `std::nullopt`; the terrain layer of `generateChunk` equals
  `TileMap::generate(2048, 2048, ...)`'s blocked flag for the same tiles (the files hold the seed's map).

- [ ] **Step 2: Run them and see them fail.**
  `./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'`. Expected: build errors.

- [ ] **Step 3: Implement** the format, the writer, the camera path and `chunksNear`. The naive store is a game
  resource (no `.oly` entry) `NaiveChunkStore` holding `std::map<std::pair<int32_t, int32_t>, ChunkData>` and one open
  `FILE*` per region. The system `streamChunksNaive(Res<const oly::camera2d::Camera>, Res<NaiveChunkStore>)` runs in
  `UpdateBefore` after `moveCameraOnPath`: it reads each new chunk's index entry and payload with `fseek`/`fread`
  inside the step, decodes it, and erases chunks that left the radius. In the resident segment it erases nothing; at the
  segment change it clears the store. S7 registers the horde systems of S1 at size 10 000 beside them.

- [ ] **Step 4: Measure in the harness.** `headless.cpp` splits `stepNanoseconds` by segment and writes
  `"segments": {"resident": {"p50", "p99", "max"}, "streaming": {"p50", "p99", "max", "residentBytesAfterLap": [a, b],
  "liveChunksAfterLap": [x, y]}}, "ratio": <streaming.max / resident.p99>`.

- [ ] **Step 5: CMake.** A custom command after the `enxame` target runs `enxame --write-assets <build>/assets`
  (output: `<build>/assets/stamp`, depends on the writer's sources). Tests:
  `enxame_check_run(S7 S7 on --headless --scenario S7 --size 10000 --steps 120 --commit test)`, and a check that the run
  at `--steps 3072` reports `liveChunksAfterLap` with two equal values.

- [ ] **Step 6: Run the Enxame tests.** Same command as Step 2. Expected: all pass; `enxame.hash.*`, `enxame.waves.*`,
  `enxame.save.*` unchanged.

- [ ] **Step 7: Commit.** `feat(enxame): add S7 with a naive chunk loader, before the asset server`.

### Task 2: S7's baseline and the gate's bounds

**Files:**
- Modify: `docs/reference/benchmarks/enxame/README.md` (phase 5 section)
- Create: `docs/reference/benchmarks/enxame/<commit7>-S7-10000.json`, `…-threads8-S7-10000.json`
- Modify: `docs/superpowers/plans/2026-12-08-phase5-assets.md` (this file: the bounds in the decisions)

- [ ] **Step 1: Run the baseline.** `sh games/enxame/compare/compare.sh --single <Task 1 commit> S7`, then again with
  `ENXAME_THREADS=8`. Expected: a spike: `ratio` of the naive run well above 1.
- [ ] **Step 2: If no spike shows** (ratio under 2), raise the chunk weight (the design's risk table): add layers or
  deposits in `s7_streaming.hpp` and the format, amend Task 1's commit, and run again. Record why.
- [ ] **Step 3: Set the bounds.** Write the measured ratios, p99s and resident bytes in the README, and replace the
  **[hypothesis]** bounds of this plan with numbers drawn from them (spike ratio for the asset run; memory tolerance).
- [ ] **Step 4: Commit.** `docs(benchmarks): record the S7 baseline with the naive loader`.

### Task 3: Services

**Files:**
- Create: `engine/runtime/app/include/oly/app/service.hpp`, `engine/runtime/app/src/service.cpp`
- Modify: `engine/runtime/app/include/oly/app/engine.hpp` (registry member, three calls), `engine/runtime/app/src/engine.cpp`
  (resolve every role in `closeRegistration`)
- Test: `engine/runtime/app/tests/services.cpp`, `engine/runtime/app/tests/contract_death.cpp`
- Docs: `docs/reference/cpp/engine-and-systems.md` (services), `docs/explanation/plugins.md` (a plugin provides a role),
  glossary, `CHANGELOG.md`

**Interfaces:**
- Produces, on `Engine`:
  - `template <class Role> void provideService(std::string_view provider, std::unique_ptr<Role> implementation);`
  - `template <class Role> void chooseService(std::string_view provider);`
  - `template <class Role> Role* service();` resolves on first call; `nullptr` when the role has no provider.
  - World resource `template <class Role> struct Service { Role* implementation; std::string_view provider; }`, inserted at
    resolution, read as `Res<const Service<Role>>` or `Res<Service<Role>>`.
- `detail::ServiceRegistry` keyed by `ServiceKey` (dense per type, like `pluginKey`), each role keeping its name
  (`core::typeName<Role>()`), providers in call order, the chosen name and a resolved flag.

- [ ] **Step 1: Write the failing tests.**

```cpp
TEST_CASE("one provider is used without a choice") {
  oly::ecs::World world;
  oly::app::Engine engine(world);
  engine.provideService<Greeter>("plain", std::make_unique<PlainGreeter>());

  Greeter* greeter = engine.service<Greeter>();

  REQUIRE(greeter != nullptr);
  CHECK(world.resource<oly::app::Service<Greeter>>().provider == "plain");
}

TEST_CASE("the chosen provider wins whatever the install order") {
  oly::ecs::World world;
  oly::app::Engine engine(world);
  engine.provideService<Greeter>("loud", std::make_unique<LoudGreeter>());
  engine.provideService<Greeter>("plain", std::make_unique<PlainGreeter>());
  engine.chooseService<Greeter>("plain");

  engine.frame(0.0);

  CHECK(world.resource<oly::app::Service<Greeter>>().provider == "plain");
}
```

  Also: a role with no provider resolves to `nullptr` and inserts no resource; two plugins that each provide `Greeter` in
  `install`, with the game's choice made after both, resolve to the choice in both install orders; a system with
  `Res<const Service<Greeter>>` runs and reads it. Death cases: two providers and no choice at the first `frame`
  (message names `Greeter`, `loud` and `plain`); `chooseService` naming an absent provider; `provideService` with a name
  already provided; `provideService` and `chooseService` after resolution.
- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^app\.'`. Expected: build errors on `provideService`.
- [ ] **Step 3: Implement** the registry and the three calls; `closeRegistration` resolves every role before it
  resolves system parameters, so `Res<Service<Role>>` finds its resource.
- [ ] **Step 4: Run the tests.** `./spur test`. Expected: all pass.
- [ ] **Step 5: Commit.** `feat(app): add services, named providers of a role chosen by the game`.

### Task 4: The assets module, handles and sources

**Files:**
- Create: `engine/runtime/assets/CMakeLists.txt`; `include/oly/assets/handle.hpp`, `include/oly/assets/source.hpp`,
  `include/oly/assets/memory_source.hpp`, `include/oly/assets/file_source.hpp`; `src/memory_source.cpp`,
  `src/file_source.cpp`; `tests/CMakeLists.txt`, `tests/sources.cpp`
- Modify: `engine/runtime/CMakeLists.txt` (`add_subdirectory(assets)` after `ecs`), `engine/runtime/app/CMakeLists.txt`
  (`DEPENDS input ecs assets core`), `tools/check_boundaries.py` only if it lists modules
- Docs: `docs/reference/cpp/assets.md` (new: handles and sources), `docs/README.md` index, glossary, `CHANGELOG.md`

**Interfaces:**
- Produces:
  - `UntypedHandle`, `Handle<T>` (decisions), `bool isNull() const noexcept`, `==`, and
    `template <class T> Handle<T> typed(UntypedHandle)`.
  - `enum class LoadState : uint8_t { NotLoaded, Loading, Loaded, Failed };`
  - `class AssetSource { public: static constexpr uint64_t WholeFile = UINT64_MAX; virtual ~AssetSource() = default;
    virtual bool read(std::string_view path, uint64_t offset, uint64_t size, std::vector<std::byte>& bytes, std::string& error) = 0;
    virtual std::optional<uint64_t> modificationStamp(std::string_view path) = 0; };` Thread-safe: loader threads call it.
    `read` replaces `bytes`; a range past the end is an error.
  - `class MemorySource final : public AssetSource` with `void write(std::string path, std::vector<std::byte> bytes)`
    (bumps the path's stamp) and `void remove(std::string_view path)`; a mutex inside.
  - `class FileSource final : public AssetSource` with `explicit FileSource(std::filesystem::path root)`; the stamp is
    the file's last write time. Native only: the header and source are compiled out under `__EMSCRIPTEN__`.

- [ ] **Step 1: Write the failing tests** in `tests/sources.cpp`:

```cpp
TEST_CASE("a handle stays a plain value") {
  static_assert(std::is_trivially_copyable_v<oly::assets::Handle<struct Opaque>>);
  static_assert(sizeof(oly::assets::Handle<struct Opaque>) == 8 && alignof(oly::assets::Handle<struct Opaque>) == 4);

  CHECK(oly::assets::Handle<struct Opaque>{}.isNull());
}

TEST_CASE("the memory source reads a range and bumps the stamp on write") {
  oly::assets::MemorySource source;
  source.write("a.txt", bytesOf("hello"));
  const std::optional<uint64_t> before = source.modificationStamp("a.txt");
  std::vector<std::byte> bytes;
  std::string error;

  const bool read = source.read("a.txt", 1, 3, bytes, error);
  source.write("a.txt", bytesOf("world"));

  CHECK(read);
  CHECK(bytes == bytesOf("ell"));
  CHECK(source.modificationStamp("a.txt") != before);
}
```

  Also: a missing path fails with an error naming it and has no stamp; a range past the end fails; on native,
  `FileSource` reads a file it is given under a temporary root and its stamp changes after a rewrite with a later time
  (`std::filesystem::last_write_time` set explicitly, not a sleep).
- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^assets\.'`. Expected: no such tests (module missing).
- [ ] **Step 3: Implement** the module and the two sources.
- [ ] **Step 4: Run the tests.** `./spur test`, then `./spur games-test` (web builds the module; the file source is out).
  Expected: all pass.
- [ ] **Step 5: Commit.** `feat(assets): add the assets module with handles and the asset source role`.

### Task 5: The asset server: loads, stores, leases, the apply point

The server is tested alone here, with a `World` and a `MemorySource`, calling `applyLeases` and `update` by hand.

**Files:**
- Create: `engine/runtime/assets/include/oly/assets/server.hpp`, `include/oly/assets/store.hpp` (`Assets<T>`),
  `include/oly/assets/loader.hpp` (`LoadContext`, `Loader<T>`), `src/server.cpp`, `src/loader_threads.cpp`
- Test: `engine/runtime/assets/tests/server.cpp`, `engine/runtime/assets/tests/contract_death.cpp`
- Docs: `docs/reference/cpp/assets.md` (server, stores, leases, states), `docs/explanation/assets.md` (new: why POD handles
  and explicit leases, the apply point, deterministic mode), `CHANGELOG.md`

**Interfaces:**
- Consumes: Task 4's handles and `AssetSource`.
- Produces:
  - `struct AssetServerConfig { uint32_t loaderThreads = 1; bool deterministic = false; uint32_t pollMilliseconds = 250; };`
  - `class AssetServer { public: AssetServer(ecs::World& world, AssetServerConfig config, std::function<AssetSource*()> resolveSource); ~AssetServer(); … }`
    with:
    - `template <class T> void registerLoader(std::string_view extension, Loader<T> loader);` inserts `Assets<T>` into the
      `World`; `T` needs a `core::Identity` (its stable id is the asset type's). An extension registered twice, or a
      registration after the first load, is an `OLY_ASSERT`.
    - `template <class T> Handle<T> load(std::string_view path);` (a known path returns its handle; stages `+1`).
    - `void acquire(UntypedHandle handle); void release(UntypedHandle handle);` stage `±1` for code outside systems.
    - `void applyLeases(std::span<const LeaseChange> changes);` applies the staged list, then `changes`.
    - `void update();` the apply point.
    - `LoadState state(UntypedHandle) const; LoadState stateWithDependencies(UntypedHandle) const;
      std::string_view path(UntypedHandle) const; std::string_view error(UntypedHandle) const;
      uint32_t leaseCount(UntypedHandle) const; uint32_t liveAssetCount() const;
      std::span<const AssetEvent> events() const;`
  - `template <class T> using Loader = bool (*)(LoadContext& context, T& asset);` `T` default constructible. A loader
    reports failure with `context.fail(std::string message)` and `return false`.
  - `class LoadContext { std::string_view path() const; std::string_view label() const; bool read(uint64_t offset, uint64_t size, std::vector<std::byte>& bytes); bool readAll(std::vector<std::byte>& bytes); template <class D> uint32_t dependOn(std::string_view path); void fail(std::string message); };`
  - `template <class T> class Assets { const T* get(Handle<T>) const noexcept; T* get(Handle<T>) noexcept; };` `nullptr`
    unless the slot is `Loaded` and the generation matches.

- [ ] **Step 1: Write the failing tests** in `tests/server.cpp`. A fixture builds a `World`, a `MemorySource` and an
  `AssetServer` with `deterministic = true`, and registers a `Text` loader (`std::string` of the bytes) for `.txt`;
  `fixture.step()` calls `applyLeases({})` then `update()`; `loadReady(path)` loads and steps until `Loaded`;
  `stepUntilIdle()` steps until no load is in flight.

```cpp
TEST_CASE("a load is ready at the apply point after the one that saw it") {
  ServerFixture fixture;
  fixture.source.write("a.txt", bytesOf("alpha"));

  const oly::assets::Handle<Text> handle = fixture.server.load<Text>("a.txt");
  fixture.step();
  const oly::assets::LoadState afterFirst = fixture.server.state(handle.untyped);
  fixture.step();

  CHECK(afterFirst == oly::assets::LoadState::Loading);
  CHECK(fixture.world.resource<oly::assets::Assets<Text>>().get(handle)->value == "alpha");
}

TEST_CASE("a stale handle never reads the asset that reuses its slot") {
  ServerFixture fixture;
  fixture.source.write("a.txt", bytesOf("alpha"));
  fixture.source.write("b.txt", bytesOf("beta"));
  const oly::assets::Handle<Text> first = fixture.loadReady("a.txt");
  fixture.server.release(first.untyped);
  fixture.step();

  const oly::assets::Handle<Text> second = fixture.loadReady("b.txt");

  CHECK(second.untyped.slot == first.untyped.slot);
  CHECK(fixture.world.resource<oly::assets::Assets<Text>>().get(first) == nullptr);
  CHECK(fixture.server.state(first.untyped) == oly::assets::LoadState::NotLoaded);
}
```

  Also (each its own `TEST_CASE`): two loads of one path return one handle with count 2, and one release keeps it
  loaded; a release in the step of its load drops the arriving result, frees the slot once, and a new load of the path
  gets a new generation (Review Focus 1); `applyLeases` with a `-1` and a `+1` of one handle in the same batch, in either
  order, leaves the count unchanged; a missing file gives `Failed` with the source's error and a `Failed` event; a
  loader that calls `fail` gives `Failed` with its message; `loaderThreads = 0` loads inside `update`; the same sequence of
  loads and releases gives the same slots and generations with 0, 1 and 4 loader threads; destroying the server with 100
  loads in flight joins its threads (ASan clean). Death cases: a load of an extension with no loader for `T`; a load
  with no source (`resolveSource` returns `nullptr`); a release below 0 at `applyLeases` (message names the path); a
  release of a stale handle.
- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^assets\.'`. Expected: build errors on `AssetServer`.
- [ ] **Step 3: Implement.** Per slot: path, type, generation, owner and dependency counts, state, error, a type-erased
  `void*` to the data in `Assets<T>`. Loader threads take requests from a queue under a mutex and push results
  (`slot`, `generation`, data or error, dependency paths) to a finished queue. `update`, in order: clear `events()`; in
  deterministic mode wait until every request made before this call has a result; drain the finished queue (a result
  whose generation is not the slot's is destroyed); free every slot whose two counts are 0 (destroy the data, bump the
  generation, drop the path, push the slot to the free list, lowest reused first). `stateWithDependencies` walks the
  dependency lists with a visited set (a cycle reads as its members' own states).
- [ ] **Step 4: Run the tests.** `./spur test`, `./spur tsan-test`. Expected: all pass.
- [ ] **Step 5: Commit.** `feat(assets): add the asset server with leases and a single apply point`.

### Task 6: The engine owns the server

**Files:**
- Modify: `engine/runtime/app/include/oly/app/engine.hpp` (`EngineConfig` fields; `assets::AssetServer& assets()`;
  `std::unique_ptr<assets::AssetServer> assets_` declared so it is destroyed before the plugins and the `World`'s
  resources are touched), `engine/runtime/app/src/engine.cpp` (construct; provide `"file"` on native; apply point in
  `runFixedStep`; `applyLeases` in the phase flush), `engine/runtime/app/include/oly/app/system_parameters.hpp`
  (`Commands::acquire`/`release`; `EngineControls` finds the server for `Res<AssetServer>`)
- Test: `engine/runtime/app/tests/assets.cpp`, `engine/runtime/app/tests/contract_death.cpp`
- Docs: `docs/reference/cpp/engine-and-systems.md` (config fields, `Commands`), `docs/reference/cpp/assets.md`,
  `docs/explanation/the-loop.md` (where the apply point sits), `CHANGELOG.md`

**Interfaces:**
- Consumes: Task 3's `service<assets::AssetSource>()` as the server's `resolveSource`; Task 5's server.
- Produces: `Engine::assets()`; `Commands::acquire(assets::UntypedHandle)`, `release(assets::UntypedHandle)` and their
  `Handle<T>` overloads; `Res<assets::AssetServer>` and `Res<const assets::AssetServer>` in systems (declared accesses).

- [ ] **Step 1: Write the failing tests** in `app/tests/assets.cpp`, with an `Engine` in deterministic mode that
  provides and chooses `"memory"`:

```cpp
TEST_CASE("a handle loaded in step N is loaded when step N + 2 starts") {
  AssetEngineFixture fixture;
  fixture.source->write("a.txt", bytesOf("alpha"));
  fixture.addSystem<&loadOnFirstStep>(oly::app::Update{}, "loadOnFirstStep");

  fixture.runSteps(3);

  CHECK(fixture.recordedStates() == std::vector{LoadState::Loading, LoadState::Loading, LoadState::Loaded});
}
```

  Also: a system with `Commands` that releases a handle frees it at the next apply point, and an `acquire` in the same
  phase keeps it; the apply point runs on a paused step; with both `"file"` and `"memory"` provided and no choice, the
  first `load` stops (death case naming both); a native `Engine` with no extra provider loads from `"file"` under
  `assetRoot`; a component `Sprite { Handle<Text> text; }` is spawned, moved between archetypes and hashed: the `World`
  hash after 10 steps is equal on 1 and 8 threads and equal to a run where the load's file is absent (an asset becoming
  ready does not change the `World`); the `Engine` destroyed with loads in flight is ASan and TSan clean (Review Focus 3);
  two systems that both take `Res<AssetServer>` in one phase are ordered, not parallel.
- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^app\.'`. Expected: build errors on `assets()`.
- [ ] **Step 3: Implement.** The apply point is `assets_->update()` in `runFixedStep` after `runDueSchedule` and before
  the phase loop; each phase's `appendPhaseOutput` appends the systems' lease lists in dispatch order, and the flush calls
  `applyLeases` after the command buffer is applied. Force `assetLoaderThreads` to 0 on single-threaded web.
- [ ] **Step 4: Run the tests.** `./spur test`, `./spur tsan-test`, `./spur games-test`. Expected: all pass, every
  existing test unchanged.
- [ ] **Step 5: Commit.** `feat(app): own an asset server, apply loads once per step and leases at the flush`.

### Task 7: Dependencies

**Files:**
- Modify: `engine/runtime/assets/include/oly/assets/server.hpp`, `src/server.cpp`
- Test: `engine/runtime/assets/tests/dependencies.cpp`
- Docs: `docs/reference/cpp/assets.md` (dependencies), `CHANGELOG.md`

**Interfaces:**
- Produces: `template <class D, class T> Handle<D> AssetServer::dependency(Handle<T> parent, uint32_t index) const;`
  (`OLY_ASSERT` when `index` is out of range or the dependency is not a `D`).

- [ ] **Step 1: Write the failing tests.** A `Chain` loader whose file names the next path (`c.chain` → `b.chain` →
  `a.txt`):

```cpp
TEST_CASE("a parent is loaded with its dependencies only when the whole chain is") {
  ServerFixture fixture;
  fixture.writeChain();

  const oly::assets::Handle<Chain> head = fixture.server.load<Chain>("c.chain");
  fixture.step();
  fixture.step();
  const oly::assets::LoadState middle = fixture.server.stateWithDependencies(head.untyped);
  fixture.stepUntilIdle();

  CHECK(fixture.server.state(head.untyped) == oly::assets::LoadState::Loaded);
  CHECK(middle == oly::assets::LoadState::Loading);
  CHECK(fixture.server.stateWithDependencies(head.untyped) == oly::assets::LoadState::Loaded);
}
```

  Also: a failed leaf makes `stateWithDependencies` of the head `Failed`, its own state stays `Loaded`; releasing the
  head frees the whole chain at the following apply points, and a dependency the game also loaded stays; two parents
  loading one dependency share its handle with a dependency count of 2; dependency slots are the same with 0, 1 and 4
  loader threads; a cycle (`x.chain` ↔ `y.chain`) loads both and `stateWithDependencies` returns.
- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^assets\.'`. Expected: build errors on `dependency`.
- [ ] **Step 3: Implement.** The apply point turns each drained result's dependency paths into loads in (parent slot,
  index) order, each a dependency lease; freeing a parent drops its dependency leases.
- [ ] **Step 4: Run the tests.** `./spur test`, `./spur tsan-test`. Expected: all pass.
- [ ] **Step 5: Commit.** `feat(assets): load dependencies and report states through them`.

### Task 8: Hot reload

**Files:**
- Modify: `engine/runtime/assets/src/server.cpp`, `src/loader_threads.cpp`, `include/oly/assets/server.hpp`
- Test: `engine/runtime/assets/tests/hot_reload.cpp`
- Docs: `docs/reference/cpp/assets.md` (reload, events), `docs/explanation/assets.md`, `CHANGELOG.md`

**Interfaces:**
- Produces: `enum class AssetEventKind : uint8_t { Loaded, Failed, Modified, DependencyModified };`
  `struct AssetEvent { UntypedHandle handle; AssetEventKind kind; };` `void AssetServer::pollNow();` (tests and tools: one
  poll pass now, on the calling thread, instead of waiting for the interval).

- [ ] **Step 1: Write the failing tests.**

```cpp
TEST_CASE("a changed file reloads behind the same handle") {
  ServerFixture fixture;
  fixture.source.write("a.txt", bytesOf("alpha"));
  const oly::assets::Handle<Text> handle = fixture.loadReady("a.txt");

  fixture.source.write("a.txt", bytesOf("omega"));
  fixture.server.pollNow();
  fixture.stepUntilIdle();

  CHECK(fixture.world.resource<oly::assets::Assets<Text>>().get(handle)->value == "omega");
  CHECK(fixture.sawEvent(handle.untyped, oly::assets::AssetEventKind::Modified));
}
```

  Also: a reload whose loader fails keeps `"alpha"`, the state `Loaded`, sends `Failed` with the error, and the next good
  write reloads (Review Focus 4); a parent gets `DependencyModified` when a dependency reloads; a freed asset is no longer
  polled; with `pollMilliseconds = 1` and no `pollNow`, the change arrives within 200 steps of a loop that sleeps 1 ms
  per step; `pollMilliseconds = 0` never reloads.
- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^assets\.'`. Expected: build errors on `pollNow`.
- [ ] **Step 3: Implement.** Polling runs on loader thread 0 (or inside `update` with 0 threads), over a snapshot of the
  loaded file parts and their stamps; a changed stamp queues a reload of every slot of that file; the apply point swaps
  the data in place and keeps the slot and generation.
- [ ] **Step 4: Run the tests.** `./spur test`, `./spur tsan-test`. Expected: all pass.
- [ ] **Step 5: Commit.** `feat(assets): reload changed files behind the same handle`.

### Task 9: Asset types and handle fields in the schema, reflection, C API and TypeScript

**Files:**
- Modify: `engine/schema/codegen/include/oly/schema/schema.hpp` (`TypeKind::Asset`, `FieldKind::Handle`,
  `Schema::assets`), `src/parser.cpp` (`<`, `>`, `asset`, `handle<…>`), `src/validation.cpp`, `src/resolution.cpp`,
  `src/layout.cpp` (8 bytes, alignment 4), `src/merge.cpp`, `src/identity.cpp`, `src/cpp_emitter.cpp`
- Modify: `engine/runtime/core/include/oly/core/reflection.hpp` (`FieldType::Handle`, `DescriptorKind::Asset`)
- Modify: `engine/runtime/capi/include/oly/capi/c_api.h`, `engine/runtime/capi/src/c_api.cpp` (constants, static_assert)
- Modify: `engine/environments/web/clients/typescript/codegen/src/typescript_emitter.cpp`,
  `engine/environments/web/clients/typescript/core/src/load_check.ts`, `layout.ts`, `schema.ts`
- Modify: every `switch` on `FieldType` (`conversion.cpp` `scalarSize` → 8, `save_reader.cpp` bound,
  `plugins/inspector/native/src/text.cpp`, `plugins/inspector_imgui/native/src/widgets.cpp`) so the build passes; the
  inspector's real display is Task 11.
- Create: `engine/schema/format/corpus/valid/assets.oly`, `corpus/invalid/handle_of_component.oly`,
  `corpus/invalid/handle_before_asset.oly`, `corpus/invalid/asset_lowercase.oly`
- Test: `engine/schema/codegen/tests/parser.cpp`, `cpp_emitter.cpp`, `layout.cpp`;
  `engine/environments/web/clients/typescript/codegen/tests/typescript_emitter.cpp`; the TS load check tests;
  `engine/testing/fixture/plugins/native/plugins_test.cpp`
- Docs: `engine/schema/format/README.md` (grammar, naming, layout), `docs/reference/cpp/schema.md`,
  `docs/explanation/schema.md`, `docs/reference/c-api.md`, `docs/reference/typescript/` (handle fields are layout only),
  `CHANGELOG.md`

**Interfaces:**
- Produces: grammar `asset = "asset" word ;`, `element = scalar | handle | reference ;`,
  `handle = "handle" "<" reference ">" ;`; generated C++ field type `oly::assets::Handle<::game::Atlas>`; reflection
  `{name, core::FieldType::Handle, offset, arrayLength, <asset stable id>}`; asset descriptor
  `{name, id, core::DescriptorKind::Asset, 0, 1, false, {}, {}}`; TS field spec `{ kind: "handle", asset: "game::Atlas" }`
  with size 8, alignment 4 and no accessor.

- [ ] **Step 1: Write the failing tests.**

```cpp
TEST_CASE("a handle field names an asset declared before it") {
  const oly::schema::Schema schema = oly::schema::parseSchema("asset Atlas\ncomponent Sprite { atlas: handle<Atlas>, frame: u16 }", "game.oly");

  const oly::schema::Field& atlas = schema.types[0].fields[0];

  CHECK(schema.assets.size() == 1);
  CHECK(atlas.kind == oly::schema::FieldKind::Handle);
  CHECK(atlas.offset == 0);
  CHECK(schema.types[0].layout.size == 12);
}
```

  Also: the three invalid corpus files with their `# expect:` lines (`handle<Sprite>` where `Sprite` is a component: "the
  handle names Sprite, which is not an asset"; a handle before its asset; `asset atlas`); a plugin's asset named from the
  game as `handle<railgun::Ammo>`; the C++ emitter emits `struct Atlas;`, the `Identity` specialization,
  `#include "oly/assets/handle.hpp"` and the field type; the reflection entries above; the TS emitter emits the handle
  spec and no getter or setter for it; the TS load check accepts a matching handle field and names a mismatch as
  `atlas handle at 0`; the fixture plugin's reflection test sees `FieldType::Handle`.
- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^(schema|capi|app)\.'`. Expected: parse errors and build
  errors on the new enumerators.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the tests.** `./spur test`, `./spur games-test`, `./spur consumer-test`. Expected: all pass.
- [ ] **Step 5: Commit.** `feat(schema): declare asset types and handle fields`.

### Task 10: Save format 3

**Files:**
- Modify: `engine/runtime/app/include/oly/app/detail/save_format.hpp` (comment block: the `assets` section; version 3;
  "a build reads versions 1, 2 and 3 and writes 3"), `src/save.cpp`, `src/save_reader.cpp`, `src/restore.cpp`,
  `src/conversion.cpp`, `src/conversion.hpp` (`Field::Action::Handle`), `include/oly/app/save.hpp`
  (`LoadReport::failedAssets`)
- Modify: `engine/runtime/assets/include/oly/assets/server.hpp` (save support below)
- Modify: `engine/testing/fixture/fixture.oly` (append `asset Text`, `component Holder { text: handle<Text> }`,
  `struct Slot { text: handle<Text> }`, `component Shelf { slots: [Slot; 2] }`, `resource Library { text: handle<Text> }`)
- Test: `engine/testing/fixture/plugins/saves/assets_test.cpp` (new suite beside `saves_test.cpp`), existing save tests
- Docs: `docs/how-to/save-and-restore.md` (handles in saved data; leases held by unsaved state come back as counts with no
  holder), `docs/explanation/save-and-reflection.md`, `docs/reference/cpp/assets.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: Task 9's `FieldType::Handle`; Task 5's server.
- Produces: section `assets`: `u32 count`; per asset `u64 type stable id`, `string path`, `u32 owner lease count`, in slot
  order. On the server: `struct LiveAsset { UntypedHandle handle; core::StableId type; std::string_view path; uint32_t ownerLeases; };`
  `std::vector<LiveAsset> liveAssets() const;` `UntypedHandle restoreAsset(core::StableId type, std::string_view path, uint32_t ownerLeases);`
  `void waitForLoads();` (blocks until no load is in flight, dependencies included, then runs `update`).
  `LoadReport::failedAssets`: `"<path>: <error>"`.

- [ ] **Step 1: Write the failing tests.**

```cpp
TEST_CASE("a handle field survives save and restore with its lease count") {
  SavedAssetsFixture original;
  const oly::ecs::Entity holder = original.spawnHolder(original.loadReady("a.txt"));
  original.loadReady("a.txt");
  const std::vector<std::byte> bytes = original.engine.save();

  SavedAssetsFixture restored;
  const oly::app::LoadReport report = restored.engine.restore(bytes);

  const oly::assets::Handle<Text> handle = restored.world.get<Holder>(holder).text;
  REQUIRE(report.loaded());
  CHECK(restored.server().state(handle.untyped) == oly::assets::LoadState::Loaded);
  CHECK(restored.server().leaseCount(handle.untyped) == 2);
}
```

  Also: a null handle stays null and a stale one is restored null; a handle inside a nested struct, an array element and
  a resource is rewritten; a save whose file is missing on restore loads, lists the path in `failedAssets` and the field
  reads `Failed` (Review Focus 5); a version 2 save still restores; a field whose asset type changed is refused, as
  another changed field type is; a restored parent shares the restored handle of its dependency and its counts equal the
  original's; save, restore, save gives equal bytes.
- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^app\.'`. Expected: build errors on `failedAssets`.
- [ ] **Step 3: Implement.** The writer walks each saved type's handle fields through the reflection (nested structs and
  arrays included) and writes `{index + 1, 0}`; the reader resolves the role when the table is not empty, calls
  `restoreAsset` per entry in order, then `waitForLoads`, then rewrites fields with `Field::Action::Handle` through the
  table's new handles.
- [ ] **Step 4: Run the tests.** `./spur test`, then the Enxame tests (`enxame.save.*` at version 3 keep their hashes).
  Expected: all pass.
- [ ] **Step 5: Commit.** `feat(app): save format 3 with a table of live assets`.

### Task 11: The inspector shows handles

**Files:**
- Modify: `plugins/inspector/native/src/plugin.cpp`, `src/text.cpp`, `plugins/inspector_imgui/native/src/widgets.cpp`
- Test: `plugins/inspector/native/tests/fields.cpp`, `plugins/inspector_imgui/native/tests/overlay.cpp`
- Docs: `docs/reference/plugins/inspector.md`, `CHANGELOG.md`

- [ ] **Step 1: Write the failing tests.** A component with a handle field shows a row `RowKind::Value` that is not
  editable, with text `a.txt (Loaded)`; a null handle shows `null`; a stale one `stale`; the ImGui overlay draws it as
  text, with no input widget.
- [ ] **Step 2: Run them and see them fail.** `./spur test -R '^inspector'`. Expected: the text checks fail.
- [ ] **Step 3: Implement.** The formatting reaches `Engine::assets()` for `path` and `state`.
- [ ] **Step 4: Run the tests.** `./spur test`, `./spur native-games-test`. Expected: all pass.
- [ ] **Step 5: Commit.** `feat(inspector): show a handle's path and state, read only`.

### Task 12: The Enxame streams through the asset server

**Files:**
- Modify: `games/enxame/enxame.oly` (`asset Atlas`, `asset Tileset`, `asset Chunk`)
- Create: `games/enxame/native/assets.hpp`, `games/enxame/native/assets.cpp` (the three asset structs and loaders)
- Modify: `games/enxame/native/streaming.cpp/.hpp` (`streamChunks(Res<const Camera>, Res<assets::AssetServer>,
  Res<ChunkLeases>, Commands)`; `ChunkLeases` maps a chunk coordinate to its `Handle<Chunk>`), `scenario.cpp` (S7 and the
  playable game use it; S7 keeps a `--naive-chunks` flag so the baseline stays runnable), `desktop/window_game.cpp`
- Test: `games/enxame/tests/unit.cpp`, `games/enxame/cmake/game.cmake`
- Docs: `docs/how-to/load-assets.md` (new: register a loader, load, acquire, release, react to `Modified`, with the
  Enxame's chunks as the example), `docs/README.md`

**Interfaces:**
- Consumes: Tasks 5–8 (`registerLoader`, `load`, `Commands::release`, `dependency`, `events`, `pollNow`), Task 9
  (`asset` declarations).
- Produces: `game::Atlas { std::vector<SpriteRect> sprites; uint32_t width; uint32_t height; std::vector<uint8_t> pixels; }`
  (RGBA8 from `SDL_LoadBMP_IO` + `SDL_ConvertSurface`), `game::Tileset { std::vector<uint16_t> sprites; }`,
  `game::Chunk { std::vector<uint16_t> layers; std::vector<Deposit> deposits; }`.

- [ ] **Step 1: Write the failing tests** in `games/enxame/tests/unit.cpp`:

```cpp
TEST_CASE("the atlas reloads without a restart") {
  EnxameAssetFixture fixture; // a temporary assets folder written by writeAssets, deterministic mode, poll 1 ms
  const oly::assets::Handle<game::Atlas> atlas = fixture.loadReady<game::Atlas>("enxame.atlas");

  fixture.rewriteAtlasWithFirstSprite({8, 8, 16, 16});
  const uint32_t steps = fixture.stepUntilEvent(atlas.untyped, oly::assets::AssetEventKind::Modified, 200);

  CHECK(steps < 200);
  CHECK(fixture.atlases().get(atlas)->sprites[0].x == 8);
}
```

  Also: a chunk's `stateWithDependencies` is `Loaded` only once its tileset and atlas are; a chunk loaded through the
  server equals `decodeChunk` of the same entry; S7 through the server keeps the same live chunk count after each
  streaming lap (`liveAssetCount` minus the tileset and atlas). In `game.cmake`: `enxame_check_hash(S7 S7 <hash> … --threads 1)`
  and `--threads 8` with equal hashes, and S7's hash equal with and without `--naive-chunks` (assets do not touch the
  `World`).
- [ ] **Step 2: Run them and see them fail.** The Enxame test command of Task 1. Expected: build errors on `game::Atlas`.
- [ ] **Step 3: Implement.** Loaders are registered in `configureScenario` for S7 and the playable game on native; S1–S6,
  S8 and S8w register none and start no thread. `streamChunks` loads the new coordinates of `chunksNear` in row order
  (each `load` is the lease) and releases those that left.
- [ ] **Step 4: Run the Enxame tests.** Expected: all pass; `enxame.hash.*`, `enxame.waves.*`, `enxame.save.*` unchanged
  on 1 and 8 threads.
- [ ] **Step 5: Commit.** `feat(enxame): stream chunks and the atlas through the asset server`.

### Task 13: The gate, and the phase's records

**Files:**
- Modify: `docs/reference/benchmarks/enxame/README.md` (phase 5: S7 asset run against the baseline; S1–S6, S8 against
  phase 4 on 1 and 8 threads), new JSON records
- Modify: `docs/reference/limits.md` (Not yet: "world streaming (cells loaded around a source) | a later phase"; remove
  the `assets | 5` row; The web: no `fetch` source and no hot reload, an asset load needs a provided source; C API:
  reflection reports handle fields, no asset calls; TypeScript: handle fields are layout only)
- Modify: `docs/explanation/architecture/` page that lists modules (the `assets` module and its arrow)
- Modify: `CHANGELOG.md`

- [ ] **Step 1: S7 through the server.** `sh games/enxame/compare/compare.sh --single <head> S7`, and with
  `ENXAME_THREADS=8`. Expected: `ratio` within Task 2's bound; equal live chunk counts after both laps; resident bytes
  within Task 2's tolerance. If the bound fails, stop and report the numbers; do not loosen it.
- [ ] **Step 2: No change elsewhere.** `sh games/enxame/compare/compare.sh c1f6100 <head>`, and with `ENXAME_THREADS=8`.
  Record the ratios of S1–S6 and S8 (recorded, not gated, design §6.7).
- [ ] **Step 3: Write the records and `limits.md`.** `./spur dev python3 tools/check_links.py`. Expected: no broken link.
- [ ] **Step 4: Full check.** `./spur test`, `./spur tsan-test`, `./spur games-test`, `./spur native-games-test`,
  `./spur windows-test`, `./spur consumer-test`, `./spur format-check`. Expected: all pass.
- [ ] **Step 5: Commit.** `docs(benchmarks): record phase 5, S7 streams without a step spike`.
