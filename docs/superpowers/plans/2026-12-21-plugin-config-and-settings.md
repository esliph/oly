# Plugin config and settings Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every plugin takes a typed `Config` when it is installed and a `Settings` resource it applies while the game runs; the engine gets `app::DisplaySettings` with vsync for whichever renderer the game chose.

**Architecture:** `app::PluginConfigs` carries one `Config` per plugin type into the generated `setUpGame`, which installs each plugin through a helper that picks `installPlugin<P>(Config)` when `P::Config` exists. `Settings` is a plain resource the plugin inserts on its own side (frame or `World`). The `Engine` inserts `DisplaySettings` as a frame resource and passes a changed `vsync` to the resolved `GpuDevice` before `beginFrame`.

**Tech Stack:** C++23, CMake (`cmake/OlyGame.cmake` generates `setUpGame`), doctest, Docker toolchain through `./spur`.

**Spec:** `docs/superpowers/specs/2026-12-21-plugin-config-and-settings-design.md`

## Global Constraints

- `engine/` never depends on `plugins/`; generated code names plugins, the engine does not.
- Glossary names; no aliases or compatibility `using` with old names (`profiler::Options` is removed, not aliased).
- Every public API change updates `docs/` and `## Unreleased` of `CHANGELOG.md` in the same change (`docs/reference/contributor/docs-style.md`).
- Options never go in a `.oly` schema; `physics2d::ColliderSettings` stays as it is.
- No `Config`/`Settings` in the C API or TS; `olyEngineCreate` keeps calling `setUpGame(engine)`.
- `OLY_ASSERT` messages name the operation and the type.
- Code style: `docs/reference/contributor/code-style.md` (attributes first in a class, braces everywhere, full names); format with `./spur format <files>`.
- Tests through the `add-test-case` skill; on plugin work run only the touched plugins' suites; `./spur test` once at the end.

## Review Focus

- A plugin with a `Config` whose `Plugin(Config = {})` is the only constructor: `installPlugin<P>()` (no argument) still compiles and uses the defaults — Task 1 test.
- `DisplaySettings::vsync` written twice in one frame: exactly one `setVsync` at the next `beginFrame`, with the last value — Task 4 test.
- A frame where `beginFrame` returns false (minimized): the request is still passed before that call, and is not passed again on the next frame — Task 4 test.
- `PluginConfigs::set` twice for the same plugin: the second replaces the first, and `checkAllTaken` does not count it twice — Task 1 test.
- `setUpGame(engine)` with no configs on every existing fixture game: same plugins installed as before — Task 2 runs the existing fixture suites.

---

### Task 1: `PluginConfigs` and `installPlugin<P>(Config)`

**Files:**
- Create: `engine/runtime/app/include/oly/app/plugin_configs.hpp`
- Modify: `engine/runtime/app/include/oly/app/engine.hpp` (next to `installPlugin`, line ~368)
- Test: `engine/runtime/app/tests/plugins.cpp`, `engine/runtime/app/tests/contract_death.cpp`

**Interfaces:**
- Produces:
  - `template <class P> concept HasPluginConfig = requires { typename P::Config; };` in `oly::app`
  - `class PluginConfigs` with `template <HasPluginConfig P> void set(typename P::Config config)`, `template <HasPluginConfig P> typename P::Config take()`, `void checkAllTaken() const`
  - `template <class P> requires HasPluginConfig<P> P& Engine::installPlugin(typename P::Config config)`
  - free `template <class P> P& installPluginFrom(Engine& engine, PluginConfigs& configs)`: `take<P>()` and the overload when `HasPluginConfig<P>`, else `installPlugin<P>()`

- [ ] **Step 1: Write the failing tests** in `plugins.cpp`, with a local `ConfiguredPlugin { struct Config { uint32_t slots = 4; }; explicit ConfiguredPlugin(Config config = {}); Config received; }` and an existing default-constructible plugin:
  - `"installPlugin passes the config to the plugin"`: `installPlugin<ConfiguredPlugin>({.slots = 9}).received.slots == 9`.
  - `"installPlugin with no config gives the plugin its defaults"`: `.received.slots == 4`.
  - `"PluginConfigs take returns the config set, then the default"`: `set<ConfiguredPlugin>({.slots = 2})`; first `take` is 2, second is 4.
  - `"PluginConfigs set replaces an earlier config for the same plugin"`: set 2 then 3; `take` is 3; `checkAllTaken()` then passes.
  - `"installPluginFrom installs a plugin without a Config the usual way"`.
  - Death case in `contract_death.cpp`: `set<ConfiguredPlugin>({})`, then `checkAllTaken()` stops with a message containing `config set for plugin` and the type name.
