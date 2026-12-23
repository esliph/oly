# Native host

[Reference](../README.md#reference) · Why: [Environments and hosts](../explanation/environments-and-hosts.md)

The native host opens a window with SDL3, forwards its input to the `Engine` and calls `Engine::frame` until the window closes. It provides only the window: the GPU device is a [frame service](cpp/engine-and-systems.md#frame-services) that a plugin provides, such as [`sdl_renderer`](plugins/sdl-renderer.md). A game uses it with `ENVIRONMENT native` and `DEPENDS ... native_host` in `oly_add_game` ([CMake](cmake.md#oly_add_game)), which needs `OLY_BUILD_NATIVE_HOST=ON`. The namespace is `oly::native_host`.

| Header | Declares |
|---|---|
| `oly/native_host/game.hpp` | `Game`, `runGame` |
| `oly/native_host/window.hpp` | `WindowConfig`, `Window`, `installWindow`, `EventFilter`, `EventFilterId` |
| `oly/native_host/run.hpp` | `RunOptions`, `run` |
| `oly/native_host/keys.hpp` | `keyButtonOf` |

## The game

### `Game`

```cpp
class Game {
 public:
  explicit Game(WindowConfig window, oly::app::EngineConfig engine = {.threadCount = 0});
  virtual ~Game() = default;

  const WindowConfig& windowConfig() const noexcept;
  const oly::app::EngineConfig& engineConfig() const noexcept;

  virtual void configurePlugins(oly::app::PluginConfigs& configs);
  virtual void onStart(oly::app::Engine& engine, Window& window) = 0;
  virtual void onEnd(oly::app::Engine& engine);
};
```

The base class of a desktop game: it holds the window configuration, the engine configuration and the game's own state. A `Game` cannot be copied. The default engine configuration has `threadCount = 0`, every core of the machine ([Engine, loop and systems in C++](cpp/engine-and-systems.md)).

`runGame` calls `configurePlugins` once, after the `Window` is installed and before `setUpGame`, with an empty [`PluginConfigs`](cpp/plugins.md#pluginconfigs): the game sets the `Config` of the plugins it turns on. The default sets none, so every plugin gets its defaults, and a game that does not override it compiles unchanged. A config set for a plugin the game does not turn on stops `setUpGame` with `OLY_ASSERT`. A game reads the player's options file in its constructor or in `configurePlugins`.

`runGame` calls `onStart` once, with the window open, on an `Engine` that `setUpGame` has set up, before the first frame.

`runGame` calls `onEnd` once when the loop returns, with the `Engine` and the window alive: the place to close what can fail, such as a file the game writes ([Record a game](../how-to/gameplay/record-a-game.md)). The default does nothing. It is not called when an exception escaped from `onStart` or a frame, and what it throws leaves `runGame`. A program that calls `run` itself does its own work after it.

```cpp
class MyGame : public oly::native_host::Game {
 public:
  MyGame()
    : Game({"<game>", 640, 360}) {}

  void configurePlugins(oly::app::PluginConfigs& configs) override {
    configs.set<oly::profiler::Plugin>({.frames = 1200});
  }

  void onStart(oly::app::Engine& engine, oly::native_host::Window& window) override {
    engine.addSnapshot<PlayerSnapshot>();
    engine.addSystem<&extractPlayers>(oly::app::Extract{}, "extractPlayers");
    engine.addSystem<&draw>(oly::app::Render{}, "draw");
  }
};
```

`draw` takes `FrameRes<oly::sdl_renderer::Device>`, which holds the `SDL_Renderer*`, and the snapshots it draws. The game declares `sdl_renderer` in `PLUGINS` ([The game template](game-template.md#native)).

### `runGame`

```cpp
template <class G>
int runGame(int argumentCount, char** arguments);

int runGame(Game& game, RunOptions options = {});
```

`runGame<G>(argumentCount, arguments)` is the body of `main`. `G` derives from `Game` and has a default constructor; otherwise it does not compile. It:

1. Reads the command line. The only option is `--frames <n>`, with `n` a whole number above 0; when it appears twice, the last one counts.
2. Constructs `G`.
3. With `--frames`, runs with `maxFrames = n` and `frameSeconds = 1 / fixedHz` of the game's `EngineConfig`.
4. Calls `runGame(game, options)` and returns its result.
5. Destroys `G`, then calls `SDL_Quit`, also when an exception escaped.

| Exit code | When | stderr |
|---|---|---|
| `0` | `run` returned | nothing |
| `64` | an unknown argument, a `--frames` with no value, or a value that is not a whole number above 0; `G` is not constructed | `usage: <program> [--frames <n>]` |
| `1` | a `std::exception` escaped, from the constructor of `G` or later | `<title>: <message>`, where `<title>` is the window title, or the program name when the constructor threw |

In a distribution (`oly::app::buildInfo().distribution`), a `std::exception` that escapes also opens an SDL message box, with the window title (or the program name) as its title and the message as its text, since a game without a console has nowhere else to show it. A run with `--frames` opens none: it is for automated runs that nobody can click.

A thrown value that is not a `std::exception` ends the process.

`runGame(Game&, RunOptions)` catches nothing. In order, it creates the `World`, creates the `Engine` with `game.engineConfig()`, opens a `Window` with `game.windowConfig()` and installs it with [`installWindow`](#installwindow), calls `game.configurePlugins(configs)` on an empty `PluginConfigs`, calls `oly::app::setUpGame(engine, configs)`, calls `game.onStart(engine, window)`, calls `run(engine, window, options)`, calls `game.onEnd(engine)` and returns what `run` returned. When it returns or throws, the `Engine` is destroyed first, with the `Window` it owns, then the `World`. `runGame<G>` destroys the `Game` after them. This overload does not call `SDL_Quit`: a program that uses it calls `SDL_Quit` itself before it ends.

### A distribution

A build configured with `OLY_DISTRIBUTION` ([CMake](cmake.md#oly_distribution)) tells the host so through `oly::app::buildInfo()`, and both `runGame` overloads then change the `EngineConfig` they build the `Engine` with, a copy of `game.engineConfig()`:

- A relative `assetRoot` is under the folder of the executable (`SDL_GetBasePath`), not under the working folder, so the game finds its assets when started from any folder. An absolute `assetRoot` is kept, and so is a relative one when SDL cannot tell the folder.
- `assetPollMilliseconds` is 0: the files of a player do not change while the game runs.

`assetRoot` is UTF-8 on every platform, so a game in `C:\Usuários\João\Meu jogo` loads its assets. In a build that is not a distribution nothing changes. On Windows a distribution has no console: its target is a `WIN32_EXECUTABLE`.

### The crash log

```cpp
#include "oly/native_host/crash_handler.hpp"

void installCrashHandler();
```

Installs the handler that writes a log when the process dies of a fatal signal on Linux (`SIGSEGV`, `SIGBUS`, `SIGFPE`, `SIGILL`, `SIGABRT`), or of an unhandled exception or `abort` on Windows. `std::terminate` arrives through `abort`. It catches the crash of any thread. Afterwards the process ends as it would have without the handler, so the system's own report still happens. A second call does nothing. `runGame` calls it first thing in a [distribution](#a-distribution); a game that drives the loop itself calls it by hand, in any build.

The log is `crash-<date and time>.log` (UTC, `crash-20261217-140534.log`) beside the executable, or in the user's data folder (`SDL_GetPrefPath("oly", <game>)`) when a file cannot be created in the executable's folder. The call chooses the folder, since a crashed process cannot safely ask for one. A log with that name already there, from a crash in the same second, is never overwritten: the new one ends in `-2.log`, `-3.log`. Two threads that crash at once write one log.

```
oly crash log 1
game: meu_jogo
version: 1.0.0
engine: 0.2.0 829e67d...
platform: windows-x64
module: meu_jogo.exe
build id: 274625d2b8df7d24cea2221b0290de34
date: 2026-12-17T14:05:34Z
error: exception 0xc0000005 at 0x0
thread: 1234
frame 0: meu_jogo.exe+0x1690
frame 1: KERNEL32.dll+0x14819
```

| Line | Holds |
|---|---|
| `game`, `version` | the CMake target and `OLY_GAME_VERSION` ([`BuildInfo`](cpp/engine-and-systems.md#buildinfo)) |
| `engine` | the engine's version and commit |
| `platform` | `linux-x64` or `windows-x64` |
| `module` | the executable's file name |
| `build id` | what the symbols of this build are named after: the GNU build id on Linux, the GUID of the `RSDS` debug entry on Windows, printed as `objdump -p` prints it. `none` when the executable has none |
| `error` | `signal <number> at <address>` on Linux; `exception <code> at <address>` or `abort` on Windows |
| `thread` | the thread id of the thread that crashed |
| `frame <n>` | `<module>+<offset>`, from the crash site (`frame 0`) outwards, at most 64. The offset is from the module's load base, which is what `addr2line` takes on Linux; `unknown+<address>` for code in no module the handler knew at install. Frames above 0 hold return addresses |

The log holds no user name, environment variable, command line or full path. The handler allocates nothing and takes no lock itself; the stack walk is the system's. A crash inside the handler ends the process.

## The window

### `WindowConfig`

```cpp
struct WindowConfig {
  std::string title;
  int width;
  int height;
};
```

`width` and `height` are the logical size: the coordinates the game draws in and the pointer reports. The host scales the logical size to the window and letterboxes it when the aspect ratios differ.

### `Window`

```cpp
class Window final : public oly::app::HostWindow {
 public:
  explicit Window(const WindowConfig& config);
  Window(Window&& other) noexcept;
  ~Window() override;

  SDL_Window* window() const noexcept;
  void* nativeHandle() const noexcept override;
  oly::app::Extent pixelSize() const noexcept override;
  oly::app::Extent logicalSize() const noexcept override;
  void setLogicalSize(oly::app::Extent size) override;

  EventFilterId addEventFilter(EventFilter filter, void* userData);
  void removeEventFilter(EventFilterId filter);
  bool offer(const SDL_Event& event);
};
```

Opens a resizable window and nothing else: no renderer, no vsync. The constructor throws `std::runtime_error` when SDL cannot start its video subsystem (`SDL_InitSubSystem(video): <SDL error>`) or create the window (`SDL window: <SDL error>`). A `Window` cannot be copied; it can be moved, and a moved-from `Window` closes nothing.

- `logicalSize()` starts as the `WindowConfig`'s `width` and `height`. A game changes it with `setLogicalSize`, in `onStart` or between frames; the GPU device applies it from the next frame, and the pointer translation uses it at once.
- `pixelSize()` is the size of the window in pixels. At a pixel density above 1 it differs from the size in points that SDL gives mouse events.

The engine does not draw. A `Render` system draws on the GPU device a plugin provides, such as [`sdl_renderer::Device`](plugins/sdl-renderer.md).

### `installWindow`

```cpp
Window& installWindow(oly::app::Engine& engine, Window window);
```

Moves the window into the `Engine` as a [frame resource](cpp/engine-and-systems.md#engineinsertframeresource), never a `World` resource, and provides it as the `HostWindow` role under the name `"sdl"`. `runGame` calls it before `setUpGame`, so a plugin finds the window at install with `engine.tryFrameResource<Window>()`; a headless run has none and gets `nullptr`. A test that drives its own `Engine` calls it the same way. The frame service only borrows the `Window`: the `Engine` owns it and destroys it after the plugins and the frame services.

## The loop

### `RunOptions`

```cpp
struct RunOptions {
  uint64_t maxFrames = 0;
  double frameSeconds = 0.0;
};
```

| Field | Meaning |
|---|---|
| `maxFrames` | stops after this many frames; `0` runs until the window closes |
| `frameSeconds` | above 0: frame `k` passes `k * frameSeconds` to `Engine::frame` instead of the clock |

### `run`

```cpp
int run(oly::app::Engine& engine, Window& window, RunOptions options = {});
```

Drives the engine until the window closes or `maxFrames` frames ran, and returns `0`. Each iteration:

1. Offers each pending SDL event to the [event filters](#event-filters) of the `Window`, and translates the events they do not withhold ([Window events](#window-events)).
2. Calls `engine.frame(now)`. The chosen `GpuDevice` clears and presents around the frame phases ([The order of a frame](contract/loop.md#the-order-of-a-frame)).

While the window is hidden, `run` waits up to 100 ms for an event before each frame. With `frameSeconds` set and `SDL_VIDEO_DRIVER=dummy`, a game runs with no display ([Test a desktop game](../how-to/test-a-desktop-game.md)). What one call of `Engine::frame` runs: [The loop](contract/loop.md).

```cpp
return oly::native_host::run(engine, window, {.maxFrames = 600, .frameSeconds = 1.0 / 60});
```

## Event filters

```cpp
using EventFilter = bool (*)(void* userData, const SDL_Event& event);
using EventFilterId = uint32_t;
```

A filter is a function that sees every SDL event before the action map. A plugin registers it on the `Window` with `engine.frameResource<Window>().addEventFilter`.

- `offer` calls every filter, in registration order, with the event, whatever the other filters return. It returns true when a filter returned true and the event is a key press, a mouse motion or a mouse button press; `run` then withholds the event from the action map. A key or button release, a quit, a close, a focus change and a visibility change always reach the action map.
- A filter receives mouse events in window points, as SDL gives them, not in logical coordinates.
- `Window::addEventFilter` and `Window::removeEventFilter` called from inside a filter, and `removeEventFilter` with an id that is not registered, stop on `OLY_ASSERT`.
- The destructor calls no filter. A filter is removed before its `userData` is destroyed.

## Keys

### `keyButtonOf`

```cpp
std::optional<oly::input::PhysicalButton> keyButtonOf(SDL_Scancode scancode) noexcept;
```

Returns the `oly::input::Key` button of an SDL scancode, or `std::nullopt` when `Key` does not declare it.

## Window events

What `run` does with each SDL event that the filters do not withhold:

| Window event | Effect on the `Engine` |
|---|---|
| key press | `hostInput().buttonDown` of the `Key` button; repeats and keys that `Key` does not declare are ignored |
| key release | `buttonUp` of the `Key` button |
| mouse motion | `pointerMove`, in logical coordinates: the point goes through `letterbox` of the window's pixel size and logical size, and through the pixel density |
| mouse button press | `pointerMove`, then `buttonDown` of `MouseButton::Left`, `Right` or `Middle` when the press is inside the logical area, not in the letterbox bars |
| mouse button release | `buttonUp` of the button, wherever the pointer is, when its press went down |
| focus lost | `releaseAll`; the game keeps running |
| minimized, hidden or occluded | `setHidden(true)` |
| restored, shown or exposed | `setHidden(false)` |
| quit or close request | `run` returns |

## See also

- [The game template](game-template.md#native): `desktop/main.cpp`.
- [Input in C++](cpp/input.md): the `Key` and `MouseButton` names, `buttonDown` and `releaseAll`.
- [Engine, loop and systems in C++](cpp/engine-and-systems.md): `Engine::frame` and `setHidden`.
