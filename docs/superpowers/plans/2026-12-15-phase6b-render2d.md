# Phase 6b: `render2d` — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A game draws atlas sprites and tile chunks by putting components on entities; the new plugin `render2d` extracts
them, uploads a chunk only when it changed, and draws on a `GpuDevice` over SDL3's GPU API, which `inspector_imgui` also
draws on.

**Architecture:** `plugins/render2d/` provides `GpuDevice` as `"render2d"` (a `Device` over `SDL_GPUDevice` that draws
every pass into its own color target and blits it to the swapchain at `present`). It declares `Sprite`, `TileChunk` and
the asset `Atlas`. One `Extract` system fills a double-buffered `DrawList`; a chunk's version comes from a ledger shared by
both instances, so an edit is versioned once. In `app::Render` a CPU plan (`ChunkResidency`) decides uploads and frees,
and the GPU side executes it and draws chunks then sprites per layer with two instanced pipelines. The plan runs without a
device too, which is how gate 1 is tested.

**Tech Stack:** C++20, SDL3 `release-3.2.30` (GPU API, Vulkan backend, SPIR-V), GLSL compiled by `glslangValidator`, Dear
ImGui `v1.91.9b` (`imgui_impl_sdlgpu3`), doctest, CMake through `./spur` (Docker only), lavapipe (Mesa's software Vulkan)
for GPU tests in the `dev` image.

**Spec:** `docs/superpowers/specs/2026-12-15-phase6b-render2d-design.md`

## Global Constraints

- Toolchain only through `./spur <task>` from Git Bash; no compiler on the host. `./spur images` after a Dockerfile change.
- Code style: `docs/reference/contributor/code-style.md` and the `code-style` skill. Blank lines separate steps; a
  multi-line scope gets one before and after; an exit gets one before it unless its scope has one or two statements; tests
  are Arrange / Act / Assert. Default is no comment: only a reason, a measurement with date, an external constraint, or a
  public trap. `./spur format <files>` on every touched `.cpp`/`.hpp`.
- No 2D type or rule in `core`, `ecs`, `input`, `app` or `capi`. `Sprite`, `TileChunk`, `Atlas` live in `render2d`.
- A plugin includes only public headers of what it declares; no path relative to the repository root; no game name in
  `plugins/` (not even in a comment: the atlas magic is written as its bytes).
- `render2d` is native only, built under `OLY_BUILD_NATIVE_HOST`. Web, C API and TS client do not change.
- Headless scenarios S1–S8 keep their archetypes, workload and hashes: `Sprite` and chunk entities exist only in the
  Enxame's window build (code in `games/enxame/desktop/`, never `native/`, which the web build also compiles).
- Absolute numbers are recorded, never gated (roadmap rule 4).
- Shaders: GLSL 450 in `plugins/render2d/native/shaders/`, compiled at build time to SPIR-V, embedded as byte arrays.
  The device asks only for `SDL_GPU_SHADERFORMAT_SPIRV` (Vulkan on Linux and Windows) **[user decision]**.
- GPU tests run with `SDL_VIDEO_DRIVER=offscreen` on lavapipe **[user decision]** and are registered only
  `if(NOT CMAKE_CROSSCOMPILING)` (no Vulkan under Wine). Tests with no device keep running everywhere.
- Every public API change updates `docs/` and `CHANGELOG.md` `## Unreleased` in the same commit.
- New tests through the `add-test-case` skill.
- Commits end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Deviations from the spec, decided here

- **The device draws into its own target, not into the swapchain** (spec §6.2 says it exposes the swapchain texture).
  `Device::target()` is a texture of the window's pixel size; `present` blits it to the swapchain. Reason: a test can
  download it (a swapchain texture cannot be read back portably), and `render2d` and ImGui share one target. Cost: one blit
  per frame.
- **The atlas is copied into the snapshot, not leased** (spec §6.4 says the extraction acquires the handles). The
  extraction copies pixels and rectangles into the back instance when the atlas's `revision` moved, so the render side never
  reads the asset; there is nothing to keep alive.
- **`DrawSnapshot` stays in the Enxame** (spec §6.8 drops it): `render_workload.cpp`, which the spec keeps, reads it. Only
  the window stops using it.
- **The view's default is "no center"**: `View::center` is `std::optional`; empty means the logical area's center, so world
  units are logical units (spec §6.3's default).

## Review Focus

1. **An atlas reloaded with fewer rectangles while sprites and tiles still name the old indices.** Nothing past the end is
   drawn and the GPU never reads past the rectangle buffer. Tests: Task 3 (sprite index past the end is not extracted) and
   Task 4 (a tile index past the end draws nothing).
2. **The window resized between frames.** The target is re-created at the new pixel size and the letterbox follows. Test:
   Task 1.
3. **A chunk entity that loses its `TileChunk` without being destroyed.** It is freed like a destroyed one. Test: Task 3.
4. **A chunk destroyed and another spawned in the same step, reusing the entity index.** One free and one upload, never a
   stale buffer drawn for the new entity. Test: Task 3.
5. **A sprite whose atlas failed to load or is still loading.** Not drawn, no crash; drawn from the frame its atlas is
   loaded. Test: Task 3.

---

### Task 1: Toolchain, the `render2d` plugin and its `Device` (the GPU spike)

This task proves SDL3's GPU API opens on an offscreen window over lavapipe in the `dev` image. **If the device cannot be
created or no swapchain texture is ever acquired under `SDL_VIDEO_DRIVER=offscreen`, stop and report to the user** with
the SDL error: the fallback (no GPU in tests) changes Tasks 4–6.

**Files:**
- Modify: `Dockerfile` (add `mesa-vulkan-drivers glslang-tools`), `Dockerfile.windows` (add `glslang-tools`)
- Modify: `plugins/CMakeLists.txt` (add `render2d/native` under `OLY_BUILD_NATIVE_HOST`, before `inspector_imgui`)
- Create: `plugins/render2d/native/CMakeLists.txt`
- Create: `plugins/render2d/native/include/oly/render2d/device.hpp`, `.../plugin.hpp`
- Create: `plugins/render2d/native/src/device.cpp`, `src/plugin.cpp`
- Create: `plugins/render2d/native/tests/CMakeLists.txt`, `tests/device.cpp`,
  `tests/support/target_capture.hpp`, `tests/support/target_capture.cpp`
- Create: `docs/reference/plugins/render2d.md`; Modify: `docs/reference/plugins/README.md`,
  `docs/explanation/architecture/host-devices.md` (second `GpuDevice` provider), `CHANGELOG.md` (`### Added`)

**Interfaces:**
- Produces `plugins/render2d/native/CMakeLists.txt`:
  `oly_add_engine_plugin(NAME render2d DEPENDS core ecs assets app native_host PLUGINS essentials2d)` and
  `target_link_libraries(oly_render2d PUBLIC SDL3::SDL3-static)` (public: draw systems call SDL on `Device`). The schema
  arrives in Task 2.
- Produces, in `oly/render2d/device.hpp`:

```cpp
namespace oly::render2d {
  // The GpuDevice over an SDL_GPUDevice on the window of the HostWindow. Every pass of a frame draws into target(), on
  // commandBuffer(); present copies target() to the swapchain and submits. A draw system takes FrameRes<render2d::Device>.
  class Device final : public app::GpuDevice {
   public:
    // Throws std::runtime_error with SDL's message when SDL cannot create the device or claim the window.
    explicit Device(app::HostWindow& window);
    ~Device() override;

    SDL_GPUDevice* gpu() const noexcept;
    SDL_GPUCommandBuffer* commandBuffer() const noexcept;
    SDL_GPUTexture* target() const noexcept;
    SDL_GPUTextureFormat targetFormat() const noexcept;
    app::Extent targetSize() const noexcept;
    app::Extent logicalSize() const noexcept;

    // False when no swapchain texture is acquired (minimized, swapchain recreated): the command buffer is cancelled.
    // Otherwise re-creates the target if the window's pixel size changed and clears it to black.
    bool beginFrame() override;
    void present() override;
  };
}
```

- Produces, in `oly/render2d/plugin.hpp`: `class Plugin final : public app::Plugin { void install(app::Engine&) override; }`.
  In this task `install` only provides the device, exactly like `sdl_renderer`'s factory (null with no `HostWindow`).
- Produces the test support (namespace `render2d_testing`), used by Tasks 4 and 5:

```cpp
struct Rgba {
  uint8_t red;
  uint8_t green;
  uint8_t blue;
  uint8_t alpha;

  friend bool operator==(Rgba, Rgba) = default;
};

// Adds a Frame phase after Phase whose system downloads the device's target into a transfer buffer each frame.
template <class Phase>
void addTargetCapture(oly::app::Engine& engine);

// Waits for the GPU, then reads pixel (x, y) of the last downloaded target, in window pixels.
Rgba capturedPixel(oly::app::Engine& engine, uint32_t x, uint32_t y);
```

Target format: `SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM`, usage `COLOR_TARGET | SAMPLER`. `present` uses
`SDL_BlitGPUTexture` (target → swapchain texture, full size, `SDL_GPU_FILTER_NEAREST`) then
`SDL_SubmitGPUCommandBuffer`. vsync: `SDL_SetGPUSwapchainParameters(..., SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
SDL_GPU_PRESENTMODE_VSYNC)`. The clear is an empty render pass on the target with `SDL_GPU_LOADOP_CLEAR` in `beginFrame`.

- [ ] **Step 1: Add the packages to the images and rebuild them**

Run: `./spur images`
Expected: both images build; `./spur dev glslangValidator --version` prints a version; `./spur dev ls /usr/share/vulkan/icd.d`
lists `lvp_icd.*.json`.

- [ ] **Step 2: Write the failing tests in `tests/device.cpp`**

Use a real `native_host::Window` through `installWindow`, as `plugins/inspector_imgui/native/tests/overlay.cpp` does.
Every case: window 320 × 200, logical 160 × 200, `render2d::Plugin`, `addTargetCapture<oly::app::Render>`, then
`engine.frame(0.0)`. The resize case calls `SDL_SetWindowSize(window, 400, 300)` and `SDL_SyncWindow` after the first
frame, then `engine.frame(1.0 / 60)`.

```cpp
TEST_CASE("the device opens on the window and clears its target to black") {
  CHECK(device.targetSize().width == 320);
  CHECK(device.targetSize().height == 200);
  CHECK(render2d_testing::capturedPixel(engine, 10, 10) == render2d_testing::Rgba{0, 0, 0, 255});
}

TEST_CASE("a resized window re-creates the target at its new pixel size") {
  CHECK(device.targetSize().width == 400);
  CHECK(device.targetSize().height == 300);
}

TEST_CASE("a draw system reaches the device under its own type") {
  CHECK(seen.commandBufferReached);
}

TEST_CASE("with no HostWindow the role resolves to no provider and frames run") {
  CHECK(engine.frameService<oly::app::GpuDevice>() == nullptr);
}
```

`tests/CMakeLists.txt`: `oly_add_test(MODULE render2d NAME device SOURCES device.cpp support/target_capture.cpp SUPPORT
engine/runtime/ecs/tests/support)` inside `if(NOT CMAKE_CROSSCOMPILING)`, with `ENVIRONMENT SDL_VIDEO_DRIVER=offscreen`.

- [ ] **Step 3: Run them and see them fail**

Run: `./spur test` (preset `debug-asan`) filtered with `ctest -R render2d.device` through `./spur dev`.
Expected: build error, `oly/render2d/device.hpp` not found.

- [ ] **Step 4: Implement `Device`, `Plugin` and the capture support**

`SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, debugMode = false, nullptr)` then `SDL_ClaimWindowForGPUDevice`. The
destructor releases the target, `SDL_ReleaseWindowFromGPUDevice`, then `SDL_DestroyGPUDevice`.

- [ ] **Step 5: Run the tests and see them pass**

Run: `./spur dev ctest --preset debug-asan -R render2d.device --output-on-failure`
Expected: 4 cases pass. Under ASan, lavapipe may report leaks inside the driver; if so, add a suppression file for the
driver's library only (never for `oly_render2d`) and say so in the commit.

- [ ] **Step 6: Docs and commit**

`plugins/render2d.md` (device part), the README row, host-devices (two providers, the game chooses), CHANGELOG.

```bash
git add Dockerfile Dockerfile.windows plugins/CMakeLists.txt plugins/render2d docs CHANGELOG.md
git commit -m "feat(render2d): a GpuDevice over SDL3's GPU API"
```

---

### Task 2: The `Atlas` asset and its loader

**Files:**
- Create: `plugins/render2d/render2d.oly`
- Create: `plugins/render2d/native/include/oly/render2d/atlas.hpp`, `src/atlas.cpp`
- Modify: `plugins/render2d/native/CMakeLists.txt` (`SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/../render2d.oly`),
  `src/plugin.cpp` (register the loader first, always)
- Create: `tests/atlas.cpp`, `tests/support/atlas_file.hpp`, `tests/support/atlas_file.cpp`
- Modify: `docs/reference/plugins/render2d.md` (the file format), `docs/reference/glossary.md` (atlas), `CHANGELOG.md`

**Interfaces:**
- `render2d.oly` (whole file; the components are used from Task 3):

```
asset Atlas

component Sprite { atlas: handle<Atlas>, index: u16, width: f32, height: f32, red: u8, green: u8, blue: u8, alpha: u8, layer: i16 }
component TileChunk { atlas: handle<Atlas>, tileSize: f32, tiles: [u16; 1024], layer: i16 }
```

- `oly/render2d/atlas.hpp`:

```cpp
namespace oly::render2d {
  struct AtlasRectangle {
    uint16_t x;
    uint16_t y;
    uint16_t width;
    uint16_t height;

    friend bool operator==(const AtlasRectangle&, const AtlasRectangle&) = default;
  };

  // pixels is RGBA8, row-major, width * height * 4 bytes. Each load, a hot reload included, takes a new revision from a
  // process-wide counter, so a revision names one loaded content.
  struct Atlas {
    std::vector<AtlasRectangle> rectangles;
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> pixels;
    uint64_t revision = 0;
  };

  // ".atlas". The Plugin calls it; a tool or a test with its own AssetServer calls it too.
  void registerAtlasLoader(assets::AssetServer& server);
}
```

- File format (document it in `render2d.md`, little-endian): `u32` magic `0x41584E45` (bytes `45 4E 58 41`), `u32` count,
  count × (`u16` x, y, width, height), then a BMP file (anything `SDL_LoadBMP_IO` reads), converted to
  `SDL_PIXELFORMAT_RGBA32`. A truncated header fails with `"the atlas is truncated or malformed"`; a bad bitmap fails with
  `"the atlas bitmap does not load: <SDL error>"`.
- Test support (`render2d_testing`): `std::vector<std::byte> makeAtlasFile(std::span<const oly::render2d::AtlasRectangle>
  rectangles, uint32_t width, uint32_t height, Rgba fill)`, which builds the BMP with `SDL_CreateSurface` and
  `SDL_SaveBMP_IO` on a dynamic memory stream.
- The revision counter: a function-local `static std::atomic<uint64_t>` in `atlas.cpp` (loaders run on loader threads).

- [ ] **Step 1: Write the failing tests in `tests/atlas.cpp`** (no window; `MemorySource` from `oly/assets/memory_source.hpp`)

```cpp
TEST_CASE("an atlas file loads its rectangles and RGBA8 pixels") {
  CHECK(atlas->width == 4);
  CHECK(atlas->height == 2);
  CHECK(atlas->rectangles == std::vector<AtlasRectangle>{{0, 0, 2, 2}, {2, 0, 2, 2}});
  CHECK(atlas->pixels.size() == 4 * 2 * 4);
  CHECK(atlas->pixels[0] == 255); // fill {255, 0, 0, 255}
  CHECK(atlas->pixels[1] == 0);
}

TEST_CASE("a truncated atlas fails with its reason") {
  CHECK(server.state(handle.untyped) == oly::assets::LoadState::Failed);
  CHECK(server.error(handle.untyped) == "the atlas is truncated or malformed");
}

TEST_CASE("two loads of the same file take two different revisions") {
  CHECK(first.revision != second.revision);
}
```

Register: `oly_add_test(MODULE render2d NAME atlas SOURCES atlas.cpp support/atlas_file.cpp)` with
`SDL_VIDEO_DRIVER=dummy` (no GPU needed; runs everywhere).

- [ ] **Step 2: Run them and see them fail** — `./spur dev ctest --preset debug-asan -R render2d.atlas`; expected: build
  error, `oly/render2d/atlas.hpp` not found.
- [ ] **Step 3: Implement the schema, `atlas.hpp`, `atlas.cpp` and the registration in `Plugin::install`.**
- [ ] **Step 4: Run them and see them pass** — 3 cases pass; `render2d.device` still passes.
- [ ] **Step 5: Docs and commit** — `git commit -m "feat(render2d): the Atlas asset and its loader"`

---

### Task 3: Extraction, versions and the chunk plan (gate 1)

**Files:**
- Create: `plugins/render2d/native/src/draw_list.hpp`, `src/extraction.cpp` (the `Extract` system),
  `src/chunk_versions.hpp/.cpp` (the ledger), `src/chunk_residency.hpp/.cpp` (the plan)
- Modify: `include/oly/render2d/plugin.hpp`, `src/plugin.cpp`
- Create: `tests/chunks.cpp`, `tests/sprites.cpp`
- Modify: `docs/reference/plugins/render2d.md` (components, `View`, `Statistics`, `installWithoutDevice`),
  `docs/reference/glossary.md` (sprite, tile chunk), `CHANGELOG.md`

**Interfaces:**
- Produces, added to `oly/render2d/plugin.hpp`:

```cpp
namespace oly::render2d {
  inline constexpr uint32_t ChunkSide = 32;
  inline constexpr uint32_t ChunkTiles = ChunkSide * ChunkSide;
  inline constexpr uint16_t EmptyTile = 0xFFFF;

  struct ViewCenter {
    float x;
    float y;
  };

  // A frame resource. World point center lands on the logical area's center, scaled by zoom; with no center the logical
  // area's center is used, so world units are logical units.
  struct View {
    float zoom = 1.0f;
    std::optional<ViewCenter> center;
  };

  // A frame resource, rewritten by each frame's render: what that frame drew and uploaded.
  struct Statistics {
    uint32_t sprites = 0;
    uint32_t chunksUploaded = 0;
    uint64_t bytesUploaded = 0;
    uint32_t chunksFreed = 0;
    uint32_t residentChunks = 0;
    uint64_t renderNanoseconds = 0;
    bool measureGpu = false;
    uint64_t gpuNanoseconds = 0;
  };

  // The snapshot, its Extract system and the chunk plan in app::Render, with no device: nothing reaches a GPU and
  // Statistics still counts what would be uploaded. For tests and tools; the Plugin calls it when there is a window.
  void installWithoutDevice(app::Engine& engine);
}
```

  with `static_assert(std::tuple_size_v<decltype(TileChunk::tiles)> == ChunkTiles)` in `plugin.cpp`.
- Produces, in `src/draw_list.hpp` (namespace `oly::render2d::detail`), what Task 4 reads:

```cpp
struct SpriteInstance {
  float x;
  float y;
  float width;
  float height;
  float angle;
  uint32_t rectangle;
  uint32_t color; // RGBA8, red in the low byte
  float padding;
};

struct DrawnSprite {
  SpriteInstance instance;
  assets::UntypedHandle atlas;
  int16_t layer;
};

struct ExtractedChunk {
  ecs::Entity entity;
  assets::UntypedHandle atlas;
  float originX;
  float originY;
  float tileSize;
  int16_t layer;
  uint64_t version;
  std::array<uint16_t, ChunkTiles> tiles;
};

struct ExtractedAtlas {
  assets::UntypedHandle handle;
  uint64_t revision;
  uint32_t width;
  uint32_t height;
  std::vector<uint8_t> pixels;
  std::vector<AtlasRectangle> rectangles;
};

struct DrawList {
  std::vector<DrawnSprite> sprites;
  std::vector<ExtractedChunk> chunks;
  std::unordered_map<uint64_t, uint32_t> chunkOfEntity; // Entity bits → index in chunks
  std::vector<ExtractedAtlas> atlases;
};
```

  `SpriteInstance` is 32 bytes and matches the std430 struct in Task 4's shader (`static_assert` its size).
- `ChunkVersions` (frame resource, written only by the `Extract` system):
  `uint64_t versionOf(ecs::Entity entity, std::span<const uint16_t, ChunkTiles> tiles)` — returns the entity's version,
  moving it (from a counter) when the tiles differ from the last tiles it was given or the entity is new;
  `void forgetAllExcept(const DrawList& drawList)`.
- `ChunkResidency` (frame resource, CPU only):
  `void plan(const DrawList& front, Statistics& statistics)` fills `std::span<const uint32_t> uploads() const` (indices into
  `front.chunks`) and `std::span<const ecs::Entity> frees() const`, and keeps entity → uploaded version.
- Systems, all registered by `installWithoutDevice`: `addSnapshot<DrawList>()`; `extractDrawList` in `app::Extract`;
  `planChunks(Extracted<detail::DrawList>, FrameRes<ChunkResidency>, FrameRes<Statistics>)` in `app::Render`, named
  `"render2d.planChunks"`. `Statistics`, `View`, `ChunkVersions`, `ChunkResidency` are inserted as frame resources.

Why the ledger: the back instance is two extractions old, so the same edit shows up as `Changed<TileChunk>` in both
instances. A version per instance would differ between them and the plan would upload every frame; a version that moves
only when the tiles differ from the last extracted tiles is the same in both. Write that reason as the comment on
`ChunkVersions`.

`extractDrawList` does, in order (each its own function):
1. **Sprites:** clear `sprites`; for each `Sprite` with a `WorldTransform` whose atlas is loaded
   (`Assets<Atlas>::get`) and whose `index < rectangles.size()`: push `{x, y, width * scaleX, height * scaleY, angle,
   index, packed tint}`. Note each atlas used.
2. **Changed chunks:** `Query<const TileChunk, Changed<TileChunk>>` with the entity: for an entity already in the back
   instance, copy the tiles and take `versionOf`.
3. **Membership:** every `TileChunk` with a `WorldTransform`: insert the missing ones (tiles copied, `versionOf`), refresh
   origin (`x`, `y`; the chunk ignores angle and scale), `tileSize`, `layer`, `atlas`; mark seen. Swap-remove unseen
   entries and fix `chunkOfEntity`; `ChunkVersions::forgetAllExcept`. Note each atlas used.
4. **Atlases:** for each noted atlas that is loaded, copy pixels and rectangles only when the back entry's revision differs;
   drop entries no longer noted.

`planChunks`: a front chunk is planned for upload when not resident or its version differs from the resident one; a
resident entity absent from the front `DrawList` is planned for freeing. `Statistics`: `chunksUploaded`, `bytesUploaded`
(`uploads × ChunkTiles × 2`), `chunksFreed`, `residentChunks`, `sprites` (front sprites); all reset each frame.

- [ ] **Step 1: Write the failing tests in `tests/chunks.cpp`** (no window, `installWithoutDevice`, each case run in two
  `SUBCASE`s: `EngineConfig{.pipelined = false}` and `{.threadCount = 2, .pipelined = true}`; one fixed step per frame,
  `t += 1.0 / 60`; chunks are entities with `essentials2d::Position` and `TileChunk`; edits happen in a `FixedStep` system
  through `Lookup<TileChunk>` or `Commands` at a given step)

```cpp
TEST_CASE("N chunks upload once, then nothing while they do not change") {
  CHECK(firstNonZeroUploads == 3);
  CHECK(totalUploads == 3); // over 12 frames
  CHECK(totalBytes == 3 * 2048);
}

TEST_CASE("changing one tile of one chunk uploads that chunk exactly once") {
  CHECK(uploadsAfterEdit == 1); // summed over the 10 frames after the edit
  CHECK(framesWithUploads == 1);
}

TEST_CASE("a write that leaves the tiles as they were uploads nothing") {
  CHECK(uploadsAfterWrite == 0);
}

TEST_CASE("a destroyed chunk entity is freed") {
  CHECK(freedAfterDestroy == 1);
  CHECK(statistics.residentChunks == 2);
}

TEST_CASE("a chunk entity that loses its TileChunk is freed") {
  CHECK(freedAfterRemove == 1);
}

TEST_CASE("a chunk destroyed and another spawned in the same step free one and upload one") {
  CHECK(freed == 1);
  CHECK(uploaded == 1);
  CHECK(statistics.residentChunks == 3);
}
```

- [ ] **Step 2: Write the failing tests in `tests/sprites.cpp`** (no window; `render2d::Plugin` for the loader plus
  `installWithoutDevice`; atlas bytes from `makeAtlasFile` in a `MemorySource` with two rectangles)

```cpp
TEST_CASE("a sprite is counted from the frame its atlas is loaded") {
  CHECK(spritesBeforeLoad == 0);
  CHECK(spritesAfterLoad == 1);
}

TEST_CASE("a sprite whose atlas failed to load is not drawn") {
  CHECK(statistics.sprites == 0);
}

TEST_CASE("a sprite whose index is past its atlas's rectangles is not drawn") {
  CHECK(statistics.sprites == 1); // two sprites, indices 1 and 2
}

TEST_CASE("a sprite with no WorldTransform is not drawn") {
  CHECK(statistics.sprites == 0);
}
```

Register both with `oly_add_test(MODULE render2d NAME ... SUPPORT engine/runtime/ecs/tests/support)`, driver `dummy`,
outside the cross-compiling guard.

- [ ] **Step 3: Run them and see them fail** — expected: build error, `installWithoutDevice` not declared.
- [ ] **Step 4: Implement `draw_list.hpp`, `chunk_versions`, `chunk_residency`, `extraction.cpp`, `installWithoutDevice`.**
  The vectors keep their capacity between frames; no allocation per frame once warm, except a new chunk's map entry.
- [ ] **Step 5: Run them and see them pass** — all cases in both subcases; `render2d.*` green;
  `./spur tsan-test` passes (it runs the pipelined subcases under ThreadSanitizer).
- [ ] **Step 6: Docs and commit** — `git commit -m "feat(render2d): sprites and tile chunks, extracted and planned"`

---

### Task 4: The GPU draw

**Files:**
- Create: `plugins/render2d/native/shaders/sprite.vert`, `shaders/tile.vert`, `shaders/sprite.frag`
- Create: `plugins/render2d/native/cmake/embed_spirv.cmake`
- Create: `src/renderer.hpp`, `src/renderer.cpp` (pipelines, sampler, atlas textures, chunk buffers, the sprite buffer)
- Modify: `CMakeLists.txt` (compile and embed the shaders), `include/oly/render2d/device.hpp` (owns the renderer),
  `src/device.cpp`, `src/plugin.cpp`
- Create: `tests/draw.cpp`
- Modify: `docs/reference/plugins/render2d.md` (draw order, view, letterbox), `CHANGELOG.md`

**Interfaces:**
- Consumes: `detail::DrawList`, `ChunkResidency::uploads()/frees()`, `Statistics`, `View` (Task 3); `Device` (Task 1).
- `Device` owns `std::unique_ptr<detail::Renderer>` (forward-declared in the header) and exposes
  `detail::Renderer& renderer()`; the destructor resets it before releasing the device, so no GPU object outlives it.
- `detail::Renderer`: `void upload(ecs::Entity entity, std::span<const uint16_t, ChunkTiles> tiles)`,
  `void free(ecs::Entity entity)`, `void draw(Device& device, const DrawList& drawList, const View& view)`.
- System `drawFrame(FrameRes<Device>, Extracted<detail::DrawList>, FrameRes<ChunkResidency>, FrameRes<const View>,
  FrameRes<Statistics>)` in `app::Render`, `"render2d.drawFrame"`, `.after<&planChunks>()`. It runs the plan's frees and
  uploads, then `draw`, and writes `Statistics::renderNanoseconds` (steady clock around itself).
- `Plugin::install`: always `registerAtlasLoader`; with a `native_host::Window` frame resource also the device provider and
  `installWithoutDevice` and `drawFrame`.
- Build: `find_program(OLY_GLSLANG glslangValidator REQUIRED)`; per shader a custom command
  `glslangValidator -V --target-env vulkan1.0 -o <name>.spv <name>` then `cmake -P embed_spirv.cmake` writing
  `<binary dir>/render2d_shaders/<name>.spv.hpp` with `inline constexpr unsigned char <Name>Spirv[] = {...};`.

The shader contract (the only non-obvious math; SDL's SPIR-V resource sets: vertex storage buffers in set 0, vertex
uniforms in set 1, fragment samplers in set 2):

```glsl
// sprite.vert: instance i reads sprites[i] (SpriteInstance, std430), vertex v in 0..5 picks a corner.
const vec2 corners[6] = vec2[](vec2(-0.5, -0.5), vec2(0.5, -0.5), vec2(0.5, 0.5), vec2(-0.5, -0.5), vec2(0.5, 0.5), vec2(-0.5, 0.5));

vec2 world = sprite.position + rotate(sprite.angle) * (corner * sprite.size);
vec2 logical = (world - view.center) * view.zoom + view.logicalSize * 0.5;
gl_Position = vec4(logical.x / view.logicalSize.x * 2.0 - 1.0, 1.0 - logical.y / view.logicalSize.y * 2.0, 0.0, 1.0);
uv = (rectangle.xy + (corner + 0.5) * rectangle.zw) / view.atlasSize;

// tile.vert: instance i is tile (i % 32, i / 32) of the chunk; its index is the i-th u16 of the chunk's buffer.
// An index >= view.rectangleCount (EmptyTile included) puts all six vertices at one point: nothing is drawn.
vec2 world = view.origin + (vec2(i % 32, i / 32) + corner + 0.5) * view.tileSize;
```

Uniform block (vertex, pushed per draw): `center`, `zoom`, `logicalSize`, `atlasSize`, `origin` (zero for sprites),
`tileSize`, `rectangleCount`. The rectangles of an atlas live in a storage buffer created with its texture. Fragment:
`texture(atlas, uv) * tint` (tiles: white). Sampler nearest, clamp to edge. Alpha blending on.

Draw: one render pass on `device.target()` with `SDL_GPU_LOADOP_LOAD`, viewport
`app::letterbox(device.targetSize(), device.logicalSize())`. Per layer ascending: the chunks of that layer, then the sprite
runs of that layer. Sprites: order a reused index vector with `std::sort` on (layer, atlas, extraction index) only when it
is not already ordered; upload all instances through a cycled transfer buffer (grown by doubling) before the pass; each run
of one atlas is one `SDL_DrawGPUPrimitives(pass, 6, count, 0, first)`. Chunk: 1 024 instances with its buffer bound.
Atlas textures: keyed by handle, re-created when the front entry's revision differs; released when the front no longer
names the handle.

- [ ] **Step 1: Write the failing tests in `tests/draw.cpp`** (window 320 × 200, logical 160 × 200, so the logical area is
  x 80..240 at scale 1; atlas 2 × 2 of one color, rectangle `{0, 0, 2, 2}`; `addTargetCapture<oly::app::Render>`;
  3 frames before reading)

```cpp
TEST_CASE("a sprite is drawn at its WorldTransform in the letterboxed logical area") {
  CHECK(capturedPixel(engine, 80 + 40, 50) == red); // sprite at (40, 50), 10 x 10
  CHECK(capturedPixel(engine, 10, 100) == black); // letterbox bar
  CHECK(capturedPixel(engine, 80 + 100, 150) == black);
}

TEST_CASE("a tile chunk draws its tiles and an empty tile draws nothing") {
  CHECK(capturedPixel(engine, 80 + 2, 2) == red); // tiles[0] = 0, tileSize 4, chunk at (0, 0)
  CHECK(capturedPixel(engine, 80 + 6, 2) == black); // tiles[1] = EmptyTile
}

TEST_CASE("a tile index past the atlas's rectangles draws nothing") {
  CHECK(capturedPixel(engine, 80 + 2, 2) == black); // tiles[0] = 7, one rectangle
}

TEST_CASE("the view's center and zoom move the picture") {
  CHECK(capturedPixel(engine, 160, 100) == red); // View{2.0f, ViewCenter{40, 50}}, sprite at (40, 50)
}

TEST_CASE("a higher layer draws over a lower one whatever the spawn order") {
  CHECK(capturedPixel(engine, 80 + 40, 50) == green); // green layer 1 spawned before red layer 0
}

TEST_CASE("changing the atlas file redraws with its new pixels") {
  CHECK(before == red);
  CHECK(after == blue); // FileSource in a temporary folder, file rewritten, server.pollNow(), 3 frames
}
```

Register inside the cross-compiling guard with `SDL_VIDEO_DRIVER=offscreen`.

- [ ] **Step 2: Run them and see them fail** — expected: every pixel black (nothing draws yet).
- [ ] **Step 3: Implement the shaders, `embed_spirv.cmake`, `Renderer`, `drawFrame` and the install.**
- [ ] **Step 4: Run them and see them pass** — `./spur dev ctest --preset debug-asan -R render2d --output-on-failure`; all
  `render2d.*` green. `./spur windows-test` builds the plugin (shaders compiled) and runs `render2d.atlas`, `.chunks`,
  `.sprites`.
- [ ] **Step 5: Docs and commit** — `git commit -m "feat(render2d): draw sprites and tile chunks on the GPU"`

---

### Task 5: `inspector_imgui` on `render2d`'s device

**Files:**
- Modify: `cmake/Dependencies.cmake` (add `${imgui_SOURCE_DIR}/backends/imgui_impl_sdlgpu3.cpp` to `oly_imgui`; keep
  `imgui_impl_sdlrenderer3.cpp` only if something still includes it — nothing will, so remove it)
- Modify: `plugins/inspector_imgui/native/CMakeLists.txt` (`PLUGINS inspector render2d`)
- Modify: `plugins/inspector_imgui/native/include/oly/inspector_imgui/plugin.hpp` (comment: draws on `render2d::Device`)
- Modify: `src/plugin.cpp`, `src/frontend.hpp`, `src/frontend.cpp`
- Modify: `tests/CMakeLists.txt`, `tests/overlay.cpp`
- Modify: `docs/reference/plugins/inspector-imgui.md`, `CHANGELOG.md` (`### Changed`: the inspector needs `render2d`)

**Interfaces:**
- Consumes: `render2d::Device::gpu()`, `commandBuffer()`, `target()`, `targetFormat()` (Task 1).
- `Frontend(app::Engine&, native_host::Window&, render2d::Device&, inspector::Plugin&)`; `buildPanel` and `drawOverlay`
  take `FrameRes<render2d::Device>`.
- Init: `ImGui_ImplSDL3_InitForSDLGPU(window)` (keep the two hint save/restore around it), then `ImGui_ImplSDLGPU3_Init`
  with `{Device = gpu(), ColorTargetFormat = targetFormat(), MSAASamples = SDL_GPU_SAMPLECOUNT_1}`.
- `build`: `ImGui_ImplSDLGPU3_NewFrame()` replaces the SDL renderer's. `submit`: prepare the draw data on
  `commandBuffer()` outside any pass (the function is spelled `Imgui_ImplSDLGPU3_PrepareDrawData` in `v1.91.9b`: check the
  pinned header), then one render pass on `target()` with `SDL_GPU_LOADOP_LOAD` and `ImGui_ImplSDLGPU3_RenderDrawData`.
  The pass has the full target as viewport: the panel draws in window pixels.
- Shutdown: `ImGui_ImplSDLGPU3_Shutdown()` before `ImGui_ImplSDL3_Shutdown()`.

- [ ] **Step 1: Move the tests first** — in `overlay.cpp`, `Session::startEngine` installs `render2d::Plugin`;
  `readPixels` becomes `addTargetCapture<oly::inspector_imgui::Overlay>` and `capturedPixel` at (20, 20) and (20, 350).
  Delete `TEST_CASE("the game's logical presentation survives the overlay")`: it guarded the `SDL_Renderer`'s logical
  presentation, which no longer exists (say so in the commit). `tests/CMakeLists.txt`: add `support/target_capture.cpp`
  from render2d's tests through `SUPPORT plugins/render2d/native/tests/support`, `SDL_VIDEO_DRIVER=offscreen`, and the
  cross-compiling guard.
- [ ] **Step 2: Run them and see them fail** — expected: build error, `Frontend` takes `sdl_renderer::Device`.
- [ ] **Step 3: Implement the frontend on the SDL_GPU backend.**
- [ ] **Step 4: Run them and see them pass** — `./spur dev ctest --preset debug-asan -R "inspector_imgui|render2d|sdl_renderer"`;
  every remaining overlay case passes; `sdl_renderer.device` still passes; the template's `consumer-native` still builds
  (`./spur consumer-native`).
- [ ] **Step 5: Docs and commit** — `git commit -m "feat(inspector_imgui): draw on render2d's device"`

---

### Task 6: The Enxame draws through `render2d`

**Files:**
- Modify: `games/enxame/cmake/game.cmake` (`PLUGINS physics2d camera2d waves railgun render2d inspector_imgui`;
  `enxame.headless` gets `SDL_VIDEO_DRIVER=offscreen` and the cross-compiling guard; `enxame_unit` adds
  `desktop/terrain_chunks.cpp desktop/window_sprites.cpp`)
- Modify: `games/enxame/enxame.oly` (remove `asset Atlas`)
- Modify: `games/enxame/native/assets.hpp`, `native/assets.cpp` (drop `game::Atlas`, `loadAtlas`, `decodePixels` and the
  SDL includes; the tileset calls `context.dependOn<oly::render2d::Atlas>`; `registerAssetLoaders` no longer registers
  `.atlas`)
- Create: `games/enxame/desktop/terrain_chunks.hpp/.cpp`, `desktop/window_sprites.hpp/.cpp`
- Modify: `games/enxame/desktop/window_game.cpp` (drop `drawMap`, `drawEntities`, `addDrawExtraction` and the SDL
  include; `draw_snapshot.*` stays for `render_workload.cpp`)
- Modify: `games/enxame/tests/unit.cpp` (`game::Atlas` → `oly::render2d::Atlas`, `.sprites` → `.rectangles`; the fixture
  calls `oly::render2d::registerAtlasLoader` beside `registerAssetLoaders`; new cases below)

**Interfaces:**
- Consumes: `Sprite`, `TileChunk`, `ChunkSide`, `EmptyTile`, `View`, `ViewCenter`, `Atlas`, `registerAtlasLoader`.
- `terrain_chunks.hpp` (namespace `enxame`):
  - `struct TerrainVersion { uint32_t synced = 0; };` — a World resource of the window build only.
  - `void createTerrainChunks(oly::app::Engine& engine, oly::assets::Handle<oly::render2d::Atlas> atlas)` — one entity per
    32 × 32 block of the `TileMap` (4 × 4 for 128 × 128), `Position` at the block's corner, `TileChunk` filled by
    `terrainTile`, layer 0; inserts `TerrainVersion{map.version()}`.
  - `uint16_t terrainTile(const TileMap& map, TilePosition tile)` — base `1`, blocked `2`, open `EmptyTile` (outside the
    map: `EmptyTile`).
  - `void syncTerrainChunks(oly::app::Res<const TileMap> map, oly::app::Res<TerrainVersion> version,
    oly::app::Query<const oly::essentials2d::Position, const oly::render2d::TileChunk> chunks,
    oly::app::Lookup<oly::render2d::TileChunk> writable)` — returns at once when `version->synced == map->version()`;
    otherwise recomputes each chunk's tiles (block from `Position` / (`ChunkSide` × tile size)) and writes through
    `writable.get` only the chunks whose tiles differ, then stores the version. Registered in `app::UpdateAfter` (after
    `placeTurret`, which is in `UpdateBefore`).
- `window_sprites.hpp`: `struct WindowAtlas { oly::assets::Handle<oly::render2d::Atlas> handle; };` (World resource) and
  `void attachSprites(...)` in `app::UpdateAfter`: for each tag of the old `draw_snapshot.cpp` table (enemy, turret,
  projectile, belt item, assembler, vehicle, vehicle turret, railgun slug), entities `With<Tag>, Without<Sprite>` get, by
  `Commands::add`, a `Sprite` with the table's size as width and height, white tint, layer 1, and rectangle index
  `kind % 4` of the placeholder atlas.
- `window_game.cpp` `onStart`: after `createWorld`, provide the `"enxame"` `FileSource` when the scenario is neither
  `Playable` nor `S7` (only those two provide it in `configureScenario`), load `AtlasPath` as `render2d::Atlas`, insert
  `WindowAtlas`, call `createTerrainChunks` when the World has a `TileMap`, register `attachSprites` and
  `syncTerrainChunks`; add a Frame phase `ViewFromCamera` `.after<camera2d::LateView>().before<app::Render>()` with
  `copyLateCamera(FrameRes<const camera2d::LateCamera>, FrameRes<render2d::View>)` writing `{zoom, ViewCenter{x, y}}`.

Creation and edits happen in `onStart` and in fixed steps from the `TileMap`, never when a load finishes: the window game
stays deterministic.

- [ ] **Step 1: Write the failing cases in `tests/unit.cpp`** (its own harness: a function per case, called from `main`)

```cpp
void terrainChunksCoverTheMap() {
  // a 128 x 128 TileMap from seed 5 → 16 chunk entities; the tile under the base is 1, a blocked tile 2, an open one EmptyTile
}

void placingATurretRewritesOnlyItsChunk() {
  // block one open tile, run syncTerrainChunks once: exactly one chunk is Changed and holds 2 at that tile
}

void anUnchangedMapWritesNoChunk() {
  // syncTerrainChunks with the same version: no chunk is Changed
}
```

- [ ] **Step 2: Run them and see them fail** — `./spur native-games-test`; expected: build error, `terrain_chunks.hpp`
  not found.
- [ ] **Step 3: Implement the atlas move, `terrain_chunks`, `window_sprites` and the new `onStart`.**
- [ ] **Step 4: Run the whole native games suite and see it pass** — `./spur native-games-test`. Every `enxame.hash.*`,
  `enxame.save.*`, `enxame.streaming.*`, `enxame.waves.*` passes unchanged; `enxame.unit` and `enxame.headless` pass. If a
  headless number moves (memory of a scenario: `render2d` now inserts `Assets<render2d::Atlas>` into every World), stop
  and report it.
- [ ] **Step 5: Commit** — `git commit -m "feat(enxame): draw the window through render2d"`

---

### Task 7: Measurement, the window checks and the remaining docs (gates 2–5)

**Files:**
- Modify: `plugins/render2d/native/src/device.cpp`, `include/oly/render2d/device.hpp` (GPU time when
  `Statistics::measureGpu`)
- Modify: `games/enxame/native/command_line.hpp/.cpp` (`--frame-report <path>`, window only),
  `games/enxame/desktop/window_game.hpp/.cpp` (`setWindowScenario` takes the report path)
- Create: `games/enxame/desktop/frame_report.hpp/.cpp`
- Create: `docs/reference/benchmarks/enxame/render2d-window.md`; Modify: `docs/reference/benchmarks/README.md`
- Modify: `docs/explanation/architecture/decisions.md`, `docs/reference/limits.md`, `docs/reference/errors.md`,
  `docs/reference/glossary.md` (if any term is missing), `CHANGELOG.md`

**Interfaces:**
- `Device`: `void setMeasureGpu(bool)` and `uint64_t lastGpuNanoseconds() const noexcept`. With measuring on, `present`
  submits with `SDL_SubmitGPUCommandBufferAndAcquireFence` and keeps the submit time; the next `beginFrame` waits on that
  fence (`SDL_WaitForGPUFences`), stores now − submit time, and releases it. This is "submit to fence signaled", an upper
  bound of GPU time that includes queue wait: SDL3's GPU API has no timestamp query **[confirm in the pinned
  `SDL_gpu.h`; write what was measured]**. `drawFrame` copies `measureGpu` in and `gpuNanoseconds` out each frame.
- `FrameReport` (frame resource of the window build, inserted only with `--frame-report`): a system in a Frame phase
  after `app::Render` records the frame period (steady clock between calls) and the frame's `render2d::Statistics`; its
  destructor writes JSON: `frames`, `periodP50`, `periodP99`, `renderP50`, `gpuP50`, `uploadedChunks`, `framesWithUploads`,
  `uploadedBytes`, `sprites` (last frame). It sets `Statistics::measureGpu = true` at insertion.

- [ ] **Step 1: Write the failing test** — `enxame.usage.frame_report_needs_window` through `enxame_expect_exit`:
  `--headless --scenario S1 --size 1000 --frame-report a.json --commit test --out @OUT@` exits 64 with
  `"--frame-report is for the window"`.
- [ ] **Step 2: Run it and see it fail**, then implement the option, `FrameReport` and the GPU fence timing; run
  `./spur native-games-test` and see it pass.
- [ ] **Step 3: Windows build of the Enxame** — the MinGW release preset through `./spur windows`; copy the binary and its
  `assets/` folder to the Windows host.
- [ ] **Step 4: Gate 2 and 6b-0's gate 1, by eye, on Windows** (the user runs them; record what was seen):
  the Enxame playable window shows the quadrant sprites for entities and the terrain chunks; a click places a turret whose
  tile turns to the blocked sprite; W/A/S/D and Q/E pan and zoom; the window resized to a non 16:9 size letterboxes; the
  inspector panel opens and editing a `Sprite` field changes the drawn entity. The template still draws through
  `sdl_renderer`, letterboxed.
- [ ] **Step 5: Gate 3 on Windows** — prepare a second atlas file with other colors (same format, e.g. written once by
  `makeAtlasFile`'s logic in a scratch program, or the current file with its bitmap edited in an image tool). With the
  playable window open, copy it over `assets/enxame.atlas`; the drawn sprites change without a restart. Task 4's test
  already proves the same path automatically.
- [ ] **Step 6: Gate 4 on Windows** — release build:
  `enxame --scenario S1 --size 100000 --frames 1800 --frame-report s1.json`, and
  `enxame --frame-report playable.json` while placing turrets. Write `render2d-window.md`: commit, machine, both JSON
  summaries, the note "absolute numbers, Windows outside Docker, not gated", what GPU time measures, and whether
  `renderP50` removes 6a's overlap (compare with the period).
- [ ] **Step 7: Gate 5** — `./spur test`, `./spur native-games-test`, `./spur tsan-test`, `./spur windows-test`,
  `./spur format-check`, `./spur consumer-test`: all pass; `essentials3d` tests green.
- [ ] **Step 8: Docs and commit** — the `decisions.md` row ("a game draws by components; `render2d` owns extraction and
  draw"), `limits.md` (no `render2d` on `web`), `errors.md` (the new loader errors and any new `OLY_ASSERT`), CHANGELOG.
  `git commit -m "docs(render2d): window measurement and phase 6b docs"`