- [ ] **Step 2:** `./spur check app` — FAIL: `plugin_configs.hpp` not found.
- [ ] **Step 3: Implement.** Storage: `std::unordered_map<PluginKey, Entry>` where `Entry` holds `std::shared_ptr<void>` (or a `std::unique_ptr` with a deleter) and `std::string_view typeName` from `core::typeName<P>()`. `checkAllTaken` asserts with `"setUpGame: config set for plugin \"{}\", which the game does not turn on"` on the first entry left. The `installPlugin` overload keeps the two existing asserts and replaces the `is_default_constructible` `static_assert` with `std::is_constructible_v<P, typename P::Config>`; extract the shared asserts into one private helper so the two overloads do not repeat them.
- [ ] **Step 4:** `./spur check app` — PASS; `./spur check app contract_death` — PASS.
- [ ] **Step 5: Commit** — `feat(app): pass a Config to a plugin when it is installed`.

### Task 2: generated `setUpGame(Engine&, PluginConfigs)`

**Files:**
- Modify: `engine/runtime/app/include/oly/app/game.hpp`, `cmake/OlyGame.cmake` (lines ~94-113)
- Modify (hand-written `setUpGame`): `engine/runtime/capi/tests/contract_death.cpp`, `engine/runtime/capi/tests/test_schema_registry.cpp`, `engine/environments/native/host/tests/game.cpp`
- Test: `engine/testing/fixture/plugins/native/plugins_test.cpp`

**Interfaces:**
- Consumes: `PluginConfigs`, `installPluginFrom<P>` (Task 1).
- Produces: `void setUpGame(Engine& engine, PluginConfigs configs = {});` (default argument on the declaration in `game.hpp`).

- [ ] **Step 1: Write the failing test** `"setUpGame with an empty PluginConfigs installs the same plugins"` in `plugins_test.cpp`: `setUpGame(engine, oly::app::PluginConfigs{})` then the same checks as the existing `"setUpGame installs the dependency before the plugin that needs it"`.
- [ ] **Step 2:** `./spur check fixture` (or the suite name of `plugin_fixture_game`) — FAIL: no matching `setUpGame`.
- [ ] **Step 3: Implement.** The generator emits, per plugin with a `plugin.hpp`, `    oly::app::installPluginFrom<${pluginNamespace}::Plugin>(engine, configs);\n`, includes `oly/app/plugin_configs.hpp`, and ends the body with `configs.checkAllTaken();`. Update the comment at the top of `OlyGame.cmake` and the three hand-written test definitions to the new signature.
- [ ] **Step 4:** run the fixture suites (`native`, `namespaces`, `order`, `saves`) and `./spur check capi`, `./spur check native_host` — PASS.
- [ ] **Step 5: Commit** — `feat(app): let setUpGame take the plugins' configs`.

### Task 3: fixture plugin `tuning`

**Files:**
- Create: `engine/testing/fixture/plugins/tuning/` (`CMakeLists.txt`, `include/oly/tuning/plugin.hpp`, `src/plugin.cpp`, a `tuning.oly` only if `oly_add_engine_plugin` requires one), `engine/testing/fixture/plugins/tuning_game/` (`CMakeLists.txt`, a minimal `.oly`, `tuning_test.cpp`)
- Modify: `engine/testing/CMakeLists.txt` (`add_subdirectory` for the plugin; the game in the native branch; `oly_register_target` in the web branch)

**Interfaces:**
- Consumes: Tasks 1-2.
- Produces, in `namespace tuning`: `struct FrameSettings { float gain = 1.0f; }`, `struct SimulationSettings { int32_t step = 1; }`, `struct Config { uint32_t slots = 8; FrameSettings frame; SimulationSettings simulation; }`, `class Plugin` with `explicit Plugin(Config config = {})` and `uint32_t slots() const`. `install` inserts `FrameSettings` with `insertFrameResource` and `SimulationSettings` with `world.insertResource`, and adds one render system that copies `FrameSettings::gain` to a frame resource `AppliedGain` and one step system that adds `SimulationSettings::step` to a resource `Total`.

Deviation from the spec's single `Settings` name: the fixture needs one settings type per side, so it names them by side. Real plugins keep `Settings`.

