# Record a game

[Docs](../../README.md#how-to-guides)

Write a video of a run, pictures at chosen seconds and a log of what happened in it, with the [`recorder`](../../reference/plugins/recorder.md) plugin. It assumes a native game made from the template ([The game template](../../reference/game-template.md)). A video needs `ffmpeg` on the `PATH`.

## Turn the plugin on

In `cmake/game.cmake`, add it to the plugins:

```cmake
  PLUGINS sdl_renderer recorder)
```

## Log events

Add an event to `<game>.oly`, or take one the game already emits:

```
event Stomp { x: f32, y: f32, force: f32 }
```

The handler goes in a file of `native/`, declared in `native/systems.hpp`:

```cpp
#include "oly/app/handler.hpp"
#include "oly/recorder/event_log.hpp"
#include "systems.hpp"

OLY_HANDLER(logStomps, game::Stomp) {
  oly::recorder::EventLog& log = context.resource<oly::recorder::EventLog>();

  for (const game::Stomp& stomp : events) {
    log.add("stomp", stomp.x, stomp.y, stomp.force);
  }
}
```

In `native/systems.hpp`, with `#include <span>` and `#include "oly/app/handler.hpp"`:

```cpp
void logStomps(oly::app::HandlerContext& context, std::span<const game::Stomp> events);
```

Without `--log` on the command line, `add` does nothing.

## Read the command line and record

`runGame<G>` takes no recording, so a game that records writes its own `main`. In `desktop/main.cpp`, include:

```cpp
#include <SDL3/SDL.h>

#include <cstdio>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "oly/recorder/plugin.hpp"
```

Above `MyGame`:

```cpp
struct Recording {
  oly::recorder::Config config{};
  double seconds = 0.0; // 0 records until the window is closed
};

// Nothing when the command line asks no recording: the game then runs as the template does, --frames included.
std::optional<Recording> parseRecording(int argumentCount, char** arguments) {
  Recording recording;

  for (int index = 1; index < argumentCount; index += 2) {
    const std::string_view name = arguments[index];

    if (index + 1 == argumentCount) {
      return std::nullopt;
    }

    const char* value = arguments[index + 1];

    if (name == "--video") {
      recording.config.video = value;
    } else if (name == "--stills") {
      recording.config.stillFolder = value;
    } else if (name == "--still") {
      recording.config.stillSeconds.push_back(std::stod(value));
    } else if (name == "--log") {
      recording.config.eventLog = value;
    } else if (name == "--seconds") {
      recording.seconds = std::stod(value);
    } else {
      return std::nullopt;
    }
  }

  if (argumentCount == 1) {
    return std::nullopt;
  }

  return recording;
}
```

Change `MyGame` to take the recording, hand it to the plugin and close it at the end:

```cpp
class MyGame : public oly::native_host::Game {
 private:
  Recording recording_;

 public:
  explicit MyGame(Recording recording = {})
    : Game({"<game>", LogicalWidth, LogicalHeight}),
      recording_(std::move(recording)) {}

  void configurePlugins(oly::app::PluginConfigs& configs) override {
    configs.set<oly::recorder::Plugin>(recording_.config);
  }

  void onStart(oly::app::Engine& engine, oly::native_host::Window& window) override {
    // A run with a set duration needs nobody at the screen: it goes as fast as the machine records.
    if (recording_.seconds > 0.0) {
      engine.frameResource<oly::app::DisplaySettings>().vsync = false;
    }

    // What the template's onStart already does stays here.
    engine.on<game::Stomp>("logStomps", [](oly::app::HandlerContext& context) { logStomps(context, context.events<game::Stomp>()); });
  }

  void onEnd(oly::app::Engine& engine) override {
    engine.plugin<oly::recorder::Plugin>().finish();
  }
};
```

And `main`:

```cpp
int main(int argumentCount, char** arguments) {
  int exitCode = 1;

  try {
    const std::optional<Recording> recording = parseRecording(argumentCount, arguments);

    if (!recording) {
      return oly::native_host::runGame<MyGame>(argumentCount, arguments);
    }

    MyGame game(*recording);

    exitCode = oly::native_host::runGame(game, oly::recorder::runOptions(recording->config, recording->seconds));
  } catch (const std::exception& error) {
    std::fprintf(stderr, "<game>: %s\n", error.what());
  }

  SDL_Quit();

  return exitCode;
}
```

The `catch` matters: without it a failure ends the process before the plugin closes the video.

## Run it

```sh
./oly run --video run.mp4 --stills pictures --still 1 --still 2.5 --log events.csv --seconds 5
```

Relative paths are in the folder of the game. The folder of the video and of the log has to exist; the folder of the stills is created. You get a video of 300 images at 60 a second, `pictures/still_0001.00.png`, `pictures/still_0002.50.png` and `events.csv`. The `time` of a row of the log is a second of the video.

The video has the size of the window. An odd width or height is padded by one pixel.

### With nobody at the screen

Keep the window still: a new size during a video is an error. With no display, set `SDL_VIDEO_DRIVER=dummy` for `sdl_renderer`, or `SDL_VIDEO_DRIVER=offscreen` for `render2d`.

### While you play

Leave `--seconds` out, so vsync stays on, and close the window to end. The video always plays at the right speed. The game you are playing does not: it advances one image for each frame shown, so it is slower than real time when the machine records fewer than 60 images a second, and faster on a display above 60 Hz.

## Cut the file later

`ffmpeg` cuts a part out of a finished video. This takes 5 seconds from second 12:

```sh
ffmpeg -ss 12 -i run.mp4 -t 5 clip.mp4
```

Do not put `-t` in `encoderArguments`: an encoder that stops reading before the recording ends is an error.

## See also

- [recorder](../../reference/plugins/recorder.md): every field of `Config`, the clock and the errors.
- [Limits](../../reference/limits.md): no sound, and `ffmpeg` is not shipped.
