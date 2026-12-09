# Native host

[Reference](../README.md#reference) · Why: [Environments and hosts](../explanation/environments-and-hosts.md)

The native host opens a window with SDL3, forwards its input to the `Engine` and calls `Engine::frame` until the window closes. A game uses it with `ENVIRONMENT native` and `DEPENDS ... native_host` in `oly_add_game` ([CMake](cmake.md#oly_add_game)), which needs `OLY_BUILD_NATIVE_HOST=ON`. The namespace is `oly::native_host`.

| Header | Declares |
|---|---|
| `oly/native_host/game.hpp` | `Game`, `runGame` |
| `oly/native_host/window.hpp` | `WindowConfig`, `Window` |
| `oly/native_host/run.hpp` | `RunOptions`, `run` |
| `oly/native_host/surface.hpp` | `Surface`, `EventFilter`, `EventFilterId` |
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

  virtual void onStart(oly::app::Engine& engine, Window& window) = 0;
};
```

The base class of a desktop game: it holds the window configuration, the engine configuration and the game's own state. A `Game` cannot be copied. The default engine configuration has `threadCount = 0`, every core of the machine ([Engine, loop and systems in C++](cpp/engine-and-systems.md)).

`runGame` calls `onStart` once, with the window open, on an `Engine` that `setUpGame` has set up, before the first frame.

```cpp
class MyGame : public oly::native_host::Game {
 public:
  MyGame()
    : Game({"<game>", 640, 360}) {}

  void onStart(oly::app::Engine& engine, oly::native_host::Window& window) override {
    engine.addSystem<&draw>(oly::app::Render{}, "draw");
  }
};
```

`draw` takes `FrameRes<const oly::native_host::Surface>`, which holds the `SDL_Renderer*`, and the snapshots it draws ([The game template](game-template.md#native)).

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

| Exit code | When | stderr |
|---|---|---|
| `0` | `run` returned | nothing |
| `64` | an unknown argument, a `--frames` with no value, or a value that is not a whole number above 0; `G` is not constructed | `usage: <program> [--frames <n>]` |
| `1` | a `std::exception` escaped, from the constructor of `G` or later | `<title>: <message>`, where `<title>` is the window title, or the program name when the constructor threw |

A thrown value that is not a `std::exception` ends the process.

`runGame(Game&, RunOptions)` catches nothing. In order, it opens a `Window` with `game.windowConfig()`, creates the `World`, creates the `Engine` with `game.engineConfig()`, inserts a [`Surface`](#surface) as a frame resource, calls `oly::app::setUpGame`, calls `game.onStart(engine, window)`, and returns `run(engine, window, options)`. When it returns or throws, the `Engine` is destroyed first, then the `World`, then the `Window`. `runGame<G>` destroys the `Game` after them.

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
explicit Window(const WindowConfig& config);
~Window();

SDL_Window* window() const noexcept;
SDL_Renderer* renderer() const noexcept;
```

Opens a resizable window with an SDL renderer, sets the logical size, and turns vsync on. The constructor throws `std::runtime_error` when SDL cannot start its video subsystem (`SDL_InitSubSystem(video): <SDL error>`) or create the window (`SDL window: <SDL error>`). A `Window` cannot be copied. The destructor destroys the renderer and the window.

The engine does not draw. A `Render` system draws through the `SDL_Renderer*`, which it reads from the [`Surface`](#surface) frame resource.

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

1. Offers each pending SDL event to the [`Surface`](#surface) frame resource of the `Engine`, when there is one, and translates the events it does not withhold ([Window events](#window-events)).
2. Clears the renderer to black.
3. Calls `engine.frame(now)`.
4. Presents the renderer.

While the window is hidden, `run` waits up to 100 ms for an event before each frame. With `frameSeconds` set and `SDL_VIDEO_DRIVER=dummy`, a game runs with no display ([Test a desktop game](../how-to/test-a-desktop-game.md)). What one call of `Engine::frame` runs: [The loop](contract/loop.md).

```cpp
return oly::native_host::run(engine, window, {.maxFrames = 600, .frameSeconds = 1.0 / 60});
```

## Surface

```cpp
using EventFilter = bool (*)(void* userData, const SDL_Event& event);
using EventFilterId = uint32_t;

class Surface {
 public:
  Surface(SDL_Window* window, SDL_Renderer* renderer) noexcept;

  SDL_Window* window() const noexcept;
  SDL_Renderer* renderer() const noexcept;

  EventFilterId addEventFilter(EventFilter filter, void* userData);
  void removeEventFilter(EventFilterId filter);
  bool offer(const SDL_Event& event);
};
```

A [frame resource](cpp/engine-and-systems.md#engineinsertframeresource) that `runGame` inserts before `setUpGame`, never a `World` resource. It does not own the window. A render system reads the renderer with `FrameRes<const Surface>`; a plugin reads the `Surface` with `engine.tryFrameResource<Surface>()` at install, and a headless run that has no `Surface` gets `nullptr`.

- `offer` calls every filter, in registration order, with the event, whatever the other filters return. It returns true when a filter returned true and the event is a key press, a mouse motion or a mouse button press; `run` then withholds the event from the action map. A key or button release, a quit, a close, a focus change and a visibility change always reach the action map.
- A filter receives mouse events in window pixels, not in logical coordinates.
- `addEventFilter` and `removeEventFilter` called from inside a filter, and `removeEventFilter` with an id that is not registered, stop on `OLY_ASSERT`.
- The destructor calls no filter. A filter is removed before its `userData` is destroyed.

## Keys

### `keyButtonOf`

```cpp
std::optional<oly::input::PhysicalButton> keyButtonOf(SDL_Scancode scancode) noexcept;
```

Returns the `oly::input::Key` button of an SDL scancode, or `std::nullopt` when `Key` does not declare it.

## Window events

What `run` does with each SDL event that the `Surface` does not withhold:

| Window event | Effect on the `Engine` |
|---|---|
| key press | `hostInput().buttonDown` of the `Key` button; repeats and keys that `Key` does not declare are ignored |
| key release | `buttonUp` of the `Key` button |
| mouse motion | `pointerMove`, in logical coordinates |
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
