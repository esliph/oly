# Oly — phase 6b-0: host devices — design

Date: 2026-12-14. Written on `feature/engine-AAA` at `2786893`, after phase 6a closed. A step of roadmap phase 6
(`2026-11-24-aaa-roadmap-design.md`, called *the roadmap* below), before 6b's `render2d`. It owns no row of the
roadmap's acceptance matrix; it removes what would make row 15's second half change the host.

Marking as in the roadmap: **[user decision]**, **[author decision]**, **[fact]**, **[inference]**, **[hypothesis]**.

## 1. Intent

The **host** is the part of Oly that talks to the operating system: `native_host` over SDL3 on the desktop, the JS host
in the browser. A **host device** is a hardware resource the operating system hands to the program and the game uses
to show, play or receive the player: the window, the GPU, audio, input devices.

Today the native host picks the GPU device for every plugin. `runGame` opens the window with an `SDL_Renderer`
(`SDL_CreateWindowAndRenderer`, `engine/environments/native/host/src/window.cpp`) and inserts
`Surface(window, renderer)` as a frame resource before `setUpGame` (`engine/environments/native/host/src/game.cpp`)
**[fact]**. The host's loop clears and presents around `Engine::frame` (`run.cpp`, `SDL_RenderClear`,
`SDL_RenderPresent`) **[fact]**. 6b's `render2d` draws through SDL3's GPU API, which cannot share the window with an
`SDL_Renderer` the host already created **[fact]**; 6a's spec already planned "the native host's window and `Surface`
on the GPU device" for 6b (`2026-12-09-phase6a-extraction-pipeline-design.md`, §2) **[fact]**.

Phase 6b-0 decides how that change happens, once: **the host provides only the window and the event loop; the GPU
device is a role a plugin fills, and the game chooses the provider** **[user decision]**. `render2d`, and later a
software render for tests, enter as plugins with no change to the host.

## 2. Scope

**[user decision]** Only the window and the GPU become code in this phase. Audio (`AudioDevice`) and input devices
(`InputDevice`: gamepad, touch) are reserved roles: `docs/explanation/architecture/` describes them, no code declares
them. No row of the acceptance matrix needs audio or a gamepad, and the roadmap's anti-goal forbids work no row asks for.

## 3. Goals, non-goals, anti-goals

Goals:

- Frame services: a role whose providers live on the frame side, chosen by the game like a service, created only when
  chosen.
- `Engine::frame` opens and presents the frame through the chosen `GpuDevice`, around every frame phase.
- The host provides `HostWindow` and creates no GPU device.
- `"sdl_renderer"`, the GPU device of today, becomes the plugin `plugins/sdl_renderer/`; the template, the Enxame and
  `inspector_imgui` draw exactly as before through it.

Non-goals:

- `render2d`, `SDL_GPUDevice`, `inspector_imgui` on a GPU backend: 6b.
- Audio and input-device code (§2).
- The web host: it keeps drawing on its canvas from TypeScript and provides no `HostWindow` in this phase (rule 2 of
  the roadmap). `limits.md` says so.
- Any change to the C API or the TS client.

Anti-goals (the phase fails even if it works):

- The host names a GPU backend, or links one beyond what opening a window needs.
- A plugin depends on another plugin's phase to draw before the present.
- The provider a game did not choose creates a device.
- A frame service reaches the `World`, or a simulation system reaches a frame service.

## 4. Constraints

- **[fact]** Services resolve in `Engine::frame`'s first call, when registration closes, before the systems' parameters
  resolve (`engine/runtime/app/src/engine.cpp`, `services_.resolveAll(world_)`); a resolved service is a `World`
  resource read as `Res<const Service<Role>>` (`engine/runtime/app/include/oly/app/service.hpp`).
- **[fact]** A system of a frame phase takes only snapshots, frame resources, `StepInfo` and `LateActions`; a missing
  frame resource is a registration error naming the system and the type (`system_parameters.hpp`,
  `SystemParameter<FrameRes<T>>::resolve`).
- **[fact]** SDL3 wants window events and `SDL_Renderer` calls on the main thread. 6a keeps the frame phases on the frame
  thread, the caller of `frame` (6a spec §4, §6.2).
- **[fact]** The host's pointer translation converts window coordinates to the logical area with the renderer
  (`SDL_ConvertEventToRenderCoordinates`, `SDL_GetRenderLogicalPresentation`, `input_translation.cpp`); the Enxame sets
  its logical size on the renderer in `onStart` (`games/enxame/desktop/window_game.cpp`).
