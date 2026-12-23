# Host devices

[Docs](../../README.md#explanation) · [Oly architecture](README.md)

Code in `engine/runtime/app/include/oly/app/{host_devices,frame_service}.hpp`, `engine/environments/native/host/` and `plugins/sdl_renderer/`. Spec: `docs/superpowers/specs/2026-12-14-phase6b0-host-devices-design.md`.

A **host device** is a hardware resource the operating system hands to the program and the game uses to show, play or receive the player: the window, the GPU, audio, input devices. The host is the part of Oly that talks to the operating system. This page says who provides each device and how the engine reaches it.

## The four roles

| Role | Declared | Provided by | Code today |
|---|---|---|---|
| `HostWindow` | `oly/app/host_devices.hpp` | the host: `native_host::Window`, as `"sdl"` | yes |
| `GpuDevice` | `oly/app/host_devices.hpp` | a plugin the game chooses: `sdl_renderer`, as `"sdl_renderer"`, or `render2d`, as `"render2d"` | yes |
| `AudioDevice` | none | reserved | no |
| `InputDevice` | none | reserved | no |

`HostWindow` and `GpuDevice` are abstract classes in `app`, which holds nothing SDL-specific: `app` is core and serves `web` too. What only SDL has (the `SDL_Window*`, the event filters) stays on `native_host::Window`; what only an `SDL_Renderer` has stays on `sdl_renderer::Device`.

## Frame services

Both roles are **frame services**: a role whose providers live on the frame side, where the `World` never sees them. A plugin provides a factory with `Engine::provideFrameService<Role, Provider>(name, factory)`, the game chooses with `chooseFrameService<Role>(name)` when several providers exist, and the first `frame` resolves each role. Only the chosen factory runs, so a provider the game did not choose never opens a device. The resolved provider lives twice on the frame side: as `FrameService<Role>`, for code that needs only the role, and under its own type, for the systems of the plugin that provided it.

A factory may read another role with `engine.frameService<OtherRole>()`: the `GpuDevice` factory of `sdl_renderer` reads the `HostWindow`. It may return null, and the role then has no provider: `sdl_renderer` does that with no window. The `Engine` destroys the plugins first, then the frame services in reverse resolution order, so the inspector's frontend goes before the device it draws on, and the device before the window.

## The frame bracket

`Engine::frame` owns the present. With a resolved `GpuDevice`, it calls `setVsync(bool)` when [`DisplaySettings::vsync`](../../reference/cpp/engine-and-systems.md#displaysettings) changed, then `beginFrame()`, runs the frame phases (`Render`, `Overlay` and any other `Frame` phase), then calls `present()`. A `beginFrame` that returns `false` skips the frame phases of that frame, not the fixed steps and not the extraction. With no `GpuDevice` (headless, web, a test with no render) the phases run unbracketed.

The finished frame leaves through the same owner. A receiver set with `GpuDevice::setFrameReceiver` gets each image from `present` ([`FrameReceiver`](../../reference/cpp/engine-and-systems.md#framereceiver)), so code that wants the picture knows no renderer, and the image holds everything that was drawn. The cost is in the device: `sdl_renderer` reads the window back, and `render2d` copies its target and waits for the GPU on each frame with a receiver. Code that only reads the frame would otherwise depend on each renderer, and a game would build both.

## The display request

`GpuDevice` has two calls for vsync: `setVsync(bool)`, the request, and `vsync()`, the mode in effect. The game writes the request in one place, the frame resource `DisplaySettings`, whichever renderer it chose: with one field per renderer, a write to the field of the renderer the game did not choose would do nothing. The `Engine` passes a changed value to the chosen device before `beginFrame`, so a change written by an extraction system applies in the same frame, one written by a render system or between frames in the next, and a device that refuses the mode (a window with neither mailbox nor immediate presentation, a driver with no vsync) keeps its own mode, which `vsync()` reports.

The `Engine` remembers the last value it passed instead of asking the device, so a request that the device dropped is not repeated every frame. It passes the request before `beginFrame` and not after, so a frame the device skips (a minimized window) still takes it.

The render system does not present: `inspector_imgui` draws in `Overlay`, after `Render`, so a present inside `Render` would land before its draw. One owner of the bracket also means a second render enters as a plugin with no change to the host.

## Why audio and input devices are reserved

No row of the roadmap's acceptance matrix needs audio or a gamepad, and the roadmap forbids work no row asks for. The roles are named so that the next device has a place, not so that code exists.

## Open questions

- **Several input devices and analog axes.** `InputQueue` has buttons and a pointer. A gamepad needs axes and a device id, and mouse and gamepad buttons share HID page `0x09`. The input-device design will decide it when a row needs it.
- **Web.** A WebGPU render in TypeScript does not pass through the C API, and the TypeScript parts of plugins have no build. The web host provides no `HostWindow` and no `GpuDevice` today ([Limits](../../reference/limits.md#the-web)).
- **Audio cost.** One `submit` per sound played may cost; the design will use blocks, not single samples. Unmeasured.

## See also

- [Plugins](plugins.md), [Environments and hosts](../environments-and-hosts.md), [Input](input.md).
- [Frame services](../../reference/cpp/engine-and-systems.md#frame-services), [Native host](../../reference/native-host.md), [sdl_renderer](../../reference/plugins/sdl-renderer.md).
