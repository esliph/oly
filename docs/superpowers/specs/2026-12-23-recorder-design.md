# The `recorder` plugin: design

Date: 2026-12-23. Written on `develop` at `84bd961`. Stage 7 of `2026-12-22-game-mechanics-roadmap-design.md` (the
roadmap). Its only dependency, stage 2, is in `develop`; the roadmap lets a stage move earlier in that case.

Marking: **[user decision]** was approved in the conversation; **[author decision]** was my choice while writing, which the
user may review; **[fact]** was read in the code; **[inference]** is deduced from it; **[hypothesis]** needs a measurement.

## 1. Intent

A game records itself: a video, pictures at chosen moments and a log of its events, without copying the recorder of another
game. The recording shows the game to other people. It is not a button for the player **[author decision: my reading, shown
to the user and not corrected]**.

## 2. Goals, non-goals, anti-goals

Goals:

- The same calls record a game that draws with `sdl_renderer` and one that draws with `render2d`.
- The video is smooth on a slow machine: each image is worth a fixed time **[user decision]**.
- An `ffmpeg` that does not start, stops early or ends with an error reaches the game as an error.
- Any valid path works.
- A game that turns the plugin on and records nothing pays no readback, no process and no file.

Non-goals:

- Recording live play at its real speed **[user decision]**: no encoder thread, no dropped frames. A person may play while it
  records, but on a slow machine the game runs in slow motion.
- Sound: the engine has none. The event log is the input of a tool that makes the soundtrack.
- Starting and stopping while the game runs, and a range of the video **[author decision]**: `ffmpeg` cuts a file later.
- A `--record` option in `runGame<G>` **[author decision]**: the game reads its own command line, as the experiments do.
- `web`, and shipping `ffmpeg` with the engine. `ffmpeg` is on the `PATH` of whoever records.

Anti-goals: SDL or `ffmpeg` in `engine/runtime/`; the recorder naming a renderer; a game system that must run after every
other draw system.

Constraints: the rules of the roadmap, §6, and of the repository (`CLAUDE.md`).

## 3. Approaches

**How the image reaches the recorder.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | the device hands over the image: `GpuDevice` takes a receiver of finished frames | the recorder knows no renderer, the image has everything that was drawn, the last frame is not lost; changes a public interface, and `render2d` waits for the GPU on each recorded frame | **chosen [user decision]** |
| B | the recorder depends on both renderers | `app` does not change; a game with `sdl_renderer` also builds `render2d`, and two providers of `GpuDevice` with no choice stop the engine **[fact]** | rejected |
| C | the game reads the pixels and passes them | the smallest change in the engine; each game repeats the connection and orders it after every draw | rejected |

Reopen when live recording is wanted: waiting for the GPU is then too expensive, and the device must hand over images some
frames late.

## 4. The device contract, in `app`

```cpp
struct FrameImage {
  std::span<const uint8_t> pixels;
  Extent size;
  uint32_t rowBytes;
};

class FrameReceiver {
 public:
  virtual ~FrameReceiver() = default;

  virtual void receive(const FrameImage& image) = 0;
};
```

`GpuDevice` gains the pure virtual `setFrameReceiver(FrameReceiver* receiver)`; `nullptr` turns it off.

- While a receiver is set, each `present` calls it once with the finished frame, before `present` returns, on the thread that
  called `frame`. A frame that `beginFrame` skipped calls nothing.
- The image is the whole window in window pixels: letterbox bars and the `Overlay` phase included. It does not depend on the
  viewport, clip, scale or render target that a draw system left behind.
- Rows go from top to bottom. Each pixel is four bytes, red, green, blue and alpha. The alpha has no meaning. `rowBytes` may
  be larger than `width * 4`.
- `pixels` is valid only inside `receive`.
- An exception from `receive` leaves `present`, then `Engine::frame`. The device stays usable: the next `beginFrame` works.
- There is one receiver. Setting one while another is set is a contract error. The device does not own it.
- With no receiver, `present` does what it does today.

It is pure virtual, as `setVsync` was when it entered **[fact]**: a device that ignored the receiver would record nothing with
no message. The classes that derive from `GpuDevice` in this repository are the two devices and the fakes in the tests of
`app` **[fact]**.

### `sdl_renderer`

`SDL_RenderReadPixels` before `SDL_RenderPresent`. **[fact]** With no rectangle it reads the current viewport, not the window,
so the device sets the render target, the logical presentation and the viewport to the whole window for the read, and puts
back what the next frame of the game would have found.

### `render2d`

The copy of the target to a download buffer enters the command buffer of the frame. `present` submits, waits on the fence,
maps the buffer and calls the receiver. The buffer is kept between frames and recreated when the size changes. The
measurement of GPU time (`setMeasureGpu`) keeps working with a receiver set. `target_capture.cpp` in the tests shows the
copy **[fact]**.

## 5. The plugin

`recorder` is `native`, with the native host. It has no `.oly`, no component and depends on no other plugin.