- **[fact]** `inspector_imgui` builds its frontend at `install` from the `Surface`, initializes ImGui on its renderer,
  registers an event filter and draws in `Overlay`, a frame phase after `Render` (`plugins/inspector_imgui/native/src/plugin.cpp`,
  `frontend.cpp`).
- The glossary rule: `Surface` is removed, not aliased; `glossary.md` loses its row and gains the new names.
- A public API change updates `docs/` and `CHANGELOG.md` `## Unreleased` in the same change.

## 5. Approaches

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | Frame services: a plugin provides a `GpuDevice` factory, the game chooses; `Engine::frame` calls `beginFrame` and `present` of the chosen device around every frame phase; the host provides `HostWindow` | one new kind of service in the core; one owner of the present; a second render enters with no host change and no plugin depending on another | **chosen [user decision]** |
| B | No service: the render plugin inserts its device as a frame resource, claims the window and registers a `Present` phase | less core; `inspector_imgui` would run `.before<render2d::Present>`, one plugin depending on another's phase; two renders installed is only an error, never a choice | rejected |
| C | The host creates the device from a config field (`WindowConfig::device`) | simplest; the host knows every backend, which is what this phase removes | rejected |

The proposal behind this phase had the render system call `present()` (`drawSprites`). Rejected: `inspector_imgui`
draws in `Overlay` after `Render`, so its draw would land after the present **[fact]**. The engine owns the bracket.

## 6. The design

### 6.1 Frame services

A frame service is a role whose chosen provider lives on the frame side. The `World` never sees it.

```cpp
namespace oly::app {
  template <class Role>
  struct FrameService {
    Role* implementation;
    std::string_view provider;
  };

  template <class Provider>
  using FrameServiceFactory = std::function<std::unique_ptr<Provider>(Engine& engine)>;
}
```

`Engine` gains:

```cpp
template <class Role, class Provider>
void provideFrameService(std::string_view provider, FrameServiceFactory<Provider> factory);

template <class Role>
void chooseFrameService(std::string_view provider);

// Resolves the role on the first call; nullptr when it has no provider or the chosen factory returned null.
template <class Role>
Role* frameService();
```

Rules:

- Same choice rules as `provideService`/`chooseService` **[author decision]**: a provider name once per role, a choice
  before the role resolves, one provider resolves with no choice, several with no choice is an `OLY_ASSERT` naming the
  role and the providers, a choice no one provided likewise. The choice never depends on install order.
- **Only the chosen factory runs** **[user decision]**. The others are dropped unrun, so an unchosen render never opens
  a device on the window.
- A factory may call `engine.frameService<OtherRole>()`; that resolves the other role on demand, the way
  `service<Role>()` does. A cycle between factories is an `OLY_ASSERT` naming both roles **[author decision]**.
- A factory may return null (no window to draw on, a headless run): the role then resolves to no provider.
- The resolved provider is inserted twice on the frame side **[author decision]**: as `FrameService<Role>`, for code
  that only needs the role, and under its own type `Provider`, for the systems of the plugin that provided it. A render
  system draws through its concrete type (`FrameRes<sdl_renderer::Device>`), never by casting the role: a generic
  `GpuDevice` has no drawing calls.
- Frame roles resolve with the services, when registration closes, before the systems' parameters resolve. A system that
  takes `FrameRes<Provider>` of an unchosen provider gets the existing "needs frame resource …, which is not inserted"
  error. So a game installs one render plugin; the choice serves a plugin that offers several backends and the fake
  device of the tests **[author decision]**.
- Teardown order **[author decision]**: the `Engine` destroys the plugins first, then the frame services in reverse
  resolution order (a `GpuDevice` before the `HostWindow` its factory read). So the inspector's frontend goes before the
  `SDL_Renderer`, and the renderer before the window. A test checks the order with fakes that record their destruction.
- `FrameService<Role>` is a new type, not `Service<Role>` on another store **[author decision]**: one type, one store,
  so a reader of `FrameRes<Service<…>>` cannot mistake which side it is on.

The roles' contracts live in `oly/app/host_devices.hpp` **[author decision]**:

```cpp
namespace oly::app {
  struct Extent {
    uint32_t width;
    uint32_t height;
  };

  // In window pixels: where the logical area lands, letterboxed.
  struct Viewport {
    float x;
    float y;
    float width;
    float height;
  };

  // Integer scale is not required: the logical area keeps its aspect ratio and is centered.
  Viewport letterbox(Extent pixels, Extent logical) noexcept;

  class HostWindow {
   public:
    virtual ~HostWindow() = default;

    virtual void* nativeHandle() const noexcept = 0;
    virtual Extent pixelSize() const noexcept = 0;
    virtual Extent logicalSize() const noexcept = 0;
    virtual void setLogicalSize(Extent size) = 0;
  };

  class GpuDevice {
   public:
    virtual ~GpuDevice() = default;

    // False when there is nothing to draw on (the window is minimized); the frame phases are then skipped.
    virtual bool beginFrame() = 0;
    virtual void present() = 0;
  };
}
```

