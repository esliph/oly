# Oly — phase 6b: `render2d` — design

Date: 2026-12-15. Written on `feature/engine-AAA` at `0313f40`. Second half of roadmap phase 6
(`2026-11-24-aaa-roadmap-design.md`, called *the roadmap* below), after 6a (`2026-12-09-phase6a-extraction-pipeline-design.md`)
and 6b-0 (`2026-12-14-phase6b0-host-devices-design.md`). Its gate is the second half of row 15 of the roadmap's
acceptance matrix: `render2d` draws sprites and chunks, and only the changed chunks are re-sent.

The gate of 6b-0 is still open when this spec is written **[fact, stated by the user]**. 6b builds on its frame services
and its bracket; 6b-0's gate 1 (the template and the Enxame draw through `"sdl_renderer"`, letterbox) can close in the
same session as this phase's window measurement (§8) **[author decision]**.

Marking as in the roadmap: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**, **[hypothesis]**.

## 1. Intent

Oly gets a real 2D renderer, so a game draws without writing SDL calls. Today the Enxame fills its own `DrawSnapshot`
and draws colored squares with `SDL_Renderer` (`games/enxame/native/draw_snapshot.hpp`,
`games/enxame/desktop/window_game.cpp`) **[fact]**. The atlas and the map chunks of phase 5 are loaded as data and
never drawn (phase 5 spec §6) **[fact]**.

Phase 6b adds `plugins/render2d/`: a `GpuDevice` provider over SDL3's GPU API, components a game puts on its entities,
and an extraction and a draw that `render2d` owns. The game says *what* is drawn by adding components; it writes no
extraction and no draw code.

## 2. Goals, non-goals, anti-goals

Goals:

- `render2d` provides `GpuDevice` under `"render2d"` over `SDL_GPUDevice`, following 6b-0's frame-service rules.
- The game draws by components **[user decision]**: a `Sprite` on an entity with a `WorldTransform`, and a `TileChunk` on
  an entity per map chunk. `render2d` extracts them in `app::Extract` and draws them in `app::Render`.
- The atlas is an engine type owned by `render2d`, a texture on the GPU, hot-reloaded when its file changes.
- A chunk is uploaded to the GPU only when it is new or its `TileChunk` changed; an unchanged chunk is never re-sent.
- `inspector_imgui` draws on `render2d`'s device **[user decision]**.
- The Enxame's window build draws through `render2d`: atlas sprites for its entities and the terrain in chunks around the
  camera, with the inspector on.

Non-goals:

- 3D render, lighting, user shaders, particles, text, a sprite animation system.
- `render2d` on `web`. The TS client keeps drawing on the canvas; `limits.md` says so (roadmap rule 2).
- Any change to the C API or the TS client.
- Real art. The Enxame's atlas stays placeholder (roadmap non-goal "shipping the Enxame").
- `inspector_imgui` on `"sdl_renderer"` (§5, decision 3).

Anti-goals (the phase fails even if it works):

- A 2D type or rule in `core`, `ecs`, `input`, `app` or `capi` (roadmap rule 1). `Sprite`, `TileChunk` and the atlas live
  in `render2d`.
- A headless scenario changes: its archetypes, its memory, its hash or its step workload (roadmap rule 7).
- A chunk that did not change is uploaded again.
- A plugin depends on another plugin's phase to draw before the present (6b-0's anti-goal).
- The `World`, determinism or the replay change.

## 3. Constraints

- **[fact]** 6a: `Extract` systems run on the frame thread at the synchronization point with full `World` access and write
  the back instance of a snapshot (`ExtractInto<T>`); render systems read the front one (`Extracted<T>`) and frame
  resources (`FrameRes<T>`), never the `World` (`engine/runtime/app/include/oly/app/system_parameters.hpp`). An `Extract`
  system's `Changed<T>` sees the changes since the last extraction into the same instance (6a spec §6.1).
- **[fact]** 6b-0: a game chooses one `GpuDevice`; only the chosen factory runs; `Engine::frame` calls `beginFrame` before
  the first frame phase and `present` after the last one; draw systems take the provider's concrete type
  (`FrameRes<sdl_renderer::Device>`), never the role (6b-0 spec §6.1, §6.2).
- **[fact]** SDL3's GPU API and a `SDL_Renderer` cannot share a window; GPU calls stay on the main thread, which is the
  frame thread (6b-0 spec §4, 6a spec §4).
- **[fact]** The schema has asset handles (`handle<Atlas>`, 8 bytes) and fixed arrays of 1 to 65 535 elements
  (`docs/reference/cpp/schema.md`, `docs/reference/errors.md`). An `asset` declaration gets a stable id; the owner writes
  the struct and its loader.
