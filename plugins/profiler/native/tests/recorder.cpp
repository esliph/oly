#include <doctest/doctest.h>

#include <chrono>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <thread>
#include <vector>

#include "alloc_counter.hpp"
#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/parallel.hpp"
#include "oly/profiler/plugin.hpp"

using oly::app::Engine;
using oly::app::EngineConfig;
using oly::app::Extract;
using oly::app::FrameRecord;
using oly::app::FrameTiming;
using oly::app::Render;
using oly::app::SystemTiming;
using oly::app::Update;
using oly::profiler::FrameSample;
using oly::profiler::Interval;
using oly::profiler::IntervalKind;
using oly::profiler::Plugin;

namespace {

  void idle() {}

  int extractCalls = 0;
  int throwOnCall = -1;

  void throwOnTheChosenCall() {
    if (extractCalls++ == throwOnCall) {
      throw std::runtime_error("extract failed");
    }
  }

  void sumBlocks(oly::app::Query<const A> query) {
    query.eachBlockParallel([](oly::app::BlockContext<oly::app::NoOutput>&, std::span<const A>) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    });
  }

  struct Fixture {
    oly::ecs::World world;
    Engine engine;
    Plugin& profiler;
    int frames = 0;

    explicit Fixture(EngineConfig config = {}, oly::profiler::Config profilerConfig = {})
      : engine(world, config),
        profiler(engine.installPlugin<Plugin>(profilerConfig)) {
      engine.addSystem<&idle>(Update{}, "update");
      engine.addSystem<&idle>(Extract{}, "extract");
    }

    void run(int count) {
      for (int index = 0; index < count; ++index) {
        engine.frame(frames++ / 60.0);
      }
    }
  };

  uint32_t countOf(const FrameSample& sample, IntervalKind kind) {
    uint32_t count = 0;

    for (const Interval& interval : sample.intervals) {
      count += interval.kind == kind ? 1 : 0;
    }

    return count;
  }

  size_t allocationsOfWarmFrames(bool profiled) {
    Fixture fixture({}, {.frames = 4});

    if (profiled) {
      fixture.profiler.start();
    } else {
      fixture.engine.setTimingEnabled(true);
    }

    fixture.run(10);

    const size_t before = allocationCount();

    fixture.run(20);

    return allocationCount() - before;
  }

}

TEST_CASE("installed and not started, the profiler changes nothing") {
  Fixture fixture;

  CHECK_FALSE(fixture.profiler.started());
  CHECK_FALSE(fixture.engine.timingEnabled());

  fixture.engine.setTimingEnabled(true);
  fixture.run(1);

  for (const SystemTiming& timing : fixture.engine.systemTimings()) {
    CHECK(timing.name != "profiler.record");
  }
}

TEST_CASE("started, it keeps one sample per finished frame") {
  Fixture fixture({}, {.frames = 4});

  fixture.profiler.start();
  fixture.run(2);

  const FrameTiming second = fixture.engine.lastFrameRecord().frame();

  fixture.run(1);

  CHECK(fixture.profiler.started());
  REQUIRE(fixture.profiler.frameCount() == 2);
  CHECK(fixture.profiler.frame(1).number == fixture.profiler.frame(0).number + 1);

  const FrameTiming copied = fixture.profiler.frame(1).timing;

  CHECK(copied.steps == second.steps);
  CHECK(copied.stepsStartNanoseconds == second.stepsStartNanoseconds);
  CHECK(copied.stepsEndNanoseconds == second.stepsEndNanoseconds);
  CHECK(copied.extractStartNanoseconds == second.extractStartNanoseconds);
  CHECK(copied.extractEndNanoseconds == second.extractEndNanoseconds);
  CHECK(copied.renderStartNanoseconds == second.renderStartNanoseconds);
  CHECK(copied.renderEndNanoseconds == second.renderEndNanoseconds);
}