`HostWindow` holds nothing SDL-specific: `app` is core and serves `web` too. What only SDL has (the `SDL_Window*`, the
event filters) stays on the native provider's own type (§6.3).

### 6.2 The frame bracket

`Engine::frame` brackets the frame phases with the chosen `GpuDevice` **[user decision]**. In 6a's frame (6a spec §6.3),
step 5 becomes:

1. If a `GpuDevice` resolved, call `beginFrame()`. If it returns `false`, skip every frame phase of this frame.
2. Run the frame phases (`Render`, `Overlay` and any other `Frame` phase), in their order.
3. If a `GpuDevice` resolved and `beginFrame` returned `true`, call `present()`.

The same holds without the pipeline. Skipping the frame phases skips neither the fixed steps nor the extraction
**[author decision]**: `beginFrame` answers "can the device draw now", not "is the game paused".

`Engine::setHidden` stays as it is **[author decision]**. Today the host calls it when the window is minimized, hidden
or occluded (`input_translation.cpp`), `frame` then returns before the steps and the extraction, and the host loop paces
itself on `hidden()` (`run.cpp`) **[fact]**. That is the pause on minimize, a game-facing behavior this phase does not
change. So a minimized window still pauses through `setHidden`; `beginFrame` returning `false` covers what remains (a
device that cannot get a frame while the window is visible, such as a swapchain being recreated). All three calls
run on the frame thread. With no `GpuDevice` (headless, web, a test with no render) the frame phases run unbracketed,
as today.

An exception from `beginFrame` or `present` leaves `frame` like an exception from a system does today.

### 6.3 The native host

- `native_host::Window` opens only the window (`SDL_CreateWindow`), implements `HostWindow`, and keeps the event filters
  `Surface` has today (`addEventFilter`, `removeEventFilter`, `offer`, same contract) **[author decision]**. Its
  `window()` returns the `SDL_Window*`.
- `runGame` provides it before `setUpGame`, as the only provider of `HostWindow`, under the name `"sdl"`. Since the host
  owns the window's lifetime, its factory returns a non-owning wrapper; the builder picks the form (a provider that
  borrows, or `Window` itself moved into the engine).
- `runGame` also inserts `native_host::Window` as a plain frame resource before `setUpGame`, the way it inserts
  `Surface` today **[author decision]**. The window exists before any plugin installs, so a native plugin can ask
  `tryFrameResource<native_host::Window>()` at `install` to learn whether it runs with a window, without resolving a
  role early. A headless run inserts nothing.
- The loop loses `SDL_SetRenderDrawColor`, `SDL_RenderClear` and `SDL_RenderPresent`. It still pumps events, offers
  them to the filters, translates keyboard and mouse, and calls `frame`.
- `Surface` and its header are removed; `Window::renderer()` is removed.
- `Game::onStart(Engine&, Window&)` keeps its signature. A game that set the logical size on the renderer calls
  `window.setLogicalSize(...)` instead. The window's starting logical size is `WindowConfig`'s width and height, as
  today's `SDL_SetRenderLogicalPresentation` in `window.cpp` gives **[fact]**.
- Pointer translation uses `letterbox(pixelSize(), logicalSize())` and the window's pixel density instead of the
  renderer: same rule as today, a press outside the logical area is dropped (`insideLogicalArea`).

### 6.4 `plugins/sdl_renderer/`

A plugin of its own, with no game name and no path relative to the repository root (`plugins.md`).

- `install` provides `GpuDevice` under `"sdl_renderer"`. Its factory reads `engine.frameService<HostWindow>()`; with no
  window it returns null. Otherwise it creates the `SDL_Renderer` on the window, with vsync on, as `window.cpp` does today.
- Its type `sdl_renderer::Device` implements `GpuDevice` and exposes `renderer()`. `beginFrame` applies the window's
  logical size (`SDL_SetRenderLogicalPresentation`, letterbox), clears to black and returns `false` when the window is
  minimized; `present` calls `SDL_RenderPresent`.
