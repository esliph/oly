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
  bool beginFrame() override;
  void present() override;
};
```

A draw system takes `FrameRes<oly::render2d::Device>`. Every pass of a frame draws into `target()`, a texture of the window's pixel size (`R8G8B8A8_UNORM`), on `commandBuffer()`; `present` blits it to the swapchain and submits.

- `beginFrame` returns `false`, and the frame phases do not run, when the window is minimized, has no pixels or gives no swapchain texture. Otherwise it re-creates `target()` if the window's pixel size changed, clears it to black and returns `true`.
- The device asks for vsync and for SPIR-V shaders only.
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
