# sdl_renderer

[Reference](../../README.md#reference) · [Plugins](README.md)

The GPU device of the native host: it provides the `GpuDevice` role over an `SDL_Renderer` on the host window. The `Engine` calls its `beginFrame` before the render phases and its `present` after them ([The order of a frame](../contract/loop.md#the-order-of-a-frame)). A game that draws with SDL turns it on.

## Turn it on

`PLUGINS sdl_renderer` in `oly_add_game` ([CMake](../cmake.md)).

| | |
|---|---|
| CMake target | `oly::sdl_renderer` |
| C++ namespace and headers | `oly::sdl_renderer`, `oly/sdl_renderer/plugin.hpp`, `oly/sdl_renderer/device.hpp` |
| environments | `native`, with the native host |

## What it provides

Installing the plugin provides the `GpuDevice` role as `"sdl_renderer"` ([Frame services](../cpp/engine-and-systems.md#frame-services)). When the role resolves, the factory reads the `HostWindow` role: with a window it opens a `Device` on it, with none (a headless run, a test) it returns null, the role has no provider and the frames run with no bracket.

### `Device`

```cpp
class Device final : public app::GpuDevice {
 public:
  explicit Device(app::HostWindow& window); // throws std::runtime_error with SDL's message
  SDL_Renderer* renderer() const noexcept;
  void setVsync(bool enabled) noexcept override;
  bool vsync() const noexcept override;
  void setFrameReceiver(app::FrameReceiver* receiver) noexcept override;
  bool beginFrame() override;
  void present() override;
};
```

A draw system takes `FrameRes<oly::sdl_renderer::Device>` and draws on `renderer()`. The parameter is mutable, so two draw systems of one phase need an order (`.after<&drawMap>()`).

- `beginFrame` returns `false`, and the frame phases do not run, when the window is minimized or has no pixels. Otherwise it applies the logical size of the window if it changed (`SDL_LOGICAL_PRESENTATION_LETTERBOX`), clears to black and returns `true`.
- The logical size comes from `HostWindow::logicalSize()`; a game changes it with `setLogicalSize` and the next frame uses it.
- `present` calls `SDL_RenderPresent`.
- With a [frame receiver](../cpp/engine-and-systems.md#framereceiver), `present` first reads the whole window back with `SDL_RenderReadPixels`, then presents and calls the receiver. The viewport, clip, scale, render target and logical presentation that the frame left are still there afterwards. It throws `std::runtime_error` when the read fails ([Errors](../errors.md#sdl_renderer)).

### Vsync

The renderer opens with vsync on, so `present` waits for the display's refresh and the loop runs at its rate. Where the driver has no vsync, the dummy video driver included, SDL emulates it with a sleep at the display's refresh interval, 60 Hz with no display: a headless run is paced too.

A game asks for a mode through [`DisplaySettings::vsync`](../cpp/engine-and-systems.md#displaysettings), the same field for every renderer, and does not call `setVsync`.

- `DisplaySettings::vsync = false` turns vsync off and the loop runs as fast as the frames allow; `true` turns it back on.
- The `Engine` passes a change to `setVsync` before the next `beginFrame`, on the thread that calls `frame`, so a draw system may write it. A mode the driver refuses is dropped.
- `vsync()` is the mode in effect, not the last request.

```cpp
void onStart(oly::app::Engine& engine, oly::native_host::Window& window) override {
  engine.frameResource<oly::app::DisplaySettings>().vsync = false;
}
```

To start with vsync off, set `EngineConfig::display` instead.

The device dies after the plugins and before the window it draws on ([Frame services](../cpp/engine-and-systems.md#frame-services)).