- Draw systems take `FrameRes<sdl_renderer::Device>` (mutable: drawing changes the renderer's state).

### 6.5 Consumers

- **Template** (`templates/game/`): the desktop game declares `sdl_renderer` in `oly_add_game(... PLUGINS ...)`, and
  `draw` takes `FrameRes<sdl_renderer::Device>`.
- **Enxame**: same change in `games/enxame/desktop/window_game.cpp`; `onStart` calls `window.setLogicalSize`.
- **`inspector_imgui`**: declares `sdl_renderer`. At `install` it checks `tryFrameResource<native_host::Window>()`
  (§6.3): with no window (headless, as the Enxame runs its scenarios) it registers nothing, as with no `Surface` today.
  With a window it registers its phases and systems as today, but it can no longer reach the renderer at `install`: the
  device is created when registration closes. It builds its frontend (ImGui init on the renderer, the event filter on
  the window) on the first run of its first system, `buildPanel` in the `Panel` extraction phase **[author decision]**.
  `Panel` runs `ImGui::NewFrame` and `ImGui::Render`, which record draw data and touch no device, so it may run outside
  the bracket; only `Overlay` draws.
- In 6b-0 `inspector_imgui` draws only on `"sdl_renderer"` **[author decision]**: its systems take
  `FrameRes<sdl_renderer::Device>`, so a game that chooses another `GpuDevice` and installs the inspector fails
  registration with the existing "frame resource … not inserted" error. The inspector's backend on another device is
  6b's question. The fake device of gate 2 lives in `engine/runtime/app/tests/`, with no inspector.

### 6.6 What else changes and what does not

- `web`, the C API and the TS client: unchanged. `limits.md` gains a row: the web host provides no `HostWindow` and no
  `GpuDevice`; the TS client draws on the canvas as before.
- Headless runs and the scenarios S1–S8: no `HostWindow`, no `GpuDevice`, no bracket; they measure what they measured.
- `World`, determinism, the replay: untouched. A frame service lives on the frame side; a simulation system that names
  one fails registration like any frame parameter in a step (§4).
- Docs: `native-host.md`, `environments-and-hosts.md`, `architecture/plugins.md`, `architecture/input.md` (pointer
  mapping), `game-template.md`, `plugins/inspector-imgui.md`, a new `plugins/sdl-renderer.md`, `glossary.md` (rows for
  frame service, host window, GPU device, host device; `Surface` out), `errors.md` (the new asserts), `decisions.md`
  (a row: the host provides the window only, devices are frame services), `CHANGELOG.md` `## Unreleased`.
- `docs/explanation/architecture/` gains a page on host devices: the four roles, who provides each, and why audio and
  input devices are reserved (§2), with the open questions of §8.

## 7. Gate and verification

The phase closes when, run locally:

1. The template's desktop game and the Enxame draw as before through `"sdl_renderer"`, with `inspector_imgui` on, and
   the pointer hits the same logical cells at a window size other than the logical one (letterboxed).
2. A test in `engine/runtime/app/tests/` provides a fake `GpuDevice` and checks: `beginFrame` before the first frame
   phase, `present` after the last one, `Overlay` included; `beginFrame` returning `false` skips the frame phases but
   not the steps or the extraction; the unchosen provider's factory never runs.
3. Two providers and no choice stop with the `OLY_ASSERT` naming the role and both providers (`contract_death`); a
   choice no one provided likewise.
4. `letterbox` has unit tests: equal aspect, wider window, taller window, a zero-sized (minimized) window.
5. The native host's existing tests pass with `Surface` replaced by `Window`; `./spur` runs the engine's test tasks
   and `essentials3d` stays green (roadmap rule 1).
6. The headless scenarios S1–S8 run unchanged; no performance gate (this phase touches no hot path) **[author decision]**.

## 8. Risks and open questions

| Risk or question | Effect | Owner |
|---|---|---|
| `letterbox` rounds differently from SDL's own logical presentation | the pointer misses by a pixel at the edge of the logical area | this phase: gate 1 and the unit tests of gate 4 |
| ImGui initialized on the first frame instead of at `install` | a first-frame hitch, or the inspector's first panel one frame late | this phase **[hypothesis]**: checked in gate 1 |
| Several devices of one kind and analog axes | `InputQueue` has buttons and a pointer; a gamepad needs axes and a device id; mouse and gamepad buttons share HID page 0x09 **[inference]** | the input-device brainstorm, when a row needs it |
| Web | a WebGPU render in TS does not pass through the C API; plugins' TS parts have no build | 6b or later |
| Audio cost | one `submit` per sound played may cost; blocks, not single samples **[hypothesis]** | the audio brainstorm, when a row needs it |

## 9. Left to the builder

- The exact names, the file split inside `app`, and whether `FrameServiceFactory` is a `std::function` or a lighter
  callable.
- How `native_host::Window` is owned once it is a provider (§6.3).
- How `inspector_imgui` detects its first run (§6.5).
- The test cases beyond those of §7, through the `add-test-case` skill.