- **[fact]** The asset server loads from files and reloads on a file change; it has no call that changes an asset in
  memory (`engine/runtime/assets/include/oly/assets/server.hpp`).
- **[fact]** The Enxame holds its chunks as `Handle<game::Chunk>` in the resource `ChunkLeases`, not as entities; a chunk
  is 32 × 32 tiles of four `u16` layers, with a `game::Tileset` that maps a terrain value to an atlas sprite
  (`games/enxame/native/streaming.hpp`, `assets.hpp`, phase 5 spec §6.6).
- **[fact]** The playable game's horde paths over a `TileMap` of 128 × 128 tiles from seed 5, which `placeTurret` and
  `rebuildMap` change at run time (`games/enxame/native/workloads/s5_replay.hpp:13`, `games/enxame/native/scenario.cpp`).
  The streamed chunks come from S7's region files, a 2048 × 2048 map from seed 7 (`games/enxame/desktop/main.cpp:30`,
  `games/enxame/core/chunk_format.hpp:56`). They are two different maps.
- **[fact]** The atlas file format (`SpriteRectangle`, the codec) lives in the game's core and is used by its asset writer
  and its web build (`games/enxame/core/chunk_format.hpp:42-72`).
- **[fact]** SDL and ImGui are FetchContent pins in `cmake/Dependencies.cmake` (SDL `release-3.2.30`, ImGui `v1.91.9b`);
  `oly_imgui` compiles only `imgui_impl_sdlrenderer3.cpp`. ImGui v1.91.9b ships `imgui_impl_sdlgpu3.cpp`.
- **[fact]** `Overlay` is `inspector_imgui`'s own `Frame` phase, added after `app::Render`
  (`plugins/inspector_imgui/native/include/oly/inspector_imgui/plugin.hpp`, `src/plugin.cpp`); `app` has no `Overlay`.
- **[fact]** The Enxame's binary runs both headless and windowed, and `setUpGame` installs every declared plugin in both
  (`games/enxame/native/headless.cpp`). S7's chunk → tileset → atlas dependency needs the atlas loader in headless runs
  (`games/enxame/native/assets.cpp`).
- **[fact]** Only the Enxame uses `inspector_imgui`; the template uses `sdl_renderer` alone
  (`templates/game/native/cmake/game.cmake:9`, `games/enxame/cmake/game.cmake:56`).
- **[fact]** The Enxame's headless scenarios S1–S8 and their hashes are frozen (`games/enxame/cmake/game.cmake`,
  roadmap rule 7); the window build is not measured against phase 0.
- **[fact]** Roadmap rule 4: absolute numbers are recorded, never gated.
- `CLAUDE.md`: a plugin includes only public headers of what it declares; public API changes update `docs/` and
  `CHANGELOG.md` `## Unreleased`; new tests through the `add-test-case` skill.

## 4. What is already decided by earlier phases

- `render2d` is a frame-service provider of `GpuDevice` (6b-0 §1, §6.1).
- `render2d` owns the engine atlas type; the Enxame's atlas loader moves there or is replaced (phase 5 spec §8).
- Extraction is incremental through `Changed<T>` per buffer (6a §6.1); `render2d` is written against the snapshot, not
  the `World` (6a §2).

## 5. Approaches

**1. How a game says what to draw.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | Components: `render2d` declares `Sprite` and `TileChunk`; it extracts them with `WorldTransform` and draws | least game code; the inspector sees and edits them; `Changed<T>` gives the incremental upload; `render2d` defines the 2D draw model | **chosen [user decision]** |
| B | A `render2d` snapshot of draw lists that each game fills in its own extraction | the game controls everything; every game repeats the extraction and the chunk bookkeeping | rejected |
| C | Both | most flexible; two APIs to keep in the first version | rejected |

**2. How chunks enter `render2d`.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | The tiles live in the component: `TileChunk` holds the atlas handle and a fixed 32 × 32 array of sprite indices; one entity per visible chunk | `Changed<TileChunk>` drives the upload; editing a tile is a component write; about 2 KB per chunk in the `World`, saved and hashed, only in the window build; the chunk size is fixed by `render2d` | **chosen [user decision]** |
| B | The component holds a handle to a tile-grid asset; a chunk is re-sent when the handle changes or the asset reloads | no tiles in the `World`; a tile changes only when its file changes, and an edit at run time needs a new asset-server API | rejected |