- [ ] **Step 1: Write the failing tests** in `tuning_test.cpp`:
  - `"a config set for tuning reaches the plugin"`: `configs.set<tuning::Plugin>({.slots = 3})`, `setUpGame(engine, configs)`, `plugin<tuning::Plugin>().slots() == 3`.
  - `"tuning without a config gets the defaults"`: `slots() == 8`, `frameResource<FrameSettings>().gain == 1.0f`.
  - `"a render system changes the frame-side settings"`: a game render system with `FrameRes<tuning::FrameSettings>` sets `gain = 2`; after two frames `AppliedGain == 2` (the plugin documents "the next frame").
  - `"a step system changes the simulation-side settings"`: an `Update` system with `Res<tuning::SimulationSettings>` sets `step = 5`; after the next steps `Total` grows by 5 per step.
- [ ] **Step 2:** `./spur check fixture tuning` — FAIL (target does not exist).
- [ ] **Step 3: Implement** the plugin and the game per the Interfaces block.
- [ ] **Step 4:** `./spur check fixture tuning` — PASS.
- [ ] **Step 5: Commit** — `test(fixture): plugin with a Config and Settings on both sides`.

### Task 4: `DisplaySettings` and `GpuDevice` vsync

**Files:**
- Modify: `engine/runtime/app/include/oly/app/host_devices.hpp`, `engine/runtime/app/include/oly/app/engine.hpp` (`EngineConfig`, `Engine` members), `engine/runtime/app/src/engine.cpp` (constructor; before `beginFrame` at line ~694)
- Test: `engine/runtime/app/tests/host_devices.cpp`

**Interfaces:**
- Produces: `struct DisplaySettings { bool vsync = true; };` in `host_devices.hpp`; `EngineConfig::display` of type `DisplaySettings` (last field); `GpuDevice::setVsync(bool enabled) = 0` and `GpuDevice::vsync() const = 0`.

- [ ] **Step 1: Write the failing tests** with a fake `GpuDevice` that records each `setVsync` argument and each `beginFrame`:
  - `"EngineConfig::display is the initial DisplaySettings"`: `{.display = {.vsync = false}}` → `frameResource<DisplaySettings>().vsync == false`, and the first frame calls `setVsync(false)` once, before `beginFrame`.
  - `"a change of DisplaySettings::vsync reaches the device once, before the next beginFrame"`: after frame 1, set `vsync = false` between frames; frame 2 records exactly one new `setVsync(false)`, ordered before its `beginFrame`.
  - `"vsync written twice in one frame reaches the device once with the last value"`: starting from `true`, a render system writes `false` then `true` in frame 2 → no new call at frame 3; in frame 3 it writes `true` then `false` → exactly one `setVsync(false)` at frame 4.
  - `"no change of vsync, no call"`: three frames, one call total (the first).
  - `"a frame the device skips still takes the vsync request"`: fake `beginFrame` returns false on frame 2; the change written before frame 2 is passed once, and not again on frame 3.
  - `"a headless engine keeps DisplaySettings and applies nothing"`: no device, frames run.
- [ ] **Step 2:** `./spur check app host_devices` — FAIL.
- [ ] **Step 3: Implement.** Constructor inserts `DisplaySettings` from `config.display`. `Engine` keeps `std::optional<bool> passedVsync_`; before `beginFrame`, when `gpuDevice_ != nullptr` and the frame resource differs from `passedVsync_`, call `setVsync` and store it. Update every existing fake `GpuDevice` in the app tests to implement the two new methods.
- [ ] **Step 4:** `./spur check app` — PASS.
- [ ] **Step 5: Commit** — `feat(app): DisplaySettings carries vsync to the chosen GpuDevice`.

### Task 5: `render2d` and `sdl_renderer` devices

**Files:**
- Modify: `plugins/render2d/native/include/oly/render2d/device.hpp`, `plugins/sdl_renderer/native/include/oly/sdl_renderer/device.hpp`
- Test: `plugins/render2d/native/tests/device.cpp`, `plugins/sdl_renderer/native/tests/device.cpp`
- Check callers: `grep -rn "setVsync" plugins games` (Enxame included)

**Interfaces:**
- Consumes: `GpuDevice::setVsync/vsync`, `DisplaySettings` (Task 4).

