# Oly — plugin config and settings — design

Date: 2026-12-21. Written on `develop` at `e130b38`, after `feat(sdl_renderer,render2d): let a game turn vsync off`.

Marking as in the roadmap: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**, **[hypothesis]**.

## 1. Intent

A game exposes options to its player (an options menu) and passes them to the engine and its plugins. Some options apply
at once (vsync), others only after the game restarts (the size of a buffer, a thread count). A game also fixes its own
defaults in code, at compile time. **[user decision]**

Today each plugin takes options its own way **[fact]**:

| Way | Where | When it applies |
|---|---|---|
| a method on the plugin or its device | `render2d::Device::setVsync`, `sdl_renderer::Device::setVsync` | at once, C++ only, no scheduling of the access |
| an argument of a method | `profiler::Plugin::start(const Options&)`, with a special case so a game can size the ring after another plugin started it | before the first frame |
| a `resource` in the plugin's `.oly` | `physics2d::ColliderSettings { cellSize, penetrationSlop }` | at once; the inspector, the save, TS and the C API see it |

No plugin can take an option when it is installed: the generated `setUpGame` calls `installPlugin<P>()`, and
`installPlugin` needs `P` to be default constructible (`engine/runtime/app/include/oly/app/engine.hpp:368`) **[fact]**.

This design gives every plugin the same two channels:

- **`P::Config`**, passed to `installPlugin`, read once when the plugin is installed. A change applies at the next start
  of the game. **[user decision]**
- **`P::Settings`**, a resource the plugin inserts from C++, on the side of the frame where the plugin applies it, which
  systems and the game change while the game runs. **[user decision]**

The engine gets the same split for its own options: `EngineConfig` is its `Config`, and a first engine `Settings`,
`app::DisplaySettings`, carries vsync for whichever renderer the game chose. **[user decision]**

Options stay out of the schema: the `.oly` declares the types the game's data is made of, not how a plugin is tuned.
**[user decision]**

## 2. Goals, non-goals, anti-goals

Goals:

- A game passes a `Config` per plugin before the plugins are installed, typed, checked by the compiler.
- A game, or a system of the game, changes a plugin's `Settings` while the game runs; the plugin applies the change at
  a point it defines and documents.
- A game fixes its defaults in C++ (`constexpr` or plain values in its code). That is the compile-time channel.
- Vsync is one engine setting, `app::DisplaySettings::vsync`, that the chosen `GpuDevice` applies, whether it comes from
  `render2d` or `sdl_renderer`.
- `profiler` takes its ring size from its `Config`.

Non-goals:

- Saving the player's choices to a file. The game owns that file; it reads it before `setUpGame` and writes it from its
  options menu.
- Options in CMake (`oly_add_game(... PLUGINS render2d{vsync=OFF})`). **[user decision, see §4]**
- `Config` or `Settings` in the C API or the TS client. A web game gets the defaults. `web` may lag one phase
  (`CLAUDE.md`). **[author decision]**
- Moving `physics2d::ColliderSettings` out of the schema. It stays as it is until the C API and TS have a path to
  `Settings`; then it moves in its own change. **[user decision]**
- A bridge that lets a frame-side system change a simulation-side `Settings`, or the reverse. A later change adds one when
  a game needs it. **[user decision]**
- New options beyond vsync and the profiler's ring size (MSAA, texture filtering, camera bounds, fullscreen, …). They come
  later, each in its own change, on this mechanism.
- Showing `Settings` in the inspector.

Anti-goals (a failure even if it works):

