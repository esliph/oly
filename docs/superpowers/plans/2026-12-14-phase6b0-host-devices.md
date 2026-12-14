# Phase 6b-0: host devices — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The native host provides only the window and the event loop; the GPU device becomes a frame service that a plugin
(`sdl_renderer`) provides and the game chooses, and `Engine::frame` brackets the frame phases with it.

**Architecture:** `app` gains the host-device contracts (`HostWindow`, `GpuDevice`, `letterbox`) and frame services, a second
service store whose providers are built by factories, only the chosen one runs, and the results live on the frame side.
`Engine::frame` calls `beginFrame`/`present` of the resolved `GpuDevice` around the frame phases. `native_host::Window`
opens only an SDL window, implements `HostWindow` and owns the event filters of the removed `Surface`; the new plugin
`plugins/sdl_renderer/` creates the `SDL_Renderer` on it.

**Tech Stack:** C++20, SDL3 (static), Dear ImGui (`inspector_imgui`), doctest, CMake through `./spur` (Docker only).

**Spec:** `docs/superpowers/specs/2026-12-14-phase6b0-host-devices-design.md`

## Global Constraints

- Toolchain only through `./spur <task>` from Git Bash; no compiler on the host.
- Code style: `docs/reference/contributor/code-style.md` and the `code-style` skill. Blank lines separate steps, not
  statements; a multi-line scope gets a blank line before and after; `return` gets one before it unless its scope has one
  or two statements; at most one blank line in a row. Default is no comment: only the why, a non-obvious contract, an
  external constraint. Run `./spur format <files>` on every touched `.cpp`/`.hpp`.
- `OLY_ASSERT` messages name the operation, the role or type, and the provider.
- `Surface` is removed, not aliased; `Window::renderer()` is removed. No compatibility `using`.
- `engine/` never depends on `plugins/`; `app` stays free of SDL (it serves `web` too).
- The web host, the C API and the TS client do not change.
- Every public API change updates `docs/` and `CHANGELOG.md` `## Unreleased` in the same commit.
- New tests through the `add-test-case` skill (new suite, new `TEST_CASE`, or `contract_death` case).
- Native-host and `sdl_renderer` tests run with `SDL_VIDEO_DRIVER=dummy`.

## Review Focus

1. **A window whose pixel density is not 1 (HiDPI).** Mouse events come in window points, the viewport is in pixels: a press
   in the logical area must hit the same logical cell at density 2. Test in Task 5 (`toLogical` at density 2).
2. **The logical size changed after the first frame** (`setLogicalSize` from a system or between frames). The renderer and the
   pointer translation must both use the new size from the next frame on. Test in Task 4.
3. **An exception from `beginFrame` or `present`.** The frame is left like a system exception; the next `frame` recovers and
   brackets again. Test in Task 3.
4. **`sdl_renderer` installed in a run with no `HostWindow`** (headless engine, a test). The factory returns null, the role
   resolves to no provider, frames run unbracketed, nothing crashes. Test in Task 4.
5. **An `Engine` destroyed before its first `frame`.** No factory runs, no device is created, teardown is clean. Test in Task 2.

---

### Task 1: Host-device contracts and `letterbox`

**Files:**
- Create: `engine/runtime/app/include/oly/app/host_devices.hpp`, `engine/runtime/app/src/host_devices.cpp`
- Create: `engine/runtime/app/tests/host_devices.cpp`; Modify: `engine/runtime/app/tests/CMakeLists.txt`
- Modify: `docs/reference/cpp/engine-and-systems.md` (section "Host devices"), `CHANGELOG.md` (`### Added`)

**Interfaces:**
- Produces, in `namespace oly::app`, exactly as spec §6.1: `struct Extent { uint32_t width; uint32_t height; }`,
  `struct Viewport { float x; float y; float width; float height; }`, `Viewport letterbox(Extent pixels, Extent logical) noexcept`,
  `class HostWindow` (`nativeHandle`, `pixelSize`, `logicalSize`, `setLogicalSize`), `class GpuDevice` (`bool beginFrame()`,
  `void present()`). Copy the declarations and the two comments of spec §6.1 verbatim.

