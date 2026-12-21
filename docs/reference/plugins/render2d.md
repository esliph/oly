# render2d

[Reference](../../README.md#reference) · [Plugins](README.md)

The 2D renderer of the native host: a `GpuDevice` over SDL3's GPU API (Vulkan, SPIR-V). A game that draws with `render2d` turns it on.

## Turn it on

`PLUGINS render2d` in `oly_add_game` of a `native` game ([CMake](../cmake.md)). It depends on `essentials2d`.

| | |
|---|---|
| CMake target | `oly::render2d` |
| C++ namespace and headers | `oly::render2d`, `oly/render2d/plugin.hpp`, `oly/render2d/device.hpp` |
| environments | `native`, with the native host; not on `web` |

## What it provides

Installing the plugin provides the `GpuDevice` role as `"render2d"` ([Frame services](../cpp/engine-and-systems.md#frame-services)). With no `HostWindow` (a headless run) the factory returns null, the role has no provider and the frames run with no bracket.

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
- The device dies after the plugins and before the window it draws on.

## The atlas

`oly::render2d::Atlas` is the asset of one image and its rectangles. The plugin registers its loader for `.atlas` whenever it is installed, with or without a window, so a headless run loads atlases too. A tool or a test with its own `AssetServer` calls `registerAtlasLoader(server)`.

```cpp
struct Atlas {
  std::vector<AtlasRectangle> rectangles; // x, y, width, height, in pixels
  uint32_t width = 0;
  uint32_t height = 0;
  std::vector<uint8_t> pixels; // RGBA8, row-major, width * height * 4 bytes
  uint64_t revision = 0;
};
```

Each load, a hot reload included, takes a new `revision` from a process-wide counter, so a revision names one loaded content.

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
| `Sprite` | `atlas`, `index`, `width`, `height`, `red`, `green`, `blue`, `alpha`, `layer` | rectangle `index` of the atlas, `width` × `height` world units times the scale, at the entity's `WorldTransform` |
| `TileChunk` | `atlas`, `tileSize`, `tiles`, `layer` | 32 × 32 tiles (`ChunkSide`) of `tileSize` world units, from the corner at the entity's `WorldTransform` position; a tile is a rectangle index, `EmptyTile` (`0xFFFF`) draws nothing; angle and scale are ignored |

An entity with no `WorldTransform` is not drawn. A sprite whose atlas is not loaded, or whose `index` is past the atlas's rectangles, is not drawn.

The `Extract` system `render2d.extractDrawList` copies both components into a snapshot, and `render2d.planChunks` in `app::Render` decides the uploads: a chunk is uploaded when its entity is new or its tiles differ from the uploaded ones, and freed when the entity is destroyed or loses its `TileChunk`.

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
| `renderNanoseconds` | CPU time of the frame's draw system |
| `measureGpu` | the game sets it to measure the GPU time, off by default |
| `gpuNanoseconds` | `Device::lastGpuNanoseconds()` of an earlier frame; 0 before the first measurement |

### `installWithoutDevice`

```cpp
void installWithoutDevice(app::Engine& engine);
```

Adds the extraction, the chunk plan, `View` and `Statistics` with no device: nothing reaches a GPU and `Statistics` counts what would be uploaded. For tests and tools. Call it before the first frame and after the atlas loader is registered (`Plugin` or `registerAtlasLoader`).

## The draw

With a native window, `Plugin` also installs what `installWithoutDevice` does and the system `render2d.drawFrame` in `app::Render`. It uploads what the plan asks for and draws in one pass on `Device::target()`:

- in logical units, inside the letterboxed viewport of `app::letterbox(targetSize, logicalSize)`; nothing is drawn on the bars
- by `layer`, lower first; within a layer the chunks, then the sprites grouped by atlas
- with nearest sampling and alpha blending; a sprite is multiplied by its tint

An atlas texture is re-created when the asset's `revision` changes, so a hot reload is drawn without a restart. It is kept while the asset is loaded, also in frames where nothing names it.

An atlas over 16384 pixels on a side, or one the GPU cannot create a texture for, is not drawn: `render2d` logs it once and draws the rest.

A game's own system in `app::Render` that takes `FrameRes<Device>` orders itself against it, with `.after("render2d.drawFrame")` or `.before(...)`; two writers of the device with no order stop the first frame.

The build compiles the shaders with `glslangValidator`, which must be on the path of the machine that builds a game with `render2d`.