TEST_CASE("each system run, block span and flush is one interval, on its lane") {
#if defined(__EMSCRIPTEN__)
  constexpr uint32_t threads = 1;
#else
  constexpr uint32_t threads = 4;
#endif
  EngineConfig config;
  config.threadCount = threads;

  Fixture fixture(config);

  for (uint64_t index = 0; index < oly::app::ParallelBlockRows * 16; ++index) {
    fixture.world.spawn(A{index});
  }

  fixture.engine.addSystem<&sumBlocks>(Update{}, "parallel").after("update");
  fixture.profiler.start();
  fixture.run(2);

  const FrameRecord record = fixture.engine.lastFrameRecord();

  fixture.run(1);

  REQUIRE(record.steps().size() == 1);
  REQUIRE(fixture.profiler.frameCount() == 2);

  const FrameSample sample = fixture.profiler.frame(1);
  const auto laneOf = [](uint32_t thread) { return thread == 0 ? oly::profiler::FrameThreadLane : oly::profiler::FirstWorkerLane + thread - 1; };

  uint32_t systems = 0;
  uint32_t blockSpans = 0;

  const auto checkSystems = [&](std::span<const SystemTiming> timings) {
    for (const SystemTiming& timing : timings) {
      if (!timing.ran) {
        continue;
      }

      uint32_t matches = 0;

      for (const Interval& interval : sample.intervals) {
        const bool isTheRun = interval.kind == IntervalKind::System && interval.name == timing.name && interval.phaseName == timing.phaseName && interval.startNanoseconds == timing.startNanoseconds && interval.endNanoseconds == timing.endNanoseconds && interval.lane == laneOf(timing.thread) && interval.blocks == timing.blocks;

        matches += isTheRun ? 1 : 0;
      }

      CHECK(matches == 1);
      ++systems;
    }
  };

  checkSystems(record.stepSystems(0));
  checkSystems(record.frameSystems());
  CHECK(countOf(sample, IntervalKind::System) == systems);

  for (uint32_t slot = 0; slot < record.stepSystemCount(); ++slot) {
    for (const oly::app::BlockTiming& block : record.stepBlocks(0, slot)) {
      uint32_t matches = 0;

      for (const Interval& interval : sample.intervals) {
        const bool isTheBlock = interval.kind == IntervalKind::Blocks && interval.name == "parallel" && interval.startNanoseconds == block.startNanoseconds && interval.endNanoseconds == block.endNanoseconds && interval.lane == laneOf(block.thread) && interval.blocks == block.blocks;

        matches += isTheBlock ? 1 : 0;
      }

      CHECK(matches == 1);
      ++blockSpans;
    }
  }

  CHECK(blockSpans > 0);
  CHECK(countOf(sample, IntervalKind::Blocks) == blockSpans);

  CHECK(countOf(sample, IntervalKind::Flush) == record.stepFlushes(0).size() + record.frameFlushes().size());

  CHECK(countOf(sample, IntervalKind::Frame) == 1);
  CHECK(countOf(sample, IntervalKind::Step) == 1);
  CHECK(countOf(sample, IntervalKind::Extract) == 1);
  CHECK(countOf(sample, IntervalKind::Render) == 1);

  CHECK(fixture.profiler.laneCount() == oly::profiler::FirstWorkerLane + threads - 1);
  CHECK(fixture.profiler.laneName(oly::profiler::FramesLane) == "frames");
  CHECK(fixture.profiler.laneName(oly::profiler::FrameThreadLane) == "frame");
  CHECK(fixture.profiler.laneName(oly::profiler::SimulationLane) == "simulation");
}

// The web build has no threads, and the pipeline needs one.
#if !defined(__EMSCRIPTEN__)
namespace {

  void sleepTwentyMilliseconds() {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }

  EngineConfig pipelinedConfig() {
    EngineConfig config;
    config.pipelined = true;

    return config;
  }

}

TEST_CASE("a pipelined step runs on the simulation lane") {
  Fixture fixture(pipelinedConfig());

  fixture.profiler.start();

  fixture.run(4);

  REQUIRE(fixture.profiler.frameCount() == 3);

  const FrameSample sample = fixture.profiler.frame(2);
  uint32_t checked = 0;

  for (const Interval& interval : sample.intervals) {
    if (interval.kind != IntervalKind::System) {
      continue;
    }

    const uint32_t expectedLane = interval.name == "update" ? oly::profiler::SimulationLane : oly::profiler::FrameThreadLane;

    CHECK(interval.lane == expectedLane);
    ++checked;
  }

  CHECK(checked == 3);
}

TEST_CASE("the steps beside frame k's render are in frame k + 1 and fall inside frame k's window") {
  Fixture fixture(pipelinedConfig());

  fixture.engine.addSystem<&sleepTwentyMilliseconds>(Render{}, "draw");
  fixture.profiler.start();
  fixture.engine.frame(0.0);
  fixture.engine.frame(1.0 / 60);
  fixture.engine.frame(1.0 / 60);

  fixture.engine.frame(1.0 / 60);

  REQUIRE(fixture.profiler.frameCount() == 3);

  const FrameSample launching = fixture.profiler.frame(1);
  const FrameSample joining = fixture.profiler.frame(2);

  CHECK(countOf(launching, IntervalKind::Step) == 0);
  REQUIRE(countOf(joining, IntervalKind::Step) == 1);

  for (const Interval& interval : joining.intervals) {
    if (interval.kind == IntervalKind::Step) {
      CHECK(interval.startNanoseconds < launching.timing.renderEndNanoseconds);
    }
  }
}

