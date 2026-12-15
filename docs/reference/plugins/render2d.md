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