**3. How `inspector_imgui` reaches `render2d`'s device.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | The inspector moves to `render2d` only: ImGui's SDL_GPU backend, drawn in its own `Overlay` phase (after `app::Render`, as today) with `FrameRes<render2d::Device>` | one backend; no plugin depends on another's phase; `sdl_renderer` stays the template's simple device, with no inspector | **chosen [user decision]** |
| B | Both backends, chosen by a plugin option the game sets | the game names its device twice; a mismatch is a registration error | rejected |
| C | Both backends, chosen automatically after the frame services resolve | a new core mechanism (registering systems after resolution) for one consumer | rejected |

**4. How the phase proves row 15.**

| | Approach | Verdict |
|---|---|---|
| A | A headless test counts chunk uploads through a fake upload sink (zero when nothing changed); a window run of the Enxame at 100 000 enemies records frame time and GPU time, ungated | **chosen [user decision]** |
| B | Functional only: counting tests and a visual check | rejected: no GPU number recorded |
| C | A frame-time target in the window | rejected: roadmap rule 4; the window runs on Windows outside Docker |

**5. Which terrain the Enxame's window draws.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | `TileChunk`s built from the playable `TileMap`, with no streaming in the window | the screen shows the map the horde paths over; placing a turret is the "one tile changed" case; S7's streamed chunks stay loaded and undrawn | **chosen [user decision]** |
| B | S7's region files hold the `TileMap`'s map | streaming and the real map together; touches S7's frozen files (rule 7), and a turret still edits no file | rejected |
| C | Draw S7's streamed terrain | proves streaming on screen; the visible obstacles are not the horde's | rejected |

## 6. The design

### 6.1 The plugin

`plugins/render2d/` is a plugin of its own (`docs/explanation/architecture/plugins.md`), declared by a game in
`oly_add_game(... PLUGINS render2d ...)`, native only in this phase. It declares `essentials2d` (it reads
`WorldTransform`), `assets` and `app` **[author decision]**. Its `.oly` declares its components and its asset; its C++
parts are the device, the atlas loader, the extraction and the draw.

What `install` registers **[author decision]**:

- Always: the `Atlas` asset type and its `.atlas` loader, since headless runs load atlases too (S7's tileset depends on
  one, §3).
- Only with a window (`tryFrameResource<native_host::Window>()`, as `inspector_imgui` does): the `GpuDevice` provider,
  the snapshot, the `Extract` and `Render` systems. So headless runs gain no extraction or render work and their
  `extractP50`, `renderP50` and pipelined overlap numbers do not move.
- Gate 1's headless test needs the systems without a window: `render2d` gives it a way to install them with a fake upload
  sink in place of the device (a test-only entry point or option; the builder picks the form).

### 6.2 The device

- `install` provides `GpuDevice` under `"render2d"` (6b-0 §6.1). The factory reads `engine.frameService<HostWindow>()`;
  with no window it returns null, so a headless run has no device and no bracket **[author decision, as `sdl_renderer`]**.
- `render2d::Device` implements `GpuDevice` over `SDL_GPUDevice`, claims the window, sets vsync on, and exposes to
  `render2d`'s own systems and to `inspector_imgui` what drawing needs: the `SDL_GPUDevice*`, the frame's command buffer,
  the swapchain texture and its format **[author decision]**.
- `beginFrame` acquires a command buffer and the swapchain texture, and returns `false` when there is none (minimized,
  swapchain recreated). `present` submits the command buffer. The clear to black happens in the first render pass of the
  frame; the builder places it.
- The logical size and letterbox come from `HostWindow::logicalSize()` and `app::letterbox` (6b-0 §6.1): `render2d`
  draws in logical units into the letterboxed viewport, the same rule the pointer translation uses.

### 6.3 Components and the asset

In `render2d.oly` **[author decision on fields; the builder may refine names]**:

```
asset Atlas

component Sprite { atlas: handle<Atlas>, index: u16, width: f32, height: f32, red: u8, green: u8, blue: u8, alpha: u8, layer: i16 }
component TileChunk { atlas: handle<Atlas>, tileSize: f32, tiles: [u16; 1024], layer: i16 }
```

- A `Sprite` is drawn at its entity's `WorldTransform` (position, angle, scale), `width` × `height` in world units,
  tinted, from atlas rectangle `index`. An entity with a `Sprite` and no `WorldTransform` is not drawn.
- A `TileChunk` is 32 × 32 tiles; its entity's `WorldTransform` places the chunk's corner. A tile holds an atlas index;
  the value `0xFFFF` is an empty tile **[author decision]**. The chunk size is a constant of `render2d`, not a choice of
  the game.