`letterbox` must give the rectangle SDL3's `SDL_LOGICAL_PRESENTATION_LETTERBOX` gives, so the pointer and the picture agree to
the pixel (spec §8, first risk). The rule, to write in the function and record in a one-line comment ("matches SDL3's
letterbox rounding"):

- Either extent has a zero side: `{0, 0, 0, 0}`.
- Logical aspect greater than the window's: `scale = pixels.width / logical.width`, `width = pixels.width`,
  `height = floor(logical.height * scale)`, `x = 0`, `y = (pixels.height - height) / 2` (not rounded).
- Otherwise (equal aspect included): `scale = pixels.height / logical.height`, `height = pixels.height`,
  `width = floor(logical.width * scale)`, `y = 0`, `x = (pixels.width - width) / 2`.

- [ ] **Step 1: Write the failing tests** in `tests/host_devices.cpp` (suite `app.host_devices`):

```cpp
TEST_CASE("letterbox fills a window of the same aspect") {
  const Viewport viewport = letterbox({1280, 720}, {640, 360});

  CHECK(viewport.x == 0.0f);
  CHECK(viewport.y == 0.0f);
  CHECK(viewport.width == 1280.0f);
  CHECK(viewport.height == 720.0f);
}

TEST_CASE("letterbox centers the logical area in a wider window") {
  const Viewport viewport = letterbox({1280, 720}, {640, 480});

  CHECK(viewport.x == 160.0f);
  CHECK(viewport.y == 0.0f);
  CHECK(viewport.width == 960.0f);
  CHECK(viewport.height == 720.0f);
}

TEST_CASE("letterbox centers the logical area in a taller window") {
  const Viewport viewport = letterbox({640, 480}, {640, 360});

  CHECK(viewport.x == 0.0f);
  CHECK(viewport.y == 60.0f);
  CHECK(viewport.width == 640.0f);
  CHECK(viewport.height == 360.0f);
}

TEST_CASE("letterbox floors the fitted side and keeps a half-pixel offset") {
  const Viewport viewport = letterbox({1001, 500}, {640, 360});

  CHECK(viewport.width == 888.0f);
  CHECK(viewport.height == 500.0f);
  CHECK(viewport.x == 56.5f);
}

TEST_CASE("letterbox of a minimized window is empty") {
  const Viewport viewport = letterbox({0, 0}, {640, 360});

  CHECK(viewport.width == 0.0f);
  CHECK(viewport.height == 0.0f);
}
```

- [ ] **Step 2:** `./spur test` — expected: build fails, `host_devices.hpp` not found.
- [ ] **Step 3:** Write `host_devices.hpp` and `letterbox` in `host_devices.cpp`; register the suite.
- [ ] **Step 4:** `./spur test` — expected: `app.host_devices` passes, nothing else changes.
- [ ] **Step 5:** Add the "Host devices" section to `engine-and-systems.md` (the two roles, `letterbox`'s rule) and the
  `### Added` line to `CHANGELOG.md`; `./spur format` the files; commit `feat(app): host-device contracts and letterbox`.

---

### Task 2: Frame services

**Files:**
- Create: `engine/runtime/app/include/oly/app/frame_service.hpp`, `engine/runtime/app/src/frame_service.cpp`
- Modify: `engine/runtime/app/include/oly/app/engine.hpp`, `engine/runtime/app/src/engine.cpp`,
  `engine/runtime/app/include/oly/app/service.hpp`, `engine/runtime/app/src/service.cpp`
- Create: `engine/runtime/app/tests/frame_services.cpp`; Modify: `engine/runtime/app/tests/contract_death.cpp`,
  `engine/runtime/app/tests/CMakeLists.txt`
- Modify: `docs/reference/cpp/engine-and-systems.md` (section "Frame services"), `docs/reference/glossary.md`,
  `docs/reference/errors.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: `HostWindow`, `GpuDevice` (Task 1, used only in tests here).
- Produces, in `namespace oly::app`:

```cpp
template <class Role>
struct FrameService {
  Role* implementation;
  std::string_view provider;
};

template <class Provider>
using FrameServiceFactory = std::function<std::unique_ptr<Provider>(Engine& engine)>;
```

  and on `Engine`:

```cpp
template <class Role, class Provider>
void provideFrameService(std::string_view provider, FrameServiceFactory<Provider> factory);

template <class Role>
void chooseFrameService(std::string_view provider);

// Resolves the role on the first call; nullptr when it has no provider or the chosen factory returned null.
template <class Role>
Role* frameService();
```

Decisions the implementer cannot make alone:

- `provideFrameService` `static_assert`s `std::is_base_of_v<Role, Provider>`.
- The choice rule is the one of `pickProvider` (`service.cpp`). Factor it into one function over the providers' names that both
  registries call, with the operation name as the assert prefix (`"service"` / `"frameService"`). The existing
  `contract_death` expectations of `two_providers_without_choice` and `choose_absent_provider` stay unchanged.
- `detail::FrameServiceRegistry` (in `frame_service.hpp`) mirrors `ServiceRegistry`: roles by a dense key, providers by name in
  call order, `chosen`, `resolved`, a `sealed_` flag set by `resolveAll`. Each provider keeps its name and a type-erased
  factory. Only the picked factory runs; the others are dropped unrun (`clear()` the role's providers once resolved).
- The registry owns every resolved provider object and destroys them in reverse resolution order. On resolution it inserts
  into `Engine::frameResources_`: `FrameService<Role>{implementation, name}` (owned by the store) and the provider under its
  own type `Provider` with a no-op destroy (`ResourceStore::adopt`). If `adopt` refuses (the type was already inserted),
  `OLY_ASSERT` naming the operation, the role and the provider type.
- A role being resolved carries a `resolving` flag; asking for it again from a factory is an `OLY_ASSERT` naming both roles:
  the one asked for and the one whose factory asked (keep a stack of roles being resolved).
- `Engine` members: declare `detail::FrameServiceRegistry frameServices_;` right after `frameResources_` and before
  `services_`/`plugins_`, so destruction runs plugins → frame services → frame resources (spec §6.1, teardown). Comment the
  declaration with that reason, like the neighboring members.
- `closeRegistration` calls `frameServices_.resolveAll(*this)` right after `services_.resolveAll(world_)` and before the
  systems' parameters resolve.
- `provideFrameService` and `chooseFrameService` after the role resolved or after `resolveAll`: `OLY_ASSERT`, same wording as
  the services (`"provideFrameService: role \"%s\" provider \"%.*s\" provided after the role was resolved ..."`). All three
  calls `OLY_ASSERT(!onSimulationSide())`.
- Public API comments on the three `Engine` functions: who may call them and when, that only the chosen factory runs, and that
  a factory may call `frameService<OtherRole>()`. Nothing more.

- [ ] **Step 1: Write the failing tests** in `tests/frame_services.cpp` (suite `app.frame_services`). Fakes: `FakeWindow : HostWindow`
  and `FakeDevice : GpuDevice` whose destructors push `"window"` / `"device"` into a shared `std::vector<std::string>`, and a
  `LoggingPlugin` whose destructor pushes `"plugin"`. Cases and assertions:
  - `"a single provider resolves with no choice and is reachable as FrameService and under its own type"`: provide `FakeDevice`
    as `GpuDevice` under `"fake"`; a `Render` system takes `FrameRes<const FrameService<GpuDevice>>` and `FrameRes<FakeDevice>`
    and records `service->provider == "fake"` and `service->implementation == &*device`; after `frame(0.0)` both hold.
  - `"only the chosen provider's factory runs"`: providers `"first"` and `"second"`, each factory sets its own flag;
    `chooseFrameService<GpuDevice>("second")`; after `frame(0.0)`: `!firstRan && secondRan`,
    `engine.frameService<GpuDevice>()` is the second's object.
  - `"a factory may resolve another role, and teardown destroys the plugins, then the services in reverse order"`:
    `FakeDevice`'s factory reads `engine.frameService<HostWindow>()` and `REQUIRE`s it non-null; `LoggingPlugin` installed;
    `frame(0.0)`; destroy the `Engine`; `CHECK(log == std::vector<std::string>{"plugin", "device", "window"})`.
  - `"a factory that returns null resolves the role to no provider"`: `frameService<GpuDevice>() == nullptr`,
    `tryFrameResource<FrameService<GpuDevice>>() == nullptr`.
  - `"an Engine destroyed before its first frame runs no factory"`: provide one with a flag; destroy the `Engine`; flag false.
- [ ] **Step 2: Write the failing `contract_death` cases** (add to `contractDeathCases` in `CMakeLists.txt`):

| Case | Setup | Expected substrings |
|---|---|---|
| `two_frame_providers_without_choice` | `GpuDevice` from `"first"` and `"second"`, `frame(0.0)` | `"frameService"`, `"GpuDevice"`, `"first"`, `"second"`, `"chose none"` |
| `choose_absent_frame_provider` | one provider, choose `"ghost"`, `frame(0.0)` | `"frameService"`, `"GpuDevice"`, `"ghost"`, `"no provider"` |
| `provide_frame_service_twice` | `"first"` twice | `"provideFrameService"`, `"GpuDevice"`, `"already provided"` |
| `provide_frame_service_after_resolution` | `frameService<GpuDevice>()`, then provide | `"provideFrameService"`, `"after the role was resolved"` |
| `frame_service_cycle` | `GpuDevice` factory reads `HostWindow`, `HostWindow` factory reads `GpuDevice` | `"frameService"`, `"cycle"`, `"GpuDevice"`, `"HostWindow"` |

- [ ] **Step 3:** `./spur test` — expected: build fails, `provideFrameService` is not a member of `Engine`.
- [ ] **Step 4:** Implement the registry, the `Engine` API and the factored choice rule.
- [ ] **Step 5:** `./spur test` — expected: `app.frame_services`, the five new death cases and every existing `services` and
  `contract_death` case pass.
- [ ] **Step 6:** Docs: "Frame services" in `engine-and-systems.md` (rules of spec §6.1: choice, only the chosen factory runs,
  null factory, two insertions, teardown order, unchosen provider's `FrameRes` gives the existing "not inserted" error);
  `glossary.md` row "frame service"; `errors.md` the five messages; `CHANGELOG.md` `### Added`. Format; commit
  `feat(app): frame services`.

---

### Task 3: The frame bracket

**Files:**
- Modify: `engine/runtime/app/include/oly/app/engine.hpp`, `engine/runtime/app/src/engine.cpp`
- Modify: `engine/runtime/app/tests/frame_services.cpp`
- Modify: `docs/reference/contract/loop.md` (the order of a frame), `CHANGELOG.md`

**Interfaces:**
- Consumes: `Engine::frameService<GpuDevice>()` (Task 2), `GpuDevice` (Task 1).
- Produces: no new public function. Behavior of spec §6.2.

Decisions:

- `Engine` keeps `GpuDevice* gpuDevice_ = nullptr;`, set in `closeRegistration` after the frame services resolve.
- One private `void runFramePhases()` replaces the two `for (phase : framePhases_) runPhase(phase);` loops in
  `runPipelinedFrame` and `runExtractionAndRender`: with a device, `if (!gpuDevice_->beginFrame()) return;` then the phases,
  then `present()`; without one, the phases only.
- The render timing (`renderStartNanoseconds`/`renderEndNanoseconds`) keeps measuring the phases only: `beginFrame` and
  `present` stay outside it, so the timing means what it meant (the present was in the host before).
- `setHidden` and the early return of `frame` while hidden do not change. No `try`: an exception from `beginFrame` or
  `present` leaves `frame` with `inFrame_` set, and `recoverFromInterruptedFrame` handles the next call as for a system.

- [ ] **Step 1: Write the failing tests** in `tests/frame_services.cpp`, each in two `SUBCASE`s, `pipelined = false` and
  `pipelined = true`. A `FakeDevice` logs `"begin"`/`"present"` into a `std::vector<std::string>` frame resource and returns a
  configurable `bool` from `beginFrame`; a phase `Overlay` is added with `addPhase<Overlay>(Frame{}).after<Render>()`.
  - `"beginFrame runs before the first frame phase and present after the last one"`: `Render` system logs `"render"`,
    `Overlay` system logs `"overlay"`; after `frame(0.0)`:
    `CHECK(log == std::vector<std::string>{"begin", "render", "overlay", "present"})`.
  - `"a beginFrame that returns false skips the frame phases but not the steps or the extraction"`: device answers `false`;
    counters in `Update`, `Extract` and `Render`; `frame(0.0)`, `frame(3.0 / 60)`, then `waitForSimulation()`:
    steps `> 0`, extraction count `== 2`, render count `== 0`, no `"present"` in the log.
  - `"with no GpuDevice the frame phases run unbracketed"`: no provider; `Render` runs once per `frame`.
  - `"an exception from beginFrame leaves the frame and the next frame brackets again"`: the device throws
    `std::runtime_error` on its first `beginFrame` only; `CHECK_THROWS_AS(engine.frame(0.0), std::runtime_error)`; then
    `engine.frame(1.0 / 60)` runs and the log ends with `"begin", "render", "overlay", "present"`.
- [ ] **Step 2:** `./spur test` — expected: the bracket cases fail (no `"begin"` in the log).
- [ ] **Step 3:** Implement `runFramePhases` and `gpuDevice_`.
- [ ] **Step 4:** `./spur test` — expected: all `app` suites pass, `essentials3d` included.
- [ ] **Step 5:** Docs: the order of a frame in `loop.md` gains the bracket; `CHANGELOG.md` line. Format; commit
  `feat(app): bracket the frame phases with the chosen GpuDevice`.

---

### Task 4: The `sdl_renderer` plugin

**Files:**
- Create: `plugins/sdl_renderer/native/CMakeLists.txt`,
  `plugins/sdl_renderer/native/include/oly/sdl_renderer/plugin.hpp`,
  `plugins/sdl_renderer/native/include/oly/sdl_renderer/device.hpp`,
  `plugins/sdl_renderer/native/src/plugin.cpp`, `plugins/sdl_renderer/native/src/device.cpp`,
  `plugins/sdl_renderer/native/tests/CMakeLists.txt`, `plugins/sdl_renderer/native/tests/device.cpp`
- Modify: `plugins/CMakeLists.txt` (inside `if(OLY_BUILD_NATIVE_HOST)`, before `inspector_imgui`)
- Create: `docs/reference/plugins/sdl-renderer.md`; Modify: `docs/reference/plugins/README.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: `HostWindow`, `GpuDevice` (Task 1); `provideFrameService`, `frameService` (Task 2).
- Produces, in `namespace oly::sdl_renderer`:

```cpp
class Device final : public app::GpuDevice {
 private:
  app::HostWindow& window_;
  SDL_Renderer* renderer_;
  app::Extent appliedLogicalSize_{0, 0};

 public:
  // Throws std::runtime_error with SDL's message when SDL cannot create the renderer.
  explicit Device(app::HostWindow& window);
  ~Device() override;
  Device(const Device&) = delete;
  Device& operator=(const Device&) = delete;

  SDL_Renderer* renderer() const noexcept;

  bool beginFrame() override;
  void present() override;
};

class Plugin final : public app::Plugin {
 public:
  void install(app::Engine& engine) override;
};
```

Decisions:

- CMake: `oly_add_engine_plugin(NAME sdl_renderer DEPENDS core app)` and
  `target_link_libraries(oly_sdl_renderer PUBLIC SDL3::SDL3-static)` (public: draw systems call SDL on `renderer()`). No
  `.oly`. It does not depend on `native_host`: it reaches the window only through `HostWindow`.
- `install` provides `GpuDevice` under `"sdl_renderer"`; the factory returns null when `engine.frameService<HostWindow>()` is
  null, otherwise `std::make_unique<Device>(*window)`.
- `Device(window)`: `SDL_CreateRenderer(static_cast<SDL_Window*>(window.nativeHandle()), nullptr)`, then
  `SDL_SetRenderVSync(renderer_, 1)`; keep the existing comment on the dummy driver having no vsync (from `window.cpp`).
- `beginFrame`: `false` when `SDL_GetWindowFlags` has `SDL_WINDOW_MINIMIZED` or a side of `window_.pixelSize()` is zero. Else,
  when `window_.logicalSize()` differs from `appliedLogicalSize_`, `SDL_SetRenderLogicalPresentation(..., LETTERBOX)` and
  remember it; then draw color black, `SDL_RenderClear`, return `true`. `present`: `SDL_RenderPresent`.
- Draw systems take `FrameRes<sdl_renderer::Device>` (mutable): two in one phase need an order.

- [ ] **Step 1: Write the failing tests** in `tests/device.cpp` (suite `sdl_renderer.device`, `SDL_VIDEO_DRIVER=dummy`). A
  test-local `TestWindow : app::HostWindow` opens a raw `SDL_CreateWindow("test", 320, 200, 0)` and stores a logical size.
  - `"the device presents the window's logical size, letterboxed"`: provide `TestWindow` as `HostWindow` (`"test"`), install
    `sdl_renderer::Plugin`, logical `{160, 200}`, `frame(0.0)`; `SDL_GetRenderLogicalPresentation(device->renderer(), ...)`
    gives `160`, `200`, `SDL_LOGICAL_PRESENTATION_LETTERBOX`.
  - `"a logical size changed between frames applies at the next frame"`: after the first frame,
    `window.setLogicalSize({320, 100})`, `frame(1.0 / 60)`; the presentation reads `320`, `100`.
  - `"a draw system reaches the device under its own type"`: a `Render` system takes `FrameRes<sdl_renderer::Device>` and
    records `device->renderer() != nullptr`.
  - `"with no HostWindow the role resolves to no provider and frames run"`: install the plugin only; `frame(0.0)` and
    `frame(1.0 / 60)` return; `engine.frameService<app::GpuDevice>() == nullptr`.
- [ ] **Step 2:** `./spur test` — expected: build fails, `oly/sdl_renderer/plugin.hpp` not found.
- [ ] **Step 3:** Implement the plugin and `Device`.
- [ ] **Step 4:** `./spur test` — expected: `sdl_renderer.device` passes.
- [ ] **Step 5:** Docs: `plugins/sdl-renderer.md` (what it provides, `FrameRes<sdl_renderer::Device>`, `renderer()`, logical size
  from the window, null without a window), the README row, `CHANGELOG.md` `### Added`. Format; commit
  `feat(plugins): sdl_renderer provides the GpuDevice over SDL_Renderer`.

---

### Task 5: The native host provides only the window; `inspector_imgui` follows

Removing `Surface` and `Window::renderer()` breaks `inspector_imgui`, which is in the same build, so both move in one commit.

**Files:**
- Modify: `engine/environments/native/host/include/oly/native_host/window.hpp`, `src/window.cpp`, `src/game.cpp`,
  `src/run.cpp`, `include/oly/native_host/detail/input_translation.hpp`, `src/input_translation.cpp`
- Delete: `include/oly/native_host/surface.hpp`, `src/surface.cpp`
- Rename: `tests/surface.cpp` → `tests/event_filters.cpp`; Modify: `tests/CMakeLists.txt`, `tests/window.cpp`,
  `tests/input.cpp`, `tests/game.cpp`, `tests/contract_death.cpp`
- Modify: `plugins/inspector_imgui/native/CMakeLists.txt` (`PLUGINS inspector sdl_renderer`),
  `include/oly/inspector_imgui/plugin.hpp`, `src/plugin.cpp`, `src/frontend.hpp`, `src/frontend.cpp`, `tests/overlay.cpp`
- Modify: `docs/reference/native-host.md`, `docs/reference/plugins/inspector-imgui.md`, `docs/reference/glossary.md`,
  `docs/how-to/save-and-restore.md`, `docs/how-to/gameplay/rebind-a-key.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: `HostWindow`, `Extent`, `letterbox` (Task 1); `provideFrameService` (Task 2); `sdl_renderer::Device` (Task 4).
- Produces, in `namespace oly::native_host`:

```cpp
// Opens only the window. Movable, so the Engine can own it as a frame resource; a moved-from Window closes nothing.
class Window final : public app::HostWindow {
 public:
  explicit Window(const WindowConfig& config); // throws std::runtime_error with SDL's message
  Window(Window&& other) noexcept;
  Window& operator=(Window&&) = delete;
  ~Window() override;

  SDL_Window* window() const noexcept;
  void* nativeHandle() const noexcept override;
  app::Extent pixelSize() const noexcept override;
  app::Extent logicalSize() const noexcept override;
  void setLogicalSize(app::Extent size) override;

  EventFilterId addEventFilter(EventFilter filter, void* userData);
  void removeEventFilter(EventFilterId filter);
  bool offer(const SDL_Event& event);
};

// Moves the window into the Engine as a frame resource and provides it as the HostWindow "sdl". runGame calls it
// before setUpGame; a test that drives its own Engine calls it the same way.
Window& installWindow(app::Engine& engine, Window window);
```

  `EventFilter`, `EventFilterId` and the comments of `addEventFilter`/`removeEventFilter`/`offer` move from `surface.hpp`
  unchanged, with `Surface` replaced by `Window`. `run(Engine&, Window&, RunOptions)` keeps its signature.
- Produces, in `oly::native_host::detail` (`input_translation.hpp`):

```cpp
struct LogicalPoint {
  float x;
  float y;
};

// Window points to the logical area, through letterbox in pixels.
LogicalPoint toLogical(app::Extent pixels, app::Extent logical, float pixelDensity, float x, float y) noexcept;
```

  and `InputTranslation::apply(Engine&, const Window&, SDL_Event&)` (the `SDL_Renderer*` parameter becomes the window).

Decisions:

- `Window(config)`: `SDL_CreateWindow(title, width, height, SDL_WINDOW_RESIZABLE)`; starting logical size is the config's
  width and height. The renderer, its logical presentation and vsync leave this file (Task 4 owns them).
- `installWindow`: `insertFrameResource(std::move(window))`, then `provideFrameService<HostWindow, BorrowedWindow>("sdl", ...)`
  whose factory returns a `BorrowedWindow` (in `window.cpp`'s unnamed namespace) forwarding the four `HostWindow` calls to the
  stored `Window&`: the Engine's frame resource owns the window, the frame service only borrows it.
- `runGame`: `Window& window = installWindow(engine, Window(game.windowConfig()));` after the `Engine` is built and before
  `setUpGame`; `onStart` and `run` get that reference.
- `run`: drop `SDL_SetRenderDrawColor`, `SDL_RenderClear`, `SDL_RenderPresent` and the `tryFrameResource<Surface>` lookup;
  offer each event to `window.offer` directly. Keep the hidden wait and the rest.
- Pointer translation: `toLogical(window.pixelSize(), window.logicalSize(), SDL_GetWindowPixelDensity(window.window()), x, y)`
  replaces `SDL_ConvertEventToRenderCoordinates` for motion and press; `insideLogicalArea` reads `window.logicalSize()`.
  `toLogical` multiplies the point by the density, subtracts the viewport origin and scales by `logical / viewport` per
  axis; with an empty viewport it returns the point unchanged.
- Death messages become `Window::addEventFilter` / `Window::removeEventFilter`, `type=Window`.
- `inspector_imgui`: `install` returns early unless `tryFrameResource<native_host::Window>()` is non-null. It still inserts
  `detail::FrontendHandle` and registers both phases and systems, but builds no `Frontend`. The Plugin keeps owning the
  `Frontend` (so it dies with the plugins, before the device); the handle points at the Plugin's slot, and `buildPanel`,
  which now also takes `FrameRes<native_host::Window>` and `FrameRes<sdl_renderer::Device>`, creates the `Frontend` when it is
  absent. `Frontend(app::Engine&, native_host::Window&, sdl_renderer::Device&, inspector::Plugin&)`; it registers its filter
  on the window and draws on `device.renderer()`. `drawOverlay` and the `Frontend` comments that name `Surface` follow.
  Update the class comment of `Plugin` ("Without a `native_host::Window` frame resource...").

- [ ] **Step 1: Update the tests first.**
  - `event_filters.cpp`: every `Surface surface(nullptr, nullptr)` becomes a `Window` with the dummy driver; the `Session`
    uses `installWindow`. Same cases, same assertions.
  - `window.cpp`: replace `"a window gives a renderer with the configured logical size"` with
    `"a window starts with the configured logical size and no renderer"`:
    `CHECK(window.logicalSize().width == 320)`, `height == 200`, `CHECK(SDL_GetRenderer(window.window()) == nullptr)`.
    Add `"a moved Window keeps the SDL window and the moved-from one closes nothing"`: move it into `installWindow`, the
    returned reference's `window()` equals the original pointer, and the window is still valid after the source dies
    (`SDL_GetWindowID(...) != 0`).
  - `input.cpp`: `Session::send` passes `window`; `"a press counts only inside the logical area"` calls
    `session.window.setLogicalSize({160, 200})` instead of the renderer call; same values. Add
    `"toLogical maps window points at pixel density 2"`:
    `toLogical({640, 400}, {160, 200}, 2.0f, 100, 50)` is `{20, 50}`; `toLogical({640, 400}, {160, 200}, 2.0f, 10, 50)` is
    `{-70, 50}` (the same cells as density 1 in the case above).
  - `game.cpp`: the probe reads `tryFrameResource<native_host::Window>()` at `setUpGame` (still not a `World` resource);
    rename `"runGame keeps the Window and its renderer alive while a plugin's destructor runs"` to
    `"runGame keeps the Window alive while a plugin's destructor runs"` (check `SDL_GetWindowID(window.window()) != 0`). Add
    `"runGame provides the window as the HostWindow sdl and creates no GpuDevice"`: a `Render` system of the probe game reads
    `FrameRes<const app::FrameService<app::HostWindow>>` and records `provider == "sdl"`; the probe plugin's destructor
    records `engine.tryFrameResource<app::FrameService<app::GpuDevice>>() == nullptr`. Both hold after `--frames 1`.
  - `contract_death.cpp`: `Window` instead of `Surface`, expected substrings `"Window::addEventFilter"` and
    `"Window::removeEventFilter"`.
  - `overlay.cpp`: `Session` builds the `Window` and calls `installWindow(engine(), ...)` in `startEngine`, installs
    `oly::sdl_renderer::Plugin` before the inspector, sets the logical size with `setLogicalSize`, offers events with the
    window, and `readPixels` takes `FrameRes<sdl_renderer::Device>`. Every existing case keeps its assertions.
- [ ] **Step 2:** `./spur test` — expected: build fails (`installWindow`, `Window::offer` unknown).
- [ ] **Step 3:** Implement the host changes, delete `surface.hpp`/`surface.cpp`, migrate `inspector_imgui`.
- [ ] **Step 4:** `./spur test` — expected: every `native_host`, `inspector_imgui` and `app` test passes.
- [ ] **Step 5:** Docs: `native-host.md` (the `Window` section replaces `Surface`: event filters, logical size, `installWindow`,
  no renderer), `inspector-imgui.md` (declares `sdl_renderer`; draws only on it in 6b-0), `glossary.md` (rows "host window",
  "GPU device", "host device"; `Surface` removed), `save-and-restore.md` (`engine.frameResource<oly::native_host::Window>()`),
  `rebind-a-key.md`, `CHANGELOG.md` `### Breaking` (Surface and `Window::renderer` removed, a game declares `sdl_renderer`
  and draws through `FrameRes<sdl_renderer::Device>`, logical size through `window.setLogicalSize`) and `### Migration`.
  Format; commit `feat(native_host): provide only the window; the GPU device is a frame service`.

---

### Task 6: The template, the Enxame and the tutorials

**Files:**
- Modify: `templates/game/native/cmake/game.cmake` (`PLUGINS sdl_renderer`), `templates/game/native/desktop/main.cpp`
- Modify: `games/enxame/cmake/game.cmake` (native `PLUGINS ... sdl_renderer inspector_imgui`),
  `games/enxame/desktop/window_game.cpp`
- Modify: `docs/reference/game-template.md`, `docs/tutorials/1-create-the-game.md`, `2-add-enemies.md`,
  `4-spawn-on-a-timer.md`, `5-damage-and-health.md`, `6-menu-and-game-over.md`, `7-test-the-game.md`

**Interfaces:**
- Consumes: `sdl_renderer::Device::renderer()` (Task 4), `Window::setLogicalSize` (Task 5).

Decisions:

- Template `draw` takes `oly::app::FrameRes<oly::sdl_renderer::Device> device` and includes `oly/sdl_renderer/device.hpp`
  instead of `surface.hpp`; drawing calls are unchanged.
- Enxame: `drawMap` and `drawEntities` take `FrameRes<oly::sdl_renderer::Device>`; they are already ordered
  (`.after<&drawMap>()`), which the mutable parameter needs. `onStart` calls
  `window.setLogicalSize({LogicalWidth, LogicalHeight})` instead of `SDL_SetRenderLogicalPresentation`.
- Tutorials: every snippet that reads `window.renderer()` or a `Surface` draws through `FrameRes<oly::sdl_renderer::Device>`
  and declares the plugin, matching the template.

- [ ] **Step 1:** Make the changes.
- [ ] **Step 2:** `./spur consumer-native` — expected: the game made from the template builds and `<game>.headless` passes.
- [ ] **Step 3:** `./spur native-games-test` — expected: every Enxame test passes, the hash tests of S1–S8 unchanged.
- [ ] **Step 4:** Format; commit `feat(games): the template and the Enxame draw through sdl_renderer`.

---

### Task 7: The architecture docs

**Files:**
- Create: `docs/explanation/architecture/host-devices.md`; Modify: `docs/explanation/architecture/README.md` (index and the
  diagram line naming `Surface`)
- Modify: `docs/explanation/architecture/decisions.md`, `docs/explanation/architecture/plugins.md`,
  `docs/explanation/architecture/input.md`, `docs/explanation/environments-and-hosts.md`, `docs/reference/limits.md`

Content:

- `host-devices.md`: the four roles (`HostWindow`, `GpuDevice`, reserved `AudioDevice` and `InputDevice`), who provides each
  (the host the window, a plugin the GPU device), the frame bracket, why audio and input devices are reserved (spec §2), and
  the open questions of spec §8 (several input devices and axes, web, audio cost).
- `decisions.md`: a row "the host provides the window only; devices are frame services" with approaches B and C rejected (spec §5).
- `plugins.md`: the `Surface` lines become frame services; `input.md`: pointer mapping through `letterbox` and the pixel
  density; `environments-and-hosts.md`: the native host opens the window, a plugin the device.
- `limits.md`: the web host provides no `HostWindow` and no `GpuDevice`; the TS client draws on the canvas as before.

- [ ] **Step 1:** Write the pages. `git grep -n "Surface\|renderer()" -- docs ':!docs/superpowers' CHANGELOG.md` lists only
  historical `CHANGELOG.md` lines of past versions and the "Surface" column of `docs-style.md`.
- [ ] **Step 2:** Commit `docs(architecture): host devices`.

---

### Task 8: Phase gate

- [ ] **Step 1:** `./spur format-check` — expected: clean.
- [ ] **Step 2:** `./spur test` — expected: every test passes, `essentials3d` included (gates 2–5).
- [ ] **Step 3:** `./spur native-games-test` and `./spur consumer-test` — expected: pass (gate 6, S1–S8 unchanged).
- [ ] **Step 4: Manual, by the user (gate 1).** Run the template's desktop game and the Enxame with `inspector_imgui` on, at a
  window size other than the logical one: they draw as before, letterboxed, the panel answers, and a click hits the same
  logical cell as before the phase. Note the first frame of the inspector (spec §8, second risk).