```cpp
struct Config {
  std::filesystem::path video;
  uint32_t framesPerSecond = 60;
  std::vector<double> stillSeconds;
  std::filesystem::path stillFolder;
  std::filesystem::path eventLog;
  std::string encoder = "ffmpeg";
  std::vector<std::string> encoderArguments = defaultEncoderArguments();
};

native_host::RunOptions runOptions(const Config& config, double seconds = 0.0);
```

An empty `video`, `stillSeconds` or `eventLog` turns that output off. With the three empty the plugin registers no system and
sets no receiver. Any combination may be on.

```cpp
class MyGame : public oly::native_host::Game {
 private:
  oly::recorder::Config recording_;

 public:
  explicit MyGame(oly::recorder::Config recording)
    : Game({"<game>", 1280, 720}),
      recording_(std::move(recording)) {}

  void configurePlugins(oly::app::PluginConfigs& configs) override {
    configs.set<oly::recorder::Plugin>(recording_);
  }

  void onEnd(oly::app::Engine& engine) override {
    engine.plugin<oly::recorder::Plugin>().finish();
  }
};
```

```cpp
int main(int argumentCount, char** arguments) {
  const oly::recorder::Config recording = parseRecording(argumentCount, arguments);
  int exitCode = 1;

  try {
    MyGame game(recording);

    exitCode = oly::native_host::runGame(game, oly::recorder::runOptions(recording, 90.0));
  } catch (const std::exception& error) {
    std::fprintf(stderr, "<game>: %s\n", error.what());
  }

  SDL_Quit();

  return exitCode;
}
```

A game that records writes this `main` **[author decision]**: `runGame(Game&, RunOptions)` catches nothing and
`runGame<G>` accepts no `RunOptions` **[fact]**. Without the `catch`, a failure would end the process before the plugin
closes the video. `pulsar`, `abissal` and metamorphosis already have this `main`. The how-to guide shows it whole.

### One clock

- Image `k`, from 0, is at `k / framesPerSecond` seconds. Stills and the event log use this time, not the time of the game,
  which stops in a pause **[author decision]**. The three outputs then match each other.
- `runOptions` returns `frameSeconds = 1 / framesPerSecond`, and `maxFrames` for the duration, or 0 for a run until the
  window closes. The rate is written once. A game that runs with another `frameSeconds` gets a video at the wrong speed; the
  reference page says so.
- `framesPerSecond` is above 0, and one image may not need more steps than `maxStepsPerFrame`, or the engine would discard
  time **[fact]**. Both are contract errors at install. The limit is private in `Engine` today **[fact]**, so `Engine` gains
  the accessor `maxStepsPerFrame()`, beside `fixedDeltaTime()` **[author decision]**.
- **[fact]** While the `Engine` is hidden, `frame` runs nothing: no step and no image, so the video does not lose sync. The
  hidden frames still count in `maxFrames`, so a recording minimized in the middle ends early. The reference page says so.
- From the first image on, every frame that is not hidden is worth exactly one image, whether or not a step ran in it
  **[author decision]**. When the device skips such a frame, the recorder repeats the image before it. A skip before the
  first image writes nothing and does not move the clock.
- The recorder does not touch vsync. With it on, a person can play at normal speed; the reference page tells an automatic run
  to turn it off, also with the `dummy` driver, which SDL paces at 60 Hz **[fact]**.

### Video

- The encoder starts at the first image, when the size is known, with `SDL_CreateProcess`: a list of arguments, with no
  shell **[fact]**. Only what the game puts in `Config` is a reason for the video to differ.
- The recorder writes the input arguments (`rawvideo`, `rgba`, the size, the rate, standard input, overwrite, errors only),
  then `encoderArguments`, then the output as `file:<path>`. The prefix keeps a path that starts with `-` or holds a `:` from
  being read as an option or a protocol. The path is passed in UTF-8.
- The default arguments make an H.264 file that a browser plays: `libx264`, `veryfast`, CRF 18, `yuv420p`, BT.709 converted
  and tagged, `faststart`. An odd size is padded to an even one, which `yuv420p` requires.
- The process's error output goes to the game's, so the message of `ffmpeg` is seen.
- **[fact]** SDL gives a pipe that does not block: a full pipe returns "not ready". On Windows an anonymous pipe is small, so
  a loop that sleeps 1 ms between writes would take seconds for one 1080p image **[inference]**. The recorder sets its end of
  the pipe back to blocking, through the handle that SDL exposes on each platform. The slow side then paces the game.
- **[fact]** SDL ignores `SIGPIPE` when it creates a process, so an encoder that dies gives a failed write, not a dead game.
- A change of the window size after the first image is an error that names both sizes.

### Stills

- One PNG for each value of `stillSeconds`, on the image nearest to that time, named by the requested seconds:
  `still_0012.50.png`. Two values that give one name are a contract error, and so are a negative value and an empty
  `stillFolder` with stills.
- The folder is created when it does not exist.
- PNG and not BMP **[author decision]**: a store page and a chat accept it. The encoder is `stb_image_write`, from the `stb`
  sources that `text2d` already pins **[fact]**. Its license goes in the package as the one of `text2d` does. The picture is
  opaque.

