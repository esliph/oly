# Environments and hosts

[Docs](../README.md#explanation)

Oly splits a running game into three parts: the **core**, which is the whole engine in C++; an **environment**, which is a place where the core runs; and, inside each environment, a **host** that drives the loop and zero or more **clients** that let another language call the core. This page explains why the line falls where it does, how a game becomes one program, and why the engine leaves drawing to the game.

## The engine is complete in C++

The core holds every engine rule: the archetype ECS, the fixed-step loop, phases, pause, events, input actions, the schedule and states. Nothing a game relies on lives only in TypeScript or only in a host.

The reason is the first design decision of the engine: someone who writes a game only in C++, and later runs it somewhere other than a browser, must not find the engine incomplete because part of it was written in another language. A client therefore adds the idioms of its language (closures, exceptions, typed views) and never a rule of its own. When a TypeScript call is refused, it is refused because the C++ core would refuse it too; the client checks first only so that the game gets a `ContractError` instead of undefined behaviour in a release build.

C++ is not a client. A game's C++ systems, handlers and hooks are compiled together with the core in every environment and call `oly::app::Engine` directly. The C API `oly*` exists for languages that cannot do that, and C++ never goes through it.

## The host drives time; the core decides the rest

A host knows the environment: the window or the browser tab, the clock, the keyboard. It calls `frame(nowSeconds)` once per display frame, says when the game is hidden, and pushes input events as they arrive. Everything else (how many fixed steps fit, what runs while paused, when a key counts as pressed) is decided in the core.

This keeps the core free of a platform interface. The core never asks the host a question, so a test can be a host too: it feeds a fake clock and recorded input to the same `frame` and gets the same result as a window would. It is also why the two hosts are small. The native host is SDL3 plus a loop; the web host is `requestAnimationFrame`, `visibilitychange` and DOM input listeners.

| Environment | The core runs as | Host | Clients |
|---|---|---|---|
| `native` | machine code, in a process the game owns | `oly::native_host`, a C++ library on SDL3 | none: the game is C++ |
| `web` | WASM, in a browser or in Node | `@oly/web-host`, in TypeScript | TypeScript (`@oly/core`) |

`native` is the first-class environment. `web` stays supported and may lag one phase of the [roadmap](../superpowers/specs/2026-11-24-aaa-roadmap-design.md) behind; [Known limitations](../reference/limits.md) says what it lacks today.

## The host is a library the game calls

In both environments the game owns its entry point. A desktop game's `main` is one call, `oly::native_host::runGame<MyGame>`, and a web game's is `runGame(new MyGame())`. The game derives a `Game` class whose `onStart` registers its systems and spawns its first entities; `runGame` builds the `World` and the `Engine`, sets up the game, opens the window or finds the canvas, and starts the loop.

The alternative was a framework that owns `main` and calls back into the game. It saves a few lines per game, but it hides the order of the steps and needs a second entry point for a headless test. With a library, the pieces `runGame` uses stay public: a test or a tool builds its own `World` and `Engine` and calls `frame` itself ([Drive the loop yourself](../how-to/drive-the-loop-yourself.md)).

## How a game becomes one program

A game is written in two kinds of files: the schema (`<game>.oly`) and the gameplay code. The build turns them into one program per environment.

The schema is the single source of the data. `oly-schema` reads it, together with the `.oly` of every plugin the game turns on, and writes the C++ header and, for a web game, one TypeScript module per namespace ([Schema](schema.md)). CMake writes `setUpGame`, the function that declares the schema in an `Engine` and installs the game's plugins in dependency order, so no line of game code installs a plugin ([Plugins](plugins.md)).

On the desktop, the engine, the plugins and the game's C++ compile into one executable. On the web, they compile into one WASM module per game, because the game's schema and its C++ systems are part of the module; the TypeScript code is bundled beside it. When the TypeScript client loads the module, it finds every declaration it imports by its stable id and checks its layout, so a stale build fails with a message that names the type instead of reading the wrong bytes.

## Why the engine does not draw

Oly has no renderer, audio or collision today. The engine gives a window (native) or a canvas (web) and an ordered place to draw: a game draws in a system of the `Render` phase, which runs once per frame after the fixed steps, from the snapshots its `Extract` systems fill; on `web`, a TypeScript system draws in `Extract`. `Engine::frame` brackets the frame phases with the chosen `GpuDevice`: it clears before them and presents after them. The native host opens only the window; a plugin, `sdl_renderer`, provides the device ([Host devices](architecture/host-devices.md)).

Drawing in a system instead of a separate draw hook means drawing follows the engine's rules like any other system: it can be restricted to states, it does not run while the game is hidden, and its order against other frame systems comes from constraints. A plugin can add its own frame phase after `Render`, which is how the desktop inspector draws its panel over the game.

Render is planned as a plugin of its own, `render2d`, in phase 6 of the roadmap. Until then the game draws with SDL or Canvas 2D, and keeping that code in the shell, away from the gameplay files, lets a headless test run the same gameplay with no window.

## See also

- [Native host](../reference/native-host.md), [The web host in TypeScript](../reference/typescript/web-host.md), [The game template](../reference/game-template.md)
- [The loop](the-loop.md): what `frame` runs
- [Web boundary](web-boundary.md): what crossing into WASM costs
- [Oly architecture](architecture/README.md): the modules behind each part
