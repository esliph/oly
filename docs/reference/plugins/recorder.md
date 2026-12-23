# recorder

[Reference](../../README.md#reference) · [Plugins](README.md)

A game records itself: a video, pictures at chosen moments and a log of its events, on a clock of images, so a recording does not depend on the speed of the machine. It works over any renderer of the engine.

## Turn it on

`PLUGINS recorder` in `oly_add_game` ([CMake](../cmake.md)), with a renderer plugin ([sdl_renderer](sdl-renderer.md) or [render2d](render2d.md)) and the native host. The game sets [`Config`](#config) in `configurePlugins` and calls [`finish`](#plugin) in [`onEnd`](../native-host.md#game). A video also needs [`ffmpeg`](https://ffmpeg.org) on the `PATH`; the engine does not ship it. With every output off, which is the default, the plugin registers no system and takes no frame from the renderer.

| | |
|---|---|
| CMake target | `oly::recorder` |
| C++ namespace and headers | `oly::recorder`, `oly/recorder/plugin.hpp`, `oly/recorder/event_log.hpp` |
| environments | `native`, with the native host |

The plugin has no schema and no C API.

## The clock

The recording counts images, and the count is its clock: image `k`, from 0, is at `k / framesPerSecond` seconds. It is not the time of the game, which stops in a pause.

- Every frame that is not hidden is worth exactly one image, from the first image on, whether or not a step ran in it. A frame that the renderer skips is still worth its image. A skip before the first image does not move the clock.
- A hidden `Engine` runs nothing, so it records nothing and its clock stops. The hidden frames still count in `RunOptions::maxFrames`: a recording minimized in the middle ends early.
- Run the game with the [`runOptions`](#runoptions) of the recording. With another `frameSeconds`, or with the clock of the machine, the video has the wrong speed.
- The plugin does not touch vsync. A person may play while it records, at the speed the machine records and the display shows, one image for each frame: it is real speed only when both do `framesPerSecond`. An automatic run turns vsync off ([`DisplaySettings`](../cpp/engine-and-systems.md#displaysettings)), also with the `dummy` video driver, which SDL paces at 60 Hz.

## Calls

### `Config`

```cpp
struct Config {
  std::filesystem::path video{};
  uint32_t framesPerSecond = 60;
  std::vector<double> stillSeconds{};
  std::filesystem::path stillFolder{};
  std::filesystem::path eventLog{};
  std::string encoder = "ffmpeg";
  std::vector<std::string> encoderArguments = defaultEncoderArguments();
};
```

Read once, when the plugin is installed. An empty `video`, `stillSeconds` or `eventLog` turns its output off.

| Field | Meaning |
|---|---|
| `video` | the file of the [video](#video). An existing file is replaced. Its folder has to exist |
| `framesPerSecond` | images in one second of the recording. Above 0, and one image may not need more fixed steps than [`maxStepsPerFrame`](../cpp/engine-and-systems.md#enginetime) (`OLY_ASSERT` at install): at 60 Hz and 5 steps, 12 is the lowest |
| `stillSeconds` | the times of the [stills](#stills), in seconds of the recording. Each is finite and at least 0, and no two give one file name (`OLY_ASSERT` at install) |
| `stillFolder` | the folder of the stills. It may not be empty when `stillSeconds` is set (`OLY_ASSERT` at install) |
| `eventLog` | the CSV file of the [`EventLog`](#eventlog) |
| `encoder` | the program that writes the video: a name found on the `PATH`, or a path |
| `encoderArguments` | the arguments of the encoder between its input and its output. They replace [`defaultEncoderArguments`](#defaultencoderarguments) |

### `defaultEncoderArguments`

```cpp
std::vector<std::string> defaultEncoderArguments();
```

H.264 in a file that a browser plays: `libx264`, preset `veryfast`, CRF 18, `yuv420p`, colors converted to BT.709 and tagged, and `faststart`. A width or a height that is odd is padded to an even one, which `yuv420p` requires. The `ffmpeg` of the machine has to have `libx264`.

### `runOptions`

```cpp
native_host::RunOptions runOptions(const Config& config, double seconds = 0.0);
```

The [`RunOptions`](../native-host.md#runoptions) of a recorded run: `frameSeconds` is `1 / framesPerSecond`, and `maxFrames` is the frames of `seconds`, at least 1, or 0 when `seconds` is 0, which runs until the window is closed. A negative or infinite `seconds` is a contract error.

### `Plugin`

```cpp
class Plugin final : public app::Plugin {
 public:
  using Config = recorder::Config;

  explicit Plugin(Config config = {});

  void install(app::Engine& engine) override;
  void finish();
};
```

`finish` removes the plugin from the renderer and closes the outputs. Call it between frames. It throws `std::runtime_error` when an output is not whole, one line for each failure. A second call does nothing, and a frame after it records nothing. The destructor of the plugin does the same when `finish` was not called, for example after an exception, and prints a failure to stderr.

The system `recorder.beginImage` runs in the extraction phase `ExtractBefore` and writes the `EventLog`: a system of that phase that takes `ecs::World&` has no order against it until it adds `.before("recorder.beginImage")` or `.after("recorder.beginImage")`.

### `EventLog`

```cpp
class EventLog {
 public:
  void add(std::string_view name, float x = 0.0f, float y = 0.0f, float value = 0.0f);
};
```

A resource of the `World` that the plugin always inserts. `add` does nothing when the log is off, so a game keeps one code path.

```cpp
void onStomp(oly::app::HandlerContext& context) {
  oly::recorder::EventLog& log = context.resource<oly::recorder::EventLog>();

  for (const game::Stomp& stomp : context.events<game::Stomp>()) {
    log.add("stomp", stomp.x, stomp.y, stomp.force);
  }
}
```

Add from handlers: two parallel systems that write the resource need an order, as with any resource. A name that is empty or holds a comma, a quote or a line break is a contract error.

## Video

The encoder starts at the first image, when the size of the window is known, and each image is written to its standard input. Its command line is, in order:

```
<encoder> -hide_banner -loglevel error -y -f rawvideo -pixel_format rgba -video_size <width>x<height>
          -framerate <framesPerSecond> -i pipe:0 <encoderArguments> file:<video>
```

- No shell reads it: each argument reaches the encoder as written, and a path with spaces, quotes or a leading `-` is one file.
- The errors of the encoder go to the errors of the game. On Windows, a game with no console drops them.
- The game waits while the encoder reads, so a slow encoder makes the recording take longer, not lose images.
- The window keeps one size: a new size stops the frame. Record an automatic run with the `dummy` or `offscreen` video driver, where no window manager resizes it.
- An encoder that stops reading before the recording ends, for example with `-t` in `encoderArguments`, is an error even when it ends with 0. Cut the file afterwards.
- The video has no sound.

## Stills

One PNG for each value of `stillSeconds`, taken from the image nearest to that time and named by the time asked: 12.5 gives `still_0012.50.png`. The picture is opaque, with three channels and the size of the window in pixels.

- The folder is created when it does not exist.
- The last image of a run is one image before its end: in a run of 90 s at 60 images a second, the last one is at 90 − 1/60 s. A still at 90 is never reached, and `finish` names it.
- A still of an image that the renderer skipped holds the image before it.

## The event log file

CSV with the header `time,name,x,y,value` and one row for each call of `add`, in the order of the calls:

```
time,name,x,y,value
0.200000,stomp,12.5,3,0.5
```

- `time` is the time of the first image that shows the event, in seconds with 6 decimals. The precision is one image. With the pipelined mode the steps of a frame show one image later.
- The decimal mark is `.` in every locale, and a line ends with `\n` on every platform.
- An entry added before the first frame has time 0. Entries that no image shows, after the last one, are not written.

## Errors

| When | What happens |
|---|---|
| a game has no renderer or no window, and an output is on | the first `frame` throws `std::runtime_error` |
| the encoder does not start or stops reading, or the window changes its size during a video | `frame` or `finish` throws `std::runtime_error` |
| the encoder ends with a code other than 0, or a video or an event log got no image | `finish` throws `std::runtime_error` |
| a still or its folder cannot be written | `frame` or `finish` throws `std::runtime_error` with the path |
| a still was never reached | `finish` throws `std::runtime_error` with its time |
| the event log cannot be created or written | `frame` or `finish` throws `std::runtime_error` with the path |
| a contract is broken | `OLY_ASSERT` |

The messages are in [Errors](../errors.md#recorder).

## See also

- [Record a game](../../how-to/gameplay/record-a-game.md): the whole `main` of a game that records.
- [Frame receiver](../cpp/engine-and-systems.md#framereceiver), [`Game::onEnd`](../native-host.md#game).
- [What recording adds to a frame](../benchmarks/recorder/README.md).
