# Drive the loop yourself

[Docs](../README.md#how-to-guides)

Run the game without a host, from a test, a tool or a server: you decide when each frame runs and which input the game sees. It assumes an `Engine` of a game built with `oly_add_game`, so the generated `setUpGame` declares its schema and installs its plugins.

## 1. Create the engine and record the first time

**Where you own the `Engine`** (native):

```cpp
oly::ecs::World world;
oly::app::Engine engine(world);
oly::app::setUpGame(engine);

engine.frame(0.0);
```

Register the game's systems, handlers and hooks between `setUpGame` and the first `frame`. The first `frame` closes the registration and only records the time.

To set the `Config` of the plugins, build a `PluginConfigs` and pass it as the second argument; a plugin you do not set gets its defaults, and a config set for a plugin the game does not turn on stops `setUpGame` with `OLY_ASSERT` ([Plugins in C++](../reference/cpp/plugins.md#pluginconfigs)):

```cpp
oly::app::PluginConfigs configs;
configs.set<oly::profiler::Plugin>({.frames = 1200});

oly::app::setUpGame(engine, std::move(configs));
```

The vsync of a headless engine is `EngineConfig::display`, which nothing applies: no `GpuDevice` runs ([`DisplaySettings`](../reference/cpp/engine-and-systems.md#displaysettings)).

## 2. Call `frame` once per step

With the default `fixedHz` of 60, a time that grows by `1 / 60` per call runs one fixed step per call. Ten seconds of game take 600 calls:

```cpp
for (int step = 1; step <= 600; ++step) {
  engine.frame(step / 60.0);
}
```

The time never goes backwards.

## 3. Deliver input between frames

Play the part of the host: call `buttonDown`, `buttonUp`, `pointerMove` and `releaseAll` on `engine.actions()` between two `frame` calls. The next step captures them.

```cpp
engine.actions().buttonDown(oly::input::Key::Space);
engine.frame(1.0 / 60.0);

engine.actions().buttonUp(oly::input::Key::Space);
engine.frame(2.0 / 60.0);

engine.actions().pointerMove(320.0f, 180.0f);
engine.actions().releaseAll();
```

The first step sees `pressed` and `held` for the action bound to `Space`, the second sees `released`. A touch joystick or a gamepad poller maps to the same actions by pressing and releasing the buttons bound to them.

## In TypeScript

`createEngine` takes the config, and the input calls take button names:

```ts
const engine = runtime.createEngine({ fixedHz: 60 });
engine.frame(0);

engine.actions.buttonDown("Space");
engine.frame(1 / 60);

engine.actions.buttonUp("Space");
engine.frame(2 / 60);
```

## See also

- [Loop](../reference/contract/loop.md): what one frame runs, and the first frame.
- [Input](../reference/contract/input.md): when input is captured and what each action reports.
- [Engine and systems in C++](../reference/cpp/engine-and-systems.md): `frame` and `EngineConfig`.
- [Input in C++](../reference/cpp/input.md) and [Input in TypeScript](../reference/typescript/input.md).
- [Errors](../reference/errors.md): what a wrong time or a wrong input call reports.
- [The loop](../explanation/the-loop.md): why a fixed step.
