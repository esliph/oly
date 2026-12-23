# Oly architecture

[Docs](../../README.md#explanation)

This folder describes how Oly is built today, for a contributor: what each part does, how the parts connect and why the structure is this one. It does not tell the history of the project; the specs and plans in `docs/superpowers/` do ([Specs and plans](../../superpowers/README.md)). The behaviour a game relies on is in [`reference/contract/`](../../reference/contract/loop.md), and the topic pages of [Explanation](../../README.md#explanation) discuss it for a game developer.

## Overview

Oly is a game engine in C++20 for indie 2D games, with 3D transforms in `essentials3d` and 3D expected later. Games are made outside this repository and fetch a released version ([Publishing](publishing.md)). C++ on `native` is the first-class environment; `web` stays supported and may lag one phase of the [roadmap](../../superpowers/specs/2026-11-24-aaa-roadmap-design.md) behind.

The pieces:

- **Core**: the C++ engine (`core`, `ecs`, `input`, `assets`, `app`) and its C API `oly*` (`capi`). The archetype ECS and every engine rule: the fixed-step loop, phases, pause, events, input actions, the schedule, states, declared access and the job pool, assets and their loader threads, save and restore. It knows no environment. `core` (`engine/runtime/core/`) holds what every module uses and nothing game-facing: `OLY_ASSERT`, alignment, `SmallMap`, type names, stable ids, the reflection descriptors and `JobPool`.
- **Environment**: how the core is loaded and who drives the loop. Each environment has one **host** and zero or more **clients**.
  - `web`: the core compiled to WASM, in a browser or Node. Host in TypeScript (`@oly/web-host`). Client: TypeScript (`@oly/core`).
  - `native`: the core compiled for the machine. Host in C++ (`oly::native_host`: window, loop, input, on SDL3). No client: the game is C++.
- **Host**: loads the core, drives `frame`, forwards time, visibility and input. It has no engine rules.
- **Client**: the API of one language over the C API, with that language's idioms. C++ is not a client: a game's C++ systems, handlers and hooks are compiled with the core in every environment and use `oly::app::Engine` directly.
- **Plugin**: engine-level functionality compiled with the core, that a game turns on in its build (`oly_add_game(... PLUGINS ...)`). The `Engine` installs and owns it. Plugins depend on the core, never the reverse. The engine's are in `plugins/`: `essentials2d`, `essentials3d`, `physics2d`, `math`, `crowd2d`, `camera2d`, `canvas2d`, `text2d`, `inspector`, `inspector_imgui` and `recorder`.

Three rules guide the design:

1. **The engine is complete in C++.** A client has API conveniences, never engine behaviour.
2. **Each client crosses its boundary per block, per batch or per system, never per entity**, on hot paths.
3. **There is a single source for the data layout**: the game's `.oly` file, merged with the engine's `app.oly` and the `.oly` of each plugin it turns on. `oly-schema`, a C++ generator, produces the C++ and each client's code from it.

```
 web environment                          native environment
 ──────────────────────────────────       ─────────────────────────────
 game: TS systems, C++ systems            game: C++ main and systems
 TS client (@oly/core)                    native host (oly::native_host:
 web host (@oly/web-host: rAF,              SDL window, loop, input)
   visibility, keyboard, mouse)
 plugins (essentials2d, physics2d, math, crowd2d, camera2d; sdl_renderer, render2d, canvas2d, text2d, inspector, inspector_imgui and recorder on native)
 ─────────────────────────────────────────────────────────────────────────
 core (C++): app: Engine (loop, phases, declared access, dispatch on the pool,
                  events, schedule, machines, save and restore)
             input: ActionMap
             assets: AssetServer (loader threads, leases, hot reload), Assets<T>
             capi: C API oly* + per-engine script invoker (web: WASM exports)
 ECS: component → entity → table → archetype → query / command_buffer → world
 base (core): assert, align, small_map, type_name, stable_id, reflection, job_pool
```

## Pages

| Page | What it covers |
|---|---|
| [Modules and boundaries](modules-and-boundaries.md) | the dependency graph and how the build and the lint enforce it |
| [`ecs`: the archetype ECS](ecs.md) | layers, `World` indices, costs, iteration, the command buffer, observers, the image of a save |
| [`app`: the `Engine`](app.md) | the loop, systems and parameters, the schedule graph, events, tasks, machines, save and restore, plugins, recovery |
| [Jobs](jobs.md) | the pool, systems side by side, parallel queries, and how the result stays independent of the thread count |
| [`input`: actions](input.md) | the action map and the host input |
| [`capi`: the C API](capi.md) | the C API's design and the script invoker |
| [Schema, `oly-schema` and each game's WASM module](schema-and-codegen.md) | the generator, the merge of plugin schemas and the build flow |
| [Host devices](host-devices.md) | the window and the GPU device as frame services, the frame bracket, the reserved audio and input devices |
| [Plugins](plugins.md) | install and ownership, phases, the schema merge, the build, each engine plugin, the test plugins |
| [TypeScript packages](ts-packages.md) | `@oly/core`, `@oly/web-host` and `@oly/testing` |
| [Build, tests and tools](build-and-tests.md) | the path of a task, presets, tests and the consumer tests |
| [Publishing](publishing.md) | the release, the launcher, local mode and `toolchain.env` |
| [Main architectural decisions](decisions.md) | the reason and the accepted cost of each decision |

## See also

- [Repository map](../../reference/contributor/repository.md): the folders and the shape of a module
- [Known limitations](../../reference/limits.md) and [Glossary](../../reference/glossary.md)