- `layer` orders draws: lower first; within a layer, chunks before sprites and sprites in a stable order the builder picks
  **[author decision]**. A game needs at least terrain under entities; nothing finer is asked for by a row.
- The camera is not part of `render2d`'s components: `render2d` reads the view from a frame resource the game or
  `camera2d` publishes. `camera2d` already publishes `LateCamera` (6a §6.5). `render2d` declares no dependency on
  `camera2d`: it takes a `render2d::View` frame resource (center, zoom) that the game fills from `LateCamera` in its own
  render-phase system, or that `render2d` defaults to the logical area's center at zoom 1 **[author decision]**. The
  builder may instead have `camera2d` write `render2d::View`, if that keeps the dependency direction clean.

### 6.4 The atlas

- `render2d::Atlas` is the asset: RGBA8 pixels, width, height and a list of sprite rectangles. Its loader registers for
  `.atlas` and reads the Enxame's current file format (BMP pixels plus rectangles) **[author decision]**. `render2d` gets
  its own decoder of that format and documents it in `plugins/render2d.md`; the game keeps its encoder in its core, used
  by its asset writer and its web build (§3), and drops its own `.atlas` loader. It keeps its `.tileset` and `.region`
  loaders; its tileset depends on `render2d::Atlas` instead of `game::Atlas`.
- The texture is created on the GPU the first time a render system sees the atlas loaded, and re-created when the asset
  server reloads it (phase 5's hot reload). A sprite whose atlas is not loaded yet is not drawn.
- The extraction carries the atlas by handle and does not acquire it: it holds `UntypedHandle`s, keeps an atlas it has
  seen while the handle still resolves (also with no sprite or chunk naming it), and drops it once the handle no longer
  does. The pixels are copied to the CPU once per atlas revision and that copy is shared by the snapshots.

### 6.5 Extraction and draw

- `render2d` adds a snapshot (`addSnapshot`) and its `Extract` systems:
  - sprites: every frame it rewrites the list of visible sprites (position, size, rotation, rectangle, tint, layer) from
    `Sprite` and `WorldTransform`; the vector keeps its capacity.
  - chunks: it reads `Changed<TileChunk>` and writes only the changed chunks' tiles into the back instance; the snapshot
    keeps, per chunk entity, its tiles and a version that moves when the extraction rewrites them; a removed chunk entity
    leaves the snapshot **[author decision]**.
- Render systems, on the frame thread, in `app::Render`:
  - upload: a GPU-side cache keyed by chunk entity holds the version it uploaded; a chunk is uploaded only when the
    front snapshot's version differs. Freed chunks free their GPU buffers.
  - draw: one pass over chunks then sprites, batched by atlas, with the view and the letterbox viewport.
- How the vertices are built (instancing, a vertex buffer per frame, a transfer buffer reused) is the builder's; the
  constraint is no allocation per frame once warm, as 6a's render workload already holds for the Enxame **[author
  decision]**.
- **Upload count.** `render2d` counts uploaded chunks and uploaded bytes per frame and exposes them through a frame
  resource or the engine's timing, so a test and the window run can read them **[author decision]**.

### 6.6 `inspector_imgui`

- Declares `render2d` instead of `sdl_renderer`. Its systems take `FrameRes<render2d::Device>`; a game that chooses
  another device and installs the inspector fails registration with the existing "frame resource … not inserted" error.
- Uses ImGui's SDL_GPU backend (`imgui_impl_sdlgpu3.cpp`, added to `oly_imgui` in `cmake/Dependencies.cmake`): the draw
  data is prepared outside any render pass and drawn in a render pass of its own in its `Overlay` phase, which runs after
  `app::Render` and so after `render2d`'s pass, on the same command buffer, loading the swapchain contents.
- Its frontend is still built on its first run (6b-0 §6.5), its event filter stays on the window, and `Panel` still builds
  the frame in the extraction.

### 6.7 `sdl_renderer` and the template

Unchanged. `sdl_renderer` stays the template's device; the template does not use `render2d` in this phase **[author
decision]**. A later change may move it.

### 6.8 The Enxame

- The window build declares `render2d` and `inspector_imgui` instead of `sdl_renderer`, and drops `DrawSnapshot`,
  `drawMap` and `drawEntities`.
- **Components only in the window build** **[author decision, roadmap rule 7]**: the window build adds a `Sprite` to the
  entities it creates (enemies, projectiles, belt items, vehicles, turrets, the base), and the headless scenarios do not.
  So S1–S8 keep their archetypes, memory, workload and hashes. The builder picks where the window build adds them (a flag
  of `createWorld`, or an observer registered only by the window game).
