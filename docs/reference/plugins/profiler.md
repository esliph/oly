# profiler

[Reference](../../README.md#reference) · [Plugins](README.md)

Keeps the timing records of the last frames of an `Engine`: every system run, the span of each thread on a system's parallel blocks, every flush and the bounds of the frames and of their fixed steps. It has no UI: the timeline on the desktop is [inspector_imgui](inspector-imgui.md), and the kept frames can be written as a trace file.

## Turn it on

`PLUGINS profiler` in `oly_add_game` ([CMake](../cmake.md)), then call `start` before the first `frame`. Installing the plugin registers nothing and leaves timing off: a run that never calls `start` is the same as a run without it. `inspector_imgui` calls `start` when the game has a window and the profiler is not started yet. The ring size comes from [`Config`](#config), which the game sets before `setUpGame`, so it is the same whoever starts the profiler.

```cpp
oly::profiler::Plugin& profiler = engine.plugin<oly::profiler::Plugin>();
profiler.start();
```

| | |
|---|---|
| CMake target | `oly::profiler` |
| C++ namespace and header | `oly::profiler`, `oly/profiler/plugin.hpp` |
| environments | `native`, `web` |

The plugin has no schema and no C API.

## Calls

### `oly::profiler::Plugin`

```cpp
class Plugin final : public app::Plugin {
 public:
  using Config = oly::profiler::Config;

  explicit Plugin(Config config = {});

  void start();
  bool started() const noexcept;
  void setFrozen(bool frozen) noexcept;
  bool frozen() const noexcept;

  uint32_t frameCount() const noexcept;
  FrameSample frame(uint32_t index) const;
  uint32_t laneCount() const noexcept;
  std::string laneName(uint32_t lane) const;

  void writeTrace(std::ostream& out) const;
  bool writeTrace(const std::filesystem::path& path) const;
};
```

| Call | Does |
|---|---|
| `start` | turns timing on, adds the extraction phase `Record` (before `Extract`) and its system `profiler.record`. Before the first `frame` (`OLY_ASSERT`); a second call changes nothing. The ring holds `Config::frames` frames. From then on the profiler owns timing: a `setTimingEnabled` call by someone else stops the next frame with `OLY_ASSERT` (`profiler: timing turned off while the profiler records`) |
| `setFrozen` | stops or resumes the copy. Timing stays on, and the frames that run while frozen still count in `FrameSample::number` |
| `frameCount`, `frame` | the kept frames, index 0 the oldest. The intervals of a `FrameSample` are valid until a later frame |
| `laneCount`, `laneName` | the lanes of the intervals |
| `writeTrace` | writes the kept frames as a [trace file](#the-trace-file). The path form returns `false` when the file cannot be opened or written, and a failed write may leave a partial file |

### `Config`

```cpp
struct Config {
  uint32_t frames = 600;
};
```

Read once, when the plugin is installed: a game sets it with [`PluginConfigs`](../cpp/plugins.md#pluginconfigs) before `setUpGame` (on the desktop, in [`Game::configurePlugins`](../native-host.md#game)), and `installPlugin<oly::profiler::Plugin>({.frames = 1200})` takes it directly. `frames` is the number of frames the ring keeps and must be at least 1 (`profiler::Plugin::start: Config::frames must be at least 1`). The plugin has no `Settings`: `setFrozen` stays a call, because freezing the timeline is a debugging action, not an option.

### `FrameSample` and `Interval`

```cpp
struct FrameSample {
  uint64_t number;
  app::FrameTiming timing;
  std::span<const Interval> intervals;
};

struct Interval {
  uint64_t startNanoseconds;
  uint64_t endNanoseconds;
  std::string_view name;
  std::string_view phaseName;
  uint32_t lane;
  uint32_t blocks;
  IntervalKind kind;
};
```

`number` counts the finished frames from 1. Times are on the clock of `Engine::setTimingEnabled`. An interval is one of:

| `kind` | One per | `name` | Lane |
|---|---|---|---|
| `Frame`, `Extract`, `Render` | frame; `Frame` is the first interval | `frame`, `extract`, `render` | `frames` |
| `Step` | fixed step of the frame | `step` | `frames` |
| `System` | system run | the system's | the thread that ran it |
| `Blocks` | thread that took blocks of a system's parallel queries | the system's; `blocks` is how many it took | that thread |
| `Flush` | phase that ended | the phase's | the thread that calls into the pool |

## Lanes

| Lane | Constant | `laneName` |
|---|---|---|
| frames, extraction and render, and the steps with the pipeline off | `FramesLane` | `frames` |
| the thread that calls `frame` | `FrameThreadLane` | `frame` |
| the simulation thread and its steps, with [the pipelined mode](../cpp/engine-and-systems.md#the-pipelined-mode) on; empty with it off | `SimulationLane` | `simulation` |
| pool thread k, from 1 | `FirstWorkerLane + k - 1` | `worker k` |

With the pipeline on, the steps of a sample are the ones its frame joined: they ran beside the render of the sample before. So the `Frame` interval of a pipelined sample is the span of the frame thread, from the start of the extraction to the end of the render; with the pipeline off it also holds the steps. The steps sit on the simulation lane, where they nest with their systems and do not cross the render of the frame before.

## The ring

The frames are copied into one buffer of intervals, allocated at the first copied frame for `Config::frames` frames of one fixed step at their largest, plus the room of one frame with `maxStepsPerFrame` steps. After that a copy allocates nothing. A frame that does not fit evicts the oldest frames, so after several long frames in a row `frameCount()` is lower than `Config::frames`. The profiler's own system is in the data, with its cost.

## Cost

Measured on S1 at 100 000 entities, 8 threads, pipelined: the step p50 with `start` is 1.013 times the step p50 without it, run in turn on the same binary ([Phase 7a](../benchmarks/enxame/README.md#phase-7a-the-profiler)). With `Config::frames = 600` the ring is 75 460 intervals of 64 bytes (4.6 MiB), allocated at the first copied frame; a game with more systems or more threads has a larger ring. Not started, the profiler costs nothing: timing stays off.

## The trace file

`writeTrace` writes Chrome trace event JSON, which [ui.perfetto.dev](https://ui.perfetto.dev) and `chrome://tracing` open. It is one process, and each lane is a thread (`tid` is the lane): a `thread_name` event and a `thread_sort_index` event per lane, then one complete event (`"ph":"X"`) per interval, the oldest frame first.

| Interval | `cat` | `name` | `args` |
|---|---|---|---|
| `Frame` | `frame` | `frame <number>` | none |
| `Step` | `frame` | `step <i>`, counted in the frame | none |
| `Extract`, `Render` | `frame` | `extract`, `render` | none |
| `System` | `system` | the system's | `phase`, `blocks` |
| `Blocks` | `blocks` | the system's | `blocks` |
| `Flush` | `flush` | the phase's | none |

`ts` and `dur` are microseconds with three decimals, so each one is a nanosecond of the timing clock, with no rounding. A name with a `"`, a `\` or a control character is escaped, and the file stays valid JSON.
