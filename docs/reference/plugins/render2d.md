# render2d

[Reference](../../README.md#reference) · [Plugins](README.md)

The 2D renderer of the native host: a `GpuDevice` over SDL3's GPU API (Vulkan, SPIR-V). A game that draws with `render2d` turns it on.

## Turn it on

`PLUGINS render2d` in `oly_add_game` of a `native` game ([CMake](../cmake.md)). It depends on `essentials2d`.

| | |
|---|---|
| CMake target | `oly::render2d` |
| C++ namespace and headers | `oly::render2d`, `oly/render2d/plugin.hpp`, `oly/render2d/device.hpp`, `oly/render2d/triangles.hpp` |
| environments | `native`, with the native host; not on `web` |

## What it provides

Installing the plugin provides the `GpuDevice` role as `"render2d"` ([Frame services](../cpp/engine-and-systems.md#frame-services)). With no `HostWindow` (a headless run) the factory returns null, the role has no provider and the frames run with no bracket. A headless run also gets the [triangle list](#the-triangle-list) and its two phases' systems, so a game that fills the list runs with no window.

### `Device`

```cpp
class Device final : public app::GpuDevice {
 public:
  explicit Device(app::HostWindow& window); // throws std::runtime_error with SDL's message
  SDL_GPUDevice* gpu() const noexcept;
  SDL_GPUCommandBuffer* commandBuffer() const noexcept;
  SDL_GPUTexture* target() const noexcept;
  SDL_GPUTextureFormat targetFormat() const noexcept;
  app::Extent targetSize() const noexcept;
  app::Extent logicalSize() const noexcept;
  void setMeasureGpu(bool measure) noexcept;
  uint64_t lastGpuNanoseconds() const noexcept;
  void setVsync(bool enabled) noexcept override;
  bool vsync() const noexcept override;
  void setFrameReceiver(app::FrameReceiver* receiver) noexcept override;
  bool beginFrame() override;
  void present() override;
};
```

A draw system takes `FrameRes<oly::render2d::Device>`. Every pass of a frame draws into `target()`, a texture of the window's pixel size (`R8G8B8A8_UNORM`), on `commandBuffer()`; `present` blits it to the swapchain and submits.

- `beginFrame` returns `false`, and the frame phases do not run, when the window is minimized, has no pixels or gives no swapchain texture. Otherwise it re-creates `target()` if the window's pixel size changed, clears it to black and returns `true`.
- `beginFrame` and `present` throw `std::runtime_error` when SDL fails to change the present mode, to acquire the swapchain texture or to submit the frame ([Errors](../errors.md#render2d)).
- The device asks for SPIR-V shaders only, and opens with vsync on: `present` waits for the display's refresh and the loop runs at its rate.
- `setVsync(false)` presents in mailbox mode, or in immediate mode, which can tear, where the window has no mailbox; both let the loop run as fast as the frames allow. A window with neither keeps vsync. `setVsync(true)` turns it back on.
- A game does not call `setVsync`: it writes [`DisplaySettings::vsync`](../cpp/engine-and-systems.md#displaysettings), and the `Engine` passes a change to the device before the next `beginFrame`, on the thread that calls `frame`. `vsync()` is the mode in effect, not the last request. A game sets it at start the way [`sdl_renderer`](sdl-renderer.md#vsync) shows.
- With `setMeasureGpu(true)`, `present` takes a fence and the next `beginFrame` waits on it. `lastGpuNanoseconds` is the time from the submit until that wait returned: an upper bound of the frame's GPU time, with the queue wait and the CPU time between the two calls, because SDL 3.2's GPU API has no timestamp query. `render2d.drawFrame` sets it from `Statistics::measureGpu`.
- With a [frame receiver](../cpp/engine-and-systems.md#framereceiver), `present` copies `target()` to a download buffer, submits, waits for the GPU and calls the receiver, so each frame waits for its own GPU work. `lastGpuNanoseconds` is then the time of that wait, only while `setMeasureGpu` is on.
- The device dies after the plugins and before the window it draws on.

## The atlas

`oly::render2d::Atlas` is the asset of one image and its rectangles. The plugin registers its loader for `.atlas` when it is installed, unless one is already registered, with or without a window, so a headless run loads atlases too. A tool or a test with its own `AssetServer` calls `registerAtlasLoader(server)`.

```cpp
struct Atlas {
  std::vector<AtlasRectangle> rectangles; // x, y, width, height, in pixels
  uint32_t width = 0;
  uint32_t height = 0;
  std::vector<uint8_t> pixels; // RGBA8, row-major, width * height * 4 bytes
  uint64_t revision = 0;
};
```

Each load, a hot reload included, takes a new `revision` from a process-wide counter, so a revision names one loaded content. A loader of another plugin that builds an `Atlas` takes the value from `uint64_t nextAtlasRevision() noexcept`, which is safe from any thread.

### The `.atlas` file

Little-endian.

| Bytes | Content |
|---|---|
| 4 | magic `0x41584E45`, the bytes `45 4E 58 41` |
| 4 | `count`, the number of rectangles |
| `count` × 8 | `u16` x, y, width, height |
| the rest | a BMP file (anything `SDL_LoadBMP_IO` reads), converted to `SDL_PIXELFORMAT_RGBA32` |

| Error | When |
|---|---|
| `the atlas is truncated or malformed` | the magic is wrong or the header or the rectangles do not fit |
| `the atlas bitmap does not load: <SDL error>` | the bitmap is not a BMP SDL reads |
| `the atlas bitmap does not convert to RGBA8: <SDL error>` | SDL cannot convert it |

## Sprites and tile chunks

A game says what is drawn with two components of `render2d.oly`:

| Component | Fields | Drawn |
|---|---|---|
| `Sprite` | `atlas`, `index`, `width`, `height`, `red`, `green`, `blue`, `alpha`, `layer`, `depth` | rectangle `index` of the atlas, `width` × `height` world units times the scale, centered on the entity's `WorldTransform`; `layer` and `depth` place it in [the draw order](#the-draw-order) |
| `TileChunk` | `atlas`, `tileSize`, `tiles`, `layer` | 32 × 32 tiles (`ChunkSide`) of `tileSize` world units, from the corner at the entity's `WorldTransform` position; a tile is a rectangle index, `EmptyTile` (`0xFFFF`) draws nothing; angle and scale are ignored |

An entity with no `WorldTransform` is not drawn. A sprite whose atlas is not loaded, or whose `index` is past the atlas's rectangles, is not drawn.

The `Extract` system `render2d.extractDrawList` copies both components into a snapshot, and `render2d.planChunks` in `app::Render` decides the uploads: a chunk is uploaded when its entity is new or its tiles differ from the uploaded ones, and freed when the entity is destroyed or loses its `TileChunk`.

## The triangle list

`oly/render2d/triangles.hpp` declares what a game or a plugin fills to draw free triangles. `TriangleList` is a [snapshot](../cpp/engine-and-systems.md#snapshots) the plugin adds: an `Extract` system takes `app::ExtractInto<render2d::TriangleList>` and appends to it.

```cpp
struct Color { uint8_t red; uint8_t green; uint8_t blue; uint8_t alpha; };
enum class Blend : uint8_t { Alpha, Additive };
enum class Sampling : uint8_t { Nearest, Linear };
enum class Space : uint8_t { World, Screen };
struct Vertex { float x; float y; float u; float v; Color color; };
struct TriangleBatch { assets::Handle<Atlas> atlas; uint32_t firstIndex; uint32_t indexCount; int16_t layer; Blend blend; Sampling sampling; Space space; };
struct TriangleList { std::vector<Vertex> vertices; std::vector<uint32_t> indices; std::vector<TriangleBatch> batches; };
```

- `u` and `v` are pixels of the atlas. A batch with a null `atlas` is solid: its color is the vertex color.
- `World` goes through [`View`](#view), as sprites do. `Screen` is logical units from the top left. Both are clipped by the letterbox.
- A batch whose atlas is not loaded is not drawn. A batch that goes past `indices`, or an index that goes past `vertices`, stops with `OLY_ASSERT` ([Errors](../errors.md#render2d)).
- `Additive` adds the source color times its alpha to the target.
- The order is by `layer`; inside one layer the chunks, then the sprites, then the batches in the order of the list.

An extraction phase of your own that runs after `app::Extract` needs an order against `render2d::CollectAtlases`, or the first frame stops.

The plugin empties the list before `app::Extract`, so a game never clears it, and the vectors keep their capacity. Two systems that write it need an order between them, which is also the drawing order inside a layer.

| Phase or system | What it does |
|---|---|
| `render2d.clearTriangles` in `app::ExtractBefore` | empties the list |
| `render2d::CollectAtlases` | the extraction phase after `app::Extract`, declared in `plugin.hpp` |
| `render2d.checkTriangles` in `CollectAtlases` | the asserts above; with asserts off it does not walk the indices |
| `render2d.extractAtlases` in `CollectAtlases` | copies the atlases that sprites, chunks and batches name; only after `installWithoutDevice` or with a window |

### `View`

A frame resource the game writes to move the picture.

```cpp
struct View {
  float zoom = 1.0f;
  std::optional<ViewCenter> center; // ViewCenter { float x; float y; }
};
```

The world point `center` lands on the logical area's center, scaled by `zoom`. With no `center`, world units are logical units.

### `Statistics`

A frame resource each frame's render rewrites.

| Field | Content |
|---|---|
| `sprites` | sprites in the frame |
| `chunksUploaded`, `bytesUploaded` | chunks sent to the GPU in the frame, and their tile bytes |
| `chunksFreed` | chunks whose entity left in the frame |
| `residentChunks` | chunks held after the frame |
| `triangleVertices`, `triangleBatches` | the sizes of the [triangle list](#the-triangle-list), counted also with no device |
| `renderNanoseconds` | CPU time of the frame's draw system |
| `measureGpu` | the game sets it to measure the GPU time, off by default |
| `gpuNanoseconds` | `Device::lastGpuNanoseconds()` of an earlier frame; 0 before the first measurement |

### `installWithoutDevice`

```cpp
void installWithoutDevice(app::Engine& engine);
```

Adds the extraction, the triangle list, the chunk plan, `View` and `Statistics` with no device: nothing reaches a GPU and `Statistics` counts what would be uploaded. For tests and tools. Call it before the first frame and after the atlas loader is registered (`Plugin` or `registerAtlasLoader`).

## The draw

With a native window, `Plugin` also installs what `installWithoutDevice` does and the system `render2d.drawFrame` in `app::Render`. It uploads what the plan asks for and draws in one pass on `Device::target()`:

- in logical units, inside the letterboxed viewport of `app::letterbox(targetSize, logicalSize)`; nothing is drawn on the bars
- in [the draw order](#the-draw-order), with one draw call for each chunk, for each run of sprites that share a layer and an atlas, and for each batch of the [triangle list](#the-triangle-list) with indices
- chunks and sprites with nearest sampling and alpha blending, a sprite multiplied by its tint; a batch with its own sampling and blend, its atlas multiplied by the vertex color

An atlas texture is re-created when the asset's `revision` changes, so a hot reload is drawn without a restart. It is kept while the asset is loaded, also in frames where nothing names it.

An atlas over 16384 pixels on a side, or one the GPU cannot create a texture for, is not drawn: `render2d` logs it once and draws the rest.

### The draw order

What is drawn later covers what is drawn before. The order comes from the components and the entities alone: a spawn, a destroy or a change of archetype of another entity never swaps two sprites.

| Key | Order |
|---|---|
| 1. `layer` | lower first, chunks, sprites and batches together |
| 2. kind | the chunks of a layer, then its sprites, then its batches in the order of the list |
| 3. `depth`, sprites only | lower first; `-0.0` equals `0.0`, and a NaN is drawn last, after `+infinity` |
| 4. atlas, sprites only | by handle, so the sprites of one atlas and one depth go in one draw call |
| 5. entity | by index, then generation |

`depth` compares sprites of one layer only. It is not a position: it moves and scales nothing. A save from before the field loads with `depth` 0 ([A save from another build](../contract/save-and-restore.md#a-save-from-another-build)).

In a top-down game a sprite lower on the screen stands in front, and `y` grows downwards, so `depth` is `y`:

```cpp
void sortByY(oly::app::Query<oly::render2d::Sprite, const oly::essentials2d::WorldTransform> sprites) {
  sprites.each([](oly::render2d::Sprite& sprite, const oly::essentials2d::WorldTransform& transform) { sprite.depth = transform.y; });
}

engine.addSystem<&sortByY>(oly::app::UpdateAfter{}, "sortByY");
```

A sprite is centered on its position, so with sprites of different heights the depth of the feet is `transform.y + sprite.height * transform.scaleY / 2`.

Sprites of several atlases that alternate in depth cost one draw call for each change of atlas.

### Order against `render2d.drawFrame`

A game's own system in `app::Render` that takes `FrameRes<Device>` orders itself against it, with `.after("render2d.drawFrame")` or `.before(...)`; two writers of the device with no order stop the first frame.

The shaders are in the engine already compiled, so a build needs no shader compiler. Whoever changes a shader of `render2d` runs `./spur shaders`, which needs `glslangValidator` (the `dev` image has it), and commits the headers it writes; the test `render2d.shaders_current` fails when they differ.