TEST_CASE("a pipelined frame's bar starts at its extraction, and the steps it joined start before") {
  Fixture fixture(pipelinedConfig());

  fixture.engine.addSystem<&sleepTwentyMilliseconds>(Render{}, "draw");
  fixture.profiler.start();
  fixture.engine.frame(0.0);
  fixture.engine.frame(1.0 / 60);
  fixture.engine.frame(1.0 / 60);

  fixture.engine.frame(1.0 / 60);

  REQUIRE(fixture.profiler.frameCount() == 3);

  const FrameSample joining = fixture.profiler.frame(2);
  const Interval& bar = joining.intervals[0];

  REQUIRE(bar.kind == IntervalKind::Frame);
  CHECK(bar.startNanoseconds == joining.timing.extractStartNanoseconds);

  for (const Interval& interval : joining.intervals) {
    if (interval.kind == IntervalKind::Step) {
      CHECK(interval.startNanoseconds < bar.startNanoseconds);
    }
  }
}
#endif

TEST_CASE("a frame that throws before its first record does not stop the profiler") {
  Fixture fixture;

  extractCalls = 0;
  throwOnCall = 0;
  fixture.engine.addSystem<&throwOnTheChosenCall>(Extract{}, "boom");
  fixture.profiler.start();

  CHECK_THROWS_AS(fixture.engine.frame(0.0), std::runtime_error);

  fixture.frames = 1;
  fixture.run(3);

  CHECK(fixture.profiler.frameCount() == 2);
}

TEST_CASE("a frame that throws is not copied twice") {
  Fixture fixture;

  extractCalls = 0;
  throwOnCall = 2;
  fixture.engine.addSystem<&throwOnTheChosenCall>(Extract{}, "boom");
  fixture.profiler.start();
  fixture.run(2);

  CHECK_THROWS_AS(fixture.run(1), std::runtime_error);

  fixture.run(2);

  REQUIRE(fixture.profiler.frameCount() == 3);

  for (uint32_t index = 1; index < fixture.profiler.frameCount(); ++index) {
    CHECK(fixture.profiler.frame(index).timing.extractStartNanoseconds != fixture.profiler.frame(index - 1).timing.extractStartNanoseconds);
  }
}

TEST_CASE("the ring keeps the last N frames") {
  Fixture fixture({}, {.frames = 3});

  fixture.profiler.start();

  fixture.run(10);

  REQUIRE(fixture.profiler.frameCount() == 3);
  CHECK(fixture.profiler.frame(0).number == 7);
  CHECK(fixture.profiler.frame(1).number == 8);
  CHECK(fixture.profiler.frame(2).number == 9);
}

TEST_CASE("a hitch evicts the oldest frames instead of overflowing") {
  Fixture fixture({}, {.frames = 4});

  fixture.profiler.start();
  fixture.run(8);

  for (int hitch = 1; hitch <= 6; ++hitch) {
    fixture.engine.frame(10.0 * hitch);
  }

  REQUIRE(fixture.profiler.frameCount() >= 1);
  CHECK(fixture.profiler.frameCount() < 4);
  CHECK(countOf(fixture.profiler.frame(fixture.profiler.frameCount() - 1), IntervalKind::Step) == 5);

  for (uint32_t index = 0; index < fixture.profiler.frameCount(); ++index) {
    CAPTURE(index);

    const FrameSample sample = fixture.profiler.frame(index);

    REQUIRE_FALSE(sample.intervals.empty());

    const Interval bounds = sample.intervals.front();

    CHECK(bounds.kind == IntervalKind::Frame);
    CHECK(countOf(sample, IntervalKind::Frame) == 1);

    for (const Interval& interval : sample.intervals) {
      CHECK(interval.startNanoseconds >= bounds.startNanoseconds);
      CHECK(interval.endNanoseconds <= bounds.endNanoseconds);
    }
  }
}

TEST_CASE("frozen, it keeps its frames") {
  Fixture fixture({}, {.frames = 3});

  fixture.profiler.start();
  fixture.run(5);

  const uint64_t newest = fixture.profiler.frame(2).number;

  fixture.profiler.setFrozen(true);
  fixture.run(5);

  const uint64_t whileFrozen = fixture.profiler.frame(2).number;

  fixture.profiler.setFrozen(false);
  fixture.run(1);

  CHECK(whileFrozen == newest);
  CHECK(fixture.profiler.frame(fixture.profiler.frameCount() - 1).number == newest + 6);
}

TEST_CASE("a warm copy allocates nothing") {
  const size_t unprofiled = allocationsOfWarmFrames(false);

  const size_t profiled = allocationsOfWarmFrames(true);

  CHECK(profiled == unprofiled);
}

TEST_CASE("Config::frames sizes the ring") {
  Fixture fixture({}, {.frames = 3});

  fixture.profiler.start();

  fixture.run(5);

  REQUIRE(fixture.profiler.frameCount() == 3);
  CHECK(fixture.profiler.frame(0).number == 2);
  CHECK(fixture.profiler.frame(2).number == 4);
}