### Event log

```cpp
void onStomp(oly::app::HandlerContext& context) {
  oly::recorder::EventLog& log = context.resource<oly::recorder::EventLog>();

  for (const game::Stomp& stomp : context.events<game::Stomp>()) {
    log.add("stomp", stomp.x, stomp.y, stomp.force);
  }
}
```

- `EventLog` is a resource of the `World` that the plugin always inserts. `add(name, x = 0, y = 0, value = 0)` does nothing
  when the log is off, so the game keeps one code path.
- The file is CSV with the header `time,name,x,y,value`, one row for each entry, in the order of the calls, with `.` as the
  decimal mark in any locale. A name that is empty or holds a comma, a quote or a line break is a contract error.
- The time of a row is the one of the first image that shows the event. An extraction system stamps the entries of the steps
  that ran since the image before, so it holds with the pipelined mode on and off **[inference]**. The precision is one image.
- The page recommends writing from handlers: two parallel systems that write the resource need an order, as with any
  resource.

### Errors and the end

- A failure while the game runs throws `std::runtime_error` from `Engine::frame`: the encoder does not start or stops reading,
  a still or the log cannot be written, the size changes, there is no `GpuDevice`. The `main` above
  turns it into exit code 1.
- `Plugin::finish()` removes the receiver, closes the encoder's input, waits for it and closes the log. It throws
  `std::runtime_error` when the encoder ended with a code other than 0 (the message has the code), when the log failed, or
  when a still was never reached (the message has its time). A second call does nothing.
- The destructor of the plugin does the same when `finish` was not called, for example after an exception, and prints a
  failure to `stderr`, since it cannot throw. After an exception the video holds the images already written.
- `finish` is called between frames. A frame after it records nothing.

## 6. `Game::onEnd`, in the native host

`runGame` destroys the `Engine` before it returns and calls the game only at the start **[fact]**, so no place exists where
the end of the recording can fail with an exit code. Two experiments (whalefall and orbita) write the loop by hand and close
the encoder after it **[fact]**.

`Game` gains `virtual void onEnd(oly::app::Engine& engine)`, empty by default. `runGame` calls it once when the loop returns,
with the `Engine` and the window alive. It is not called when an exception escaped. What it throws leaves `runGame`
**[author decision]**.

A program that calls `run` itself calls `finish` after it.

## 7. Tests and measurement

- `app`, `sdl_renderer`, `render2d`: a known pattern arrives complete and in the right orientation and colors; with
  letterbox bars; after a system left a viewport, clip or target set; after a resize; with GPU measurement on; no call on a
  skipped frame; a receiver that throws, then another frame; the contract error of a second receiver.
- `recorder`, over a fake `GpuDevice` and a small test program in the place of `ffmpeg`, since the `dev` image has none
  **[fact]**. The program saves its arguments and its input, or fails on request: not found, exits early, exits with a code.
  Cases: number and content of the images, paths with a space, `'`, `:`, a leading `-` and `ã`, the repeated image, the
  stills, the log in both loop modes, `finish`, the destructor, and the plugin with nothing on.
- `native_host`: `onEnd` runs once, with a live `Engine`, not after an exception; its exception leaves
  `runGame(Game&, RunOptions)` and gives exit code 1 in `runGame<G>`.
- The same tests of the process run in the Windows tree under Wine.
- By hand, before the stage closes: a real `ffmpeg` on Linux, with an odd size, and the file checked with `ffprobe`. On
  Windows with a real `ffmpeg` the check waits for a Windows machine; `limits.md` says so until then.
- A measurement of the time added to one 1080p frame, by each device, with a program that discards its input, recorded in
  `docs/reference/benchmarks/`. No target is set.

## 8. Delivery

- Docs: the reference page of `recorder`, a how-to guide to record a game, `engine-and-systems.md` (the new
  contract and `maxStepsPerFrame()`), `host-devices.md`, `native-host.md` (`onEnd`), `errors.md`, `limits.md`, `cmake.md` if it lists the
  licenses, the index and the glossary, and `CHANGELOG.md` with the upgrade step for a class that derives from `GpuDevice`
  (skill `add-plugin`).
- The stage closes when `pulsar` records through `recorder` and its own `Recorder` is deleted (roadmap, rule 2). The port
  happens outside this repository, which never names it outside `docs/superpowers/`. It proves the renderer that `pulsar` uses
  that day; the tests of §7 prove the other.

## 9. Risks

| Risk | Effect | Answer |
|---|---|---|
| waiting for the GPU and writing on the frame thread | a recording is slower than the game | accepted: the time of the video does not depend on it; measured in §7 |
| a hidden window or a resize by the window manager during a recording | a short video, or an error | documented; an automatic run uses the `dummy` or `offscreen` driver |
| the look of the video differs from the screen | wrong colors in a player that ignores the tags | BT.709 converted and tagged, checked by hand |

## 10. Left to the builder

File layout, the names of internal types, the phase the extraction system uses, the exact text of the messages and of the
`ffmpeg` filter, and the split of the work into commits.