- A `Config` the game set for a plugin it does not turn on is silently dropped.
- A system writes a `Settings` through a path the scheduler does not see (a data race with the plugin's own systems).
- A field that only applies at install sits in `Settings`, so a change "works" and does nothing.
- Two vsync fields, where writing the one of the renderer the game did not choose does nothing.
- The schema gains a construct for options.

## 3. Constraints

- `engine/` never depends on `plugins/`; generated code names plugins, the engine does not. **[fact, CLAUDE.md]**
- Glossary names, no aliases or compatibility `using` with old names. **[fact, CLAUDE.md]**
- Every public API change updates `docs/` and `## Unreleased` of `CHANGELOG.md` in the same change
  (`docs/reference/contributor/docs-style.md`). **[fact]**
- Systems run on a thread pool and, with `EngineConfig::pipelined`, fixed steps run on a simulation thread while render
  phases run on the frame thread **[fact]**.
- A system of a render phase takes `FrameRes<T>`, `Extracted<T>`, `StepInfo` and `SystemInfo`, and nothing that reaches
  the `World`; a `Res<T>` there stops the first `frame` (`docs/reference/cpp/engine-and-systems.md`, "A render phase")
  **[fact]**. So an options menu drawn with ImGui, which runs on the frame side like `inspector_imgui`, can write only
  frame resources.
- The `Engine` calls `beginFrame` on the resolved `GpuDevice` before the render phases (`engine/runtime/app/src/engine.cpp:694`)
  **[fact]**. `app::GpuDevice` today has only `beginFrame` and `present` (`oly/app/host_devices.hpp`) **[fact]**.
- A resource a plugin inserts from C++ is not in the save, which holds only what the schema declares (`engine.hpp:355`)
  **[fact]**. That is right for player settings, which are not game state. **[inference]**

## 4. Approaches

Laid out in the conversation of 2026-12-21:

1. **A `resource` of settings in each plugin's `.oly`** (what `physics2d` does). Free inspector, save, TS and C API.
   Rejected by the user: the schema should only declare the game's data. **[user decision]**
2. **`Config` passed to `installPlugin`, plus runtime change.** Typed, one contract for every plugin. Picked. The user
   added: options must also change at runtime, and a game fixes defaults at compile time. **[user decision]**
3. **A setter per plugin** (what vsync does today). No infrastructure, but each plugin invents its API, the inspector
   does not see it, and a system on the pool that calls it races with the plugin. Rejected. **[author decision]**

Choices within approach 2:

- **The compile-time channel is C++ in the game**, not CMake arguments: CMake strings have no type, and the error would
  surface in generated code far from the line that caused it. **[author decision, accepted by the user]**
- **The runtime channel is a resource, not a setter**: systems declare their access, so the scheduler orders a write from
  the options menu against the plugin's readers. **[author decision, accepted by the user]**
- **Where `Settings` lives.** Three options were weighed: (a) on the side where the plugin applies it, a frame resource
  for a frame-side plugin and a `World` resource for a simulation-side one; (b) always in the `World`, plus a new queue
  that carries frame-side writes to the synchronization point; (c) always in the `World`, with options menus restricted
  to `Update` systems. Picked (a): no new infrastructure in `app`, and an ImGui menu changes the frame-side options it
  most needs (display). Its limit, a frame-side menu cannot change a simulation-side option, is accepted for now.
  **[user decision]**
- **Where vsync lives.** Weighed: one `vsync` per renderer plugin, documented as "only the chosen one counts", or one
  engine setting applied by the `GpuDevice` role. Picked the engine setting: one field whatever the renderer.
  **[user decision]**
- **`physics2d::ColliderSettings`.** Weighed: move it to a C++ `Settings` now (TS, the save and the inspector lose it), or
  keep it until TS and the C API can reach `Settings`. Picked: keep it. **[user decision]**

## 5. Design

### 5.1 The two types of a plugin

A plugin with options declares, in its namespace, next to `Plugin`:

```cpp
namespace example {
  struct Settings {
    float volume = 1.0f;
  };

  struct Config {
    uint32_t voices = 32;
    Settings settings;
  };
}
```

Rules:

- `Settings` holds only fields the plugin applies while the game runs. `Config` holds fields read once at install and the
  initial `Settings` (`Config::settings`). A plugin with `Settings` always has a `Config`, even one with only `settings`,
  so a game sets every initial value one way.
- A plugin with only restart-only fields has a `Config` and no `Settings` (the `profiler`).
- Both are aggregates with default member values: the defaults are the plugin's documented defaults.
- `Plugin` takes the config in its constructor: `explicit Plugin(Config config = {})`. It stays default constructible,
  so `installPlugin<P>()` still works.
- In `install`, the plugin inserts `Settings` with `Config::settings` on the side where it applies it: a frame-side plugin
  (a device, a draw pass) with `engine.insertFrameResource`, a simulation-side plugin with `world.insertResource`.
  The plugin's reference page says which side.

No plugin of this repository gets a `Settings` in this change (vsync goes to the engine, `measureGpu` stays a frame
instrument, `ColliderSettings` stays). A fixture plugin in `engine/testing/fixture/plugins/` exercises the convention
end to end: a `Config` with one restart-only field and `settings`, one frame-side `Settings` and one simulation-side
`Settings`. **[author decision]**

### 5.2 `PluginConfigs` and `setUpGame`

A new type in `app` (header `oly/app/plugin_configs.hpp`) holds one `Config` per plugin type, keyed by
`pluginKey<P>()`, type erased:

```cpp
oly::app::PluginConfigs configs;
configs.set<oly::profiler::Plugin>({.frames = saved.profilerFrames});
```

- `set<P>(typename P::Config)`: stores a copy; a second `set` for the same `P` replaces it. Does not compile when `P` has
  no `Config`.
- `take<P>()`: removes and returns the stored config, or `typename P::Config{}` when none was set.
- After the last plugin is installed, `setUpGame` checks that nothing is left; a config left over stops with `OLY_ASSERT`
  naming the plugin type: `setUpGame: config set for plugin "<type>", which the game does not turn on`. So `set` keeps the
  type name.

`installPlugin` gains an overload `installPlugin<P>(typename P::Config config)`, enabled only when `P` has a `Config`,
with the same asserts as today.

`setUpGame` becomes `void setUpGame(Engine& engine, PluginConfigs configs = {})`. The generated code installs a plugin
with a `Config` from `configs.take<P>()` and the others as today:

```cpp
namespace oly::app {
  void setUpGame(Engine& engine, PluginConfigs configs) {
    declareSchema(engine);
    engine.installPlugin<oly::essentials2d::Plugin>();
    engine.installPlugin<oly::profiler::Plugin>(configs.take<oly::profiler::Plugin>());
    configs.checkAllTaken();
  }
}
```

The generator does not know which plugin has a `Config` (CMake does not compile C++). A helper template in `app` that
picks the overload with `if constexpr (requires { typename P::Config; })` lets the generator emit one form for every
plugin. The exact shape is the builder's. **[author decision on the outcome]**

`olyEngineCreate` keeps calling `setUpGame(engine)` with no configs (`capi/src/engine_api.cpp:169`) **[fact]**.
`games/enxame/native/headless.cpp` calls `setUpGame` directly **[fact]** and needs no change unless it wants configs.

### 5.3 The native host

`native_host::Game` gains:

```cpp
virtual void configurePlugins(oly::app::PluginConfigs& configs);
```

Not pure; the default sets nothing, so existing games compile unchanged. `runGame(Game&, RunOptions)` calls it after the
`Window` is installed and before `setUpGame`, then passes the configs to `setUpGame`. A game reads the player's file in
its constructor or in `configurePlugins`. A `main` that drives the loop itself builds a `PluginConfigs` and passes it to
`setUpGame` (`docs/how-to/drive-the-loop-yourself.md`).

### 5.4 Runtime change

- A system changes a `Settings` by declaring it mutable on its side: `app::FrameRes<P::Settings>` in a render phase,
  `app::Res<P::Settings>` in a step phase. Between frames, the game writes `engine.frameResource<P::Settings>()` or
  `world.resource<P::Settings>()`. No setter on the plugin.
- The plugin reads it in its own systems and applies a change at a point it documents, comparing with the last value it
  applied when applying has a cost.
- An invalid value stops with `OLY_ASSERT` at the apply point, naming the `Settings` type and the field. Validating what
  comes from the player's file or menu is the game's job, before it writes. **[author decision]**

### 5.5 `app::DisplaySettings` and vsync

```cpp
namespace oly::app {
  struct DisplaySettings {
    bool vsync = true;
  };
}
```

- `EngineConfig` gains `DisplaySettings display;`, the initial value (the engine's restart channel is its `EngineConfig`).
- The `Engine` inserts `DisplaySettings` as a frame resource when it is constructed. A render system writes it through
  `FrameRes<app::DisplaySettings>`; between frames, `engine.frameResource<app::DisplaySettings>()`.
- `app::GpuDevice` gains `virtual void setVsync(bool enabled) = 0;` and `virtual bool vsync() const = 0;`. `render2d::Device`
  and `sdl_renderer::Device` already have both with the needed contract (the request applies at the next `beginFrame`;
  `vsync()` is the mode in effect, which may differ when the window or the driver refuses) **[fact]**; they become
  overrides.
- Before each `beginFrame` of the resolved `GpuDevice`, the `Engine` calls `setVsync` when `DisplaySettings::vsync`
  differs from the value it last passed. A change written during frame N reaches the device at the `beginFrame` of frame
  N + 1. With no `GpuDevice` (a headless run), nothing applies it.
- The mode in effect is read from the device (`engine.service<GpuDevice>().vsync()` or the plugin's device), not from
  `DisplaySettings`, which is the request.

How the `Engine` keeps "the value it last passed" is the builder's.

### 5.6 `render2d`

- `Device::setVsync` and `Device::vsync` become the `GpuDevice` overrides; games use `DisplaySettings`.
- `measureGpu` stays in the frame resource `Statistics` and on `Device::setMeasureGpu`: it is an instrument the Enxame
  turns on and off each frame (`games/enxame/desktop/frame_report.cpp:52`), not a player option. Unchanged.
  **[author decision]**

### 5.7 `sdl_renderer`

`Device::setVsync` and `Device::vsync` become the `GpuDevice` overrides. No other change.

### 5.8 `profiler`

| Before | After |
|---|---|
| `struct Options { uint32_t frames = 600; }` | `struct Config { uint32_t frames = 600; }` |
| `Plugin` default constructed | `explicit Plugin(Config config = {})` |
| `start(const Options& options = {})`, a second call before the first frame replaces the options | `start()`, the ring size comes from `Config::frames` |

Callers to update: `inspector_imgui`'s install calls `profiler.start()` (unchanged form); the tests of `profiler` and
`inspector_imgui` that call `start({.frames = N})` install the plugin with `installPlugin<profiler::Plugin>({.frames = N})`.

`setFrozen` stays a method: freezing the timeline is a debugging action from the inspector, not an option a game or
player tunes. **[author decision]**

## 6. Documentation and changelog

- `docs/reference/cpp/plugins.md`: `PluginConfigs`, the `installPlugin` overload, the `Config`/`Settings` convention and
  the side rule.
- `docs/reference/cpp/engine-and-systems.md`: `EngineConfig::display`, `DisplaySettings`.
- `docs/explanation/architecture/host-devices.md` and the `GpuDevice` reference: `setVsync`, `vsync`, when the `Engine`
  applies them.
- `docs/reference/native-host.md`: `Game::configurePlugins`, the order in `runGame`.
- `docs/reference/cmake.md`: the generated `setUpGame` example.
- `docs/reference/plugins/render2d.md`, `sdl-renderer.md`: vsync through `DisplaySettings`. `profiler.md`: `Config`.
- `docs/how-to/use-a-plugin.md` (set a config, change a setting from an options menu, the side limit),
  `write-a-plugin.md` (declare them), `drive-the-loop-yourself.md`.
- `docs/explanation/plugins.md`: why options live outside the schema, the two channels, the side rule.
- `docs/reference/glossary.md`: rows for plugin config, plugin settings and display settings.
- `CHANGELOG.md`, `## Unreleased`: added and removed APIs, including `profiler::Options` and `start(const Options&)`.
- The `add-plugin` skill: a new plugin with options follows the convention.

## 7. Tests

- `app`: `PluginConfigs` set/replace/take/default; `installPlugin<P>(Config)` passes the config; a config left over is a
  death case (`contract_death`) naming the plugin type; `setUpGame` with no configs still works.
- `app`: with a fake `GpuDevice`, a change of `DisplaySettings::vsync` reaches `setVsync` once, before the next
  `beginFrame`; no change, no call; `EngineConfig::display` is the initial value.
- Fixture plugin (§5.1): its `Config` reaches it; a render system changes its frame-side `Settings` and the plugin sees it
  the same frame or the next, as it documents; a step system changes its simulation-side `Settings`.
- `native_host`: `configurePlugins` runs before `setUpGame` and its configs reach the plugins.
- `render2d`, `sdl_renderer`: the existing vsync tests go through `GpuDevice`.
- `profiler`: `Config::frames` sizes the ring.

## 8. Open

Nothing blocks planning.

## 9. Left to the builder

- The shape of the helper that picks the `installPlugin` overload (§5.2).
- The internal storage of `PluginConfigs`.
- How the `Engine` keeps the last vsync it passed (§5.5).
- The name of the fixture plugin and its systems (§5.1).