- [ ] **Step 1: Change the existing vsync tests** to write `engine.frameResource<oly::app::DisplaySettings>().vsync = false` and read `engine.service<oly::app::GpuDevice>().vsync()`, keeping their assertions.
- [ ] **Step 2:** `./spur check render2d` and `./spur check sdl_renderer` — FAIL or pass depending on Task 4 wiring; any failure must be about the mode in effect.
- [ ] **Step 3: Implement.** Both `setVsync(bool) noexcept override` and `vsync() const noexcept override`; contracts unchanged. Game code that called `Device::setVsync` moves to `DisplaySettings`.
- [ ] **Step 4:** both suites PASS.
- [ ] **Step 5: Commit** — `feat(render2d,sdl_renderer): apply vsync through GpuDevice`.

### Task 6: `profiler::Config`

**Files:**
- Modify: `plugins/profiler/native/include/oly/profiler/plugin.hpp`, its `src/`
- Test: `plugins/profiler/native/tests/recorder.cpp` (lines 81, 111, 324, 336, 364), `plugins/inspector_imgui/native/tests/overlay.cpp` (lines 615, 628)

**Interfaces:**
- Produces: `struct Config { uint32_t frames = 600; }`; `explicit Plugin(Config config = {})`; `void start()`. `Options` and `start(const Options&)` are removed.

- [ ] **Step 1: Rewrite the tests** to `installPlugin<oly::profiler::Plugin>({.frames = N})` then `start()`; add `"Config::frames sizes the ring"`: `{.frames = 3}`, run 5 frames, the trace holds 3 frames.
- [ ] **Step 2:** `./spur check profiler` — FAIL (no `Config`).
- [ ] **Step 3: Implement**; drop the "a second start before the first frame replaces the options" path and its comment.
- [ ] **Step 4:** `./spur check profiler`, `./spur check inspector_imgui` — PASS.
- [ ] **Step 5: Commit** — `feat(profiler)!: take the ring size from Config`.

### Task 7: `native_host::Game::configurePlugins`

**Files:**
- Modify: `engine/environments/native/host/include/oly/native_host/game.hpp`, `engine/environments/native/host/src/game.cpp` (`runGame`, line ~68)
- Test: `engine/environments/native/host/tests/game.cpp`

**Interfaces:**
- Produces: `virtual void configurePlugins(oly::app::PluginConfigs& configs);` (default does nothing).

- [ ] **Step 1: Write the failing test** `"runGame calls configurePlugins after the window and before setUpGame, and its configs reach setUpGame"`: the test's own `setUpGame` records the order and the `PluginConfigs` it received (via a plugin with a `Config` it installs through `installPluginFrom`); the game's override sets a value; assert the order `configurePlugins` → `setUpGame` → `onStart` and the value.
- [ ] **Step 2:** `./spur check native_host` — FAIL.
- [ ] **Step 3: Implement**: `runGame` builds `PluginConfigs configs`, calls `game.configurePlugins(configs)` after `installWindow`, then `setUpGame(engine, std::move(configs))`.
- [ ] **Step 4:** `./spur check native_host` — PASS.
- [ ] **Step 5: Commit** — `feat(native_host): let a game configure its plugins`.

### Task 8: documentation, changelog and skill

**Files:** every page of spec §6: `docs/reference/cpp/plugins.md`, `docs/reference/cpp/engine-and-systems.md`, `docs/explanation/architecture/host-devices.md`, `docs/reference/native-host.md`, `docs/reference/cmake.md`, `docs/reference/plugins/render2d.md`, `sdl-renderer.md`, `profiler.md`, `docs/how-to/use-a-plugin.md`, `write-a-plugin.md`, `drive-the-loop-yourself.md`, `docs/explanation/plugins.md`, `docs/reference/glossary.md`, `CHANGELOG.md`, the `add-plugin` skill.

- [ ] **Step 1:** Write each page following `docs/reference/contributor/docs-style.md`: the `Config`/`Settings` convention and the side rule, `PluginConfigs`, the `installPlugin` overload, `DisplaySettings` (request) vs `GpuDevice::vsync()` (mode in effect), the frame N → N + 1 delay, `configurePlugins` order, glossary rows "plugin config", "plugin settings", "display settings". Changelog `## Unreleased`: added APIs; removed `profiler::Options`, `profiler::Plugin::start(const Options&)`; changed `setUpGame` signature.
- [ ] **Step 2:** `grep -rn "Options\b\|start({" docs plugins/profiler` finds no stale profiler reference; `./spur format-check` passes.
- [ ] **Step 3:** `./spur test` — PASS.
- [ ] **Step 4: Commit** — `docs: plugin config and settings`.
