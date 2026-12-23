# Plugins

[Reference](../../README.md#reference)

The plugins in `plugins/`, one page each. A game turns a plugin on in its build; the generated `setUpGame` installs it, after the plugins it depends on ([CMake](../cmake.md)). How plugins fit in the engine: [Plugins](../../explanation/plugins.md). Turn one on: [Use a plugin](../../how-to/use-a-plugin.md).

| Plugin | What it adds | Turn it on | Environments |
|---|---|---|---|
| [essentials2d](essentials2d.md) | `Position`, `Rotation`, `Scale`, `Parent`, `WorldTransform`, `HasChildren` in 2D; the phase `Propagation` | `DIMENSION 2d` | `native`, `web` |
| [essentials3d](essentials3d.md) | the same components in 3D; the phase `Propagation` | `DIMENSION 3d` | `native`, `web` |
| [physics2d](physics2d.md) | `Body`, a velocity that moves `Position` every fixed step; `Collider` and `Sensor`, the contacts, the separation of solid colliders and the events `ContactBegan` and `ContactEnded`; `ColliderIndex`, which answers raycast, overlap and point questions; the phases `Physics` and `Collision` | `PLUGINS physics2d` (brings `essentials2d` and `shapes2d`) | `native`, `web` |
| [shapes2d](shapes2d.md) | the shapes circle, box and capsule, the components `CircleShape`, `BoxShape` and `CapsuleShape`, and the geometry functions | `PLUGINS shapes2d` (brings `essentials2d`) | `native`, `web` |
| [math](math.md) | curves, easing, `Vector2`, `Vector3`, a spring, aiming, the random generator `Random` and a hash | `PLUGINS math` | `native`, `web` |
| [crowd2d](crowd2d.md) | `PointGrid`, a grid of points that finds the neighbours of many agents | `PLUGINS crowd2d` (brings `math`) | `native`, `web` |
| [camera2d](camera2d.md) | the resource `Camera`, the actions that move it, limits, follow, shake and screen-to-world conversions | `PLUGINS camera2d` | `native`, `web` |
| [sdl_renderer](sdl-renderer.md) | the `GpuDevice` over an `SDL_Renderer` on the host window; `FrameRes<sdl_renderer::Device>` | `PLUGINS sdl_renderer` | `native`, with the native host |
| [canvas2d](canvas2d.md) | free shapes, as triangles that `render2d` draws | `PLUGINS canvas2d` (brings `math` and `render2d`) | `native`, with the native host |
| [text2d](text2d.md) | TTF fonts as assets and UTF-8 text on a canvas | `PLUGINS text2d` (brings `essentials2d`, `math`, `render2d` and `canvas2d`) | `native`, with the native host |
| [recorder](recorder.md) | a video, stills and a log of the events of a game, on a clock of images | `PLUGINS recorder` | `native`, with the native host |
| [render2d](render2d.md) | the `GpuDevice` over SDL3's GPU API on the host window; `FrameRes<render2d::Device>` | `PLUGINS render2d` (brings `essentials2d`) | `native`, with the native host |
| [inspector](inspector.md) | calls that list a `World` and read and write its reflected fields by path | `PLUGINS inspector` | `native` |
| [inspector_imgui](inspector-imgui.md) | the inspector panel and the profiler timeline over the game window; the phase `Overlay` | `PLUGINS inspector_imgui` (brings `inspector` and `profiler`) | `native`, with the native host |
| [profiler](profiler.md) | the timing records of the last frames of an `Engine`, and the trace file; the phase `Record` once started | `PLUGINS profiler` | `native`, `web` |

A plugin's types live in its namespace: `oly::<plugin>::<Name>` in C++, `<plugin>::<Name>` as a qualified name, and `<plugin>.generated.ts` in TypeScript. A plugin's systems are C++, on every environment: a web game gets them from `createEngine` ([Engine, loop and systems in TypeScript](../typescript/engine-and-systems.md#runtimecreateengine)).