- **Chunks from the `TileMap` in the window build** **[user decision, §5 decision 5]**: the window build splits the
  playable `TileMap` (128 × 128) into 4 × 4 chunk entities, each with a `TileChunk` whose tiles map open, blocked and
  turret tiles to atlas sprites. It creates them when the world is created and rewrites the tiles of the chunks a
  `rebuildMap` changed, so placing a turret is the "one chunk changed" case. Creation and edits happen at fixed points of
  the simulation, never when a load finishes, so the window game stays deterministic **[author decision]**. The window
  build streams no chunks; S7's streaming stays headless and undrawn, and its hashes do not change.
- The window `World` is not compared with any headless hash: it holds `Sprite`s and chunk entities the headless runs do
  not **[author decision]**.
- The CPU render workload of 6a (`render_workload.cpp`) stays, for the headless overlap measurement.

### 6.9 What else changes

- `docs/`: a new `plugins/render2d.md`, `plugins/inspector-imgui.md` (device), `explanation/architecture/host-devices.md`
  (a second `GpuDevice` provider), `glossary.md` (sprite, tile chunk, atlas), `errors.md` (new asserts), `limits.md`
  (no `render2d` on `web`), `CHANGELOG.md` `## Unreleased`.
- `decisions.md`: a row for "a game draws by components; `render2d` owns extraction and draw".
- Web, C API, TS: unchanged.

## 7. Gate

The phase closes when, run locally:

1. **Upload count (headless, a test).** With a fake upload sink in place of the GPU: N chunk entities extracted and drawn
   for some frames upload N chunks in the first frame and zero in every later frame with no change; changing one tile of
   one chunk uploads exactly that chunk once; destroying a chunk entity frees its GPU buffer. The test runs both with the
   pipeline on and off, since the back instance is two extractions old (6a §6.1).
2. **Draw (window, by eye).** The Enxame's window build shows atlas sprites for its entities and the `TileMap`'s terrain
   in chunks, with a placed turret appearing on its tile, pans and zooms with the late camera, letterboxed at a window size other than the logical one, with
   `inspector_imgui` on and editing a field.
3. **Hot reload.** Changing the atlas file while the Enxame runs changes the drawn sprites without a restart.
4. **Window measurement, recorded not gated (rule 4).** The Enxame window build running S1 at 100 000 enemies (the window
   already takes a scenario and a size, `setWindowScenario`), release build, records frame time, the CPU time of
   `render2d`'s render systems and the GPU time of its passes. The uploads per frame are recorded in the playable game
   while turrets are placed **[author decision]**: S1 has no `TileMap` edits, and the playable size stays frozen. The result goes to `docs/reference/benchmarks/` with the commit, the machine, and a note
   that the numbers are absolute and ran on Windows outside Docker.
5. **Nothing headless moved.** Every `enxame.hash.*`, `enxame.save.*`, `enxame.streaming.*` and `enxame.waves.*` test
   passes unchanged; `essentials3d` stays green (roadmap rule 1); the engine's test tasks pass through `./spur`.

## 8. Risks and open questions

| Risk or question | Effect | Owner |
|---|---|---|
| GPU timing through SDL3's GPU API | SDL3 has no GPU timestamp query in its GPU API **[hypothesis]**; gate 4's GPU time may need a vendor tool or be replaced by "time from submit to the next acquire" | this phase: the builder checks and writes what was measured |
| 100 000 sprites through one path | the vertex build on the frame thread may dominate the frame and remove 6a's overlap | recorded in gate 4; instancing or a parallel build is a later question |
| The window build runs on Windows, outside Docker | the measurement is not reproducible in `./spur` | accepted; rule 4 keeps it ungated |
| Chunk entities in the `World` of the window build | saves of the window game carry 2 KB per resident chunk | accepted (§5, decision 2) |
| ImGui's SDL_GPU backend against SDL `release-3.2.30` | the backend of ImGui `v1.91.9b` may expect another SDL3 GPU API | this phase: the builder checks the pins in `cmake/Dependencies.cmake` |
| The open 6b-0 gate | a letterbox or bracket defect found later lands inside 6b | closes in the same session as gate 2 |

## 9. Left to the builder

- Exact names, the file split, the vertex layout, the shader format and how shaders are built and shipped for SDL3's GPU
  API on the native targets (Linux, the MinGW cross-build).
- The fake upload sink of gate 1 and how `render2d` exposes the upload count.
- Where the Enxame's window build adds `Sprite` and creates the chunk entities (§6.8).
- Whether `camera2d` writes `render2d::View` or the game does (§6.3).
- The test cases, through the `add-test-case` skill.
