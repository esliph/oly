#include <doctest/doctest.h>

#include <chrono>
#include <cstdint>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include "alloc_counter.hpp"
#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/parallel.hpp"

using oly::app::BlockTiming;
using oly::app::Engine;
using oly::app::EngineConfig;
using oly::app::Extract;
using oly::app::FlushTiming;
using oly::app::FrameRecord;
using oly::app::FrameTiming;
using oly::app::Render;
using oly::app::StepTiming;
using oly::app::SystemTiming;
using oly::app::Update;
using oly::app::UpdateBefore;

namespace {

  constexpr uint32_t ParallelSlot = 1;
  constexpr uint32_t Blocks = 16;

#if defined(__EMSCRIPTEN__)
  constexpr uint32_t ThreadCounts[] = {1};
#else
  constexpr uint32_t ThreadCounts[] = {1, 4};
#endif

  void idle() {}

  void sumBlocks(oly::app::Query<const A> query) {
    query.eachBlockParallel([](oly::app::BlockContext<oly::app::NoOutput>&, std::span<const A>) {
      // Long enough that the workers wake up and take blocks before the calling thread drains them.
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    });
  }

  EngineConfig configWith(uint32_t threads) {
    EngineConfig config;
    config.threadCount = threads;

    return config;
  }

  struct Fixture {
    oly::ecs::World world;
    Engine engine;

    explicit Fixture(uint32_t threads)
      : engine(world, configWith(threads)) {
      for (uint64_t index = 0; index < oly::app::ParallelBlockRows * Blocks; ++index) {
        world.spawn(A{index});
      }

      engine.addSystem<&idle>(UpdateBefore{}, "before");
      engine.addSystem<&sumBlocks>(Update{}, "parallel");
      engine.addSystem<&idle>(Extract{}, "extract");
      engine.addSystem<&idle>(Render{}, "draw");
    }

    void threeSteps() {
      engine.setTimingEnabled(true);
      engine.frame(0.0);
      engine.frame(3.0 / 60);
    }
  };

  std::vector<std::string> namesOf(std::span<const SystemTiming> timings) {
    std::vector<std::string> names;

    for (const SystemTiming& timing : timings) {
      names.emplace_back(timing.name);
    }

    return names;
  }

  struct Seen {
    Engine* engine;
    size_t steps = 0;
    uint64_t firstStepStart = 0;
  };

  void readFinishedRecord(oly::app::FrameRes<Seen> seen) {
    const FrameRecord& record = seen->engine->lastFrameRecord();

    seen->steps = record.steps().size();
    seen->firstStepStart = record.steps().empty() ? 0 : record.steps()[0].startNanoseconds;
  }

  size_t allocationsOfWarmFrames(bool timed) {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&idle>(Update{}, "update");
    engine.addSystem<&idle>(Extract{}, "extract");
    engine.addSystem<&idle>(Render{}, "draw");

    engine.setTimingEnabled(timed);
    engine.frame(0.0);

    int frameIndex = 1;

    for (; frameIndex <= 5; ++frameIndex) {
      engine.frame(frameIndex * 2.0 / 60);
    }

    const size_t before = allocationCount();

    for (; frameIndex <= 25; ++frameIndex) {
      engine.frame(frameIndex * 2.0 / 60);
    }

    return allocationCount() - before;
  }

}

TEST_CASE("a frame that runs three steps records three, in order") {
  for (const uint32_t threads : ThreadCounts) {
    CAPTURE(threads);

    Fixture fixture(threads);

    fixture.threeSteps();

    const FrameRecord& record = fixture.engine.lastFrameRecord();
    const std::span<const StepTiming> steps = record.steps();

    REQUIRE(steps.size() == 3);
    CHECK(record.frame().steps == 3);
    CHECK(record.frame().stepsStartNanoseconds <= steps[0].startNanoseconds);
    CHECK(record.frame().stepsEndNanoseconds >= steps[2].endNanoseconds);

    CHECK(steps[0].endNanoseconds <= steps[1].startNanoseconds);
    CHECK(steps[1].endNanoseconds <= steps[2].startNanoseconds);

    for (uint32_t step = 0; step < 3; ++step) {
      CAPTURE(step);

      CHECK(namesOf(record.stepSystems(step)) == std::vector<std::string>{"before", "parallel"});

      for (const SystemTiming& timing : record.stepSystems(step)) {
        CHECK(timing.ran);
        CHECK(timing.startNanoseconds >= steps[step].startNanoseconds);
        CHECK(timing.endNanoseconds <= steps[step].endNanoseconds);
      }
    }
  }
}

TEST_CASE("each step keeps the blocks of its own run") {
  for (const uint32_t threads : ThreadCounts) {
    CAPTURE(threads);

    Fixture fixture(threads);

    fixture.threeSteps();

    const FrameRecord& record = fixture.engine.lastFrameRecord();

    REQUIRE(record.steps().size() == 3);

    bool workerTookBlocks = false;

    for (uint32_t step = 0; step < 3; ++step) {
      CAPTURE(step);

      uint32_t blocks = 0;

      for (const BlockTiming& block : record.stepBlocks(step, ParallelSlot)) {
        blocks += block.blocks;
        workerTookBlocks = workerTookBlocks || block.thread != 0;

        CHECK(block.startNanoseconds >= record.steps()[step].startNanoseconds);
        CHECK(block.endNanoseconds <= record.steps()[step].endNanoseconds);
      }

      CHECK(blocks > 0);
      CHECK(blocks == record.stepSystems(step)[ParallelSlot].blocks);
      CHECK(record.stepBlocks(step, 0).empty());
    }

    CHECK(workerTookBlocks == (threads > 1));
  }
}

TEST_CASE("each step keeps its flushes, inside the step") {
  for (const uint32_t threads : ThreadCounts) {
    CAPTURE(threads);

    Fixture fixture(threads);

    fixture.threeSteps();

    const FrameRecord& record = fixture.engine.lastFrameRecord();

    REQUIRE(record.steps().size() == 3);
    REQUIRE(record.stepFlushCount() == 3);

    for (uint32_t step = 0; step < 3; ++step) {
      CAPTURE(step);

      REQUIRE(record.stepFlushes(step).size() == 3);

      for (const FlushTiming& flush : record.stepFlushes(step)) {
        CHECK(flush.startNanoseconds >= record.steps()[step].startNanoseconds);
        CHECK(flush.endNanoseconds <= record.steps()[step].endNanoseconds);

        for (const SystemTiming& timing : record.stepSystems(step)) {
          if (timing.phase == flush.phase) {
            CHECK(flush.startNanoseconds >= timing.endNanoseconds);
          }
        }
      }
    }
  }
}

TEST_CASE("the frame phases are recorded once") {
  Fixture fixture(1);

  fixture.threeSteps();

  const FrameRecord& record = fixture.engine.lastFrameRecord();

  CHECK(namesOf(record.frameSystems()) == std::vector<std::string>{"extract", "draw"});

  REQUIRE(record.frameFlushes().size() == 3);
  CHECK(record.frameFlushes()[0].phase == fixture.engine.phaseId<oly::app::ExtractBefore>());
  CHECK(record.frameFlushes()[1].phase == fixture.engine.phaseId<Extract>());
  CHECK(record.frameFlushes()[2].phase == fixture.engine.phaseId<Render>());

  for (const SystemTiming& timing : record.frameSystems()) {
    CHECK(timing.ran);
    CHECK(timing.startNanoseconds >= record.frame().extractStartNanoseconds);
    CHECK(timing.endNanoseconds <= record.frame().renderEndNanoseconds);
  }

  for (const FlushTiming& flush : record.frameFlushes()) {
    CHECK(flush.startNanoseconds >= record.frame().extractStartNanoseconds);
    CHECK(flush.endNanoseconds <= record.frame().renderEndNanoseconds);
  }
}

TEST_CASE("a frame with no step records the frame phases only") {
  Fixture fixture(1);

  fixture.engine.setTimingEnabled(true);

  fixture.engine.frame(0.0);

  CHECK(fixture.engine.lastFrameRecord().steps().empty());
  CHECK(namesOf(fixture.engine.lastFrameRecord().frameSystems()) == std::vector<std::string>{"extract", "draw"});
}

TEST_CASE("a hitch records maxStepsPerFrame steps") {
  Fixture fixture(1);

  fixture.engine.setTimingEnabled(true);
  fixture.engine.frame(0.0);

  fixture.engine.frame(1.0);

  CHECK(fixture.engine.lastFrameRecord().steps().size() == 5);
}

TEST_CASE("a finished frame stays readable during the next one") {
  Fixture fixture(1);

  oly::ecs::World world;
  Engine engine(world);

  engine.insertFrameResource(Seen{&engine});
  engine.addSystem<&idle>(Update{}, "update");
  engine.addSystem<&readFinishedRecord>(Extract{}, "read");
  engine.setTimingEnabled(true);

  engine.frame(0.0);
  engine.frame(2.0 / 60);

  const size_t steps = engine.lastFrameRecord().steps().size();
  const uint64_t firstStepStart = engine.lastFrameRecord().steps()[0].startNanoseconds;

  engine.frame(5.0 / 60);

  CHECK(engine.frameResource<Seen>().steps == steps);
  CHECK(engine.frameResource<Seen>().firstStepStart == firstStepStart);

  CHECK(engine.lastFrameRecord().steps().size() == 3);
}

TEST_CASE("timing off records nothing") {
  Fixture fixture(1);

  fixture.engine.frame(0.0);
  fixture.engine.frame(3.0 / 60);

  CHECK(fixture.engine.lastFrameRecord().steps().empty());
  CHECK(fixture.engine.lastFrameRecord().frameSystems().empty());
  CHECK(fixture.engine.frameTiming().steps == 0);

  fixture.engine.setTimingEnabled(true);
  fixture.engine.frame(4.0 / 60);
  fixture.engine.frame(5.0 / 60);
  fixture.engine.frame(6.0 / 60);
  fixture.engine.setTimingEnabled(false);

  CHECK(fixture.engine.lastFrameRecord().steps().empty());
  CHECK(fixture.engine.lastFrameRecord().frameSystems().empty());
  CHECK(fixture.engine.frameTiming().steps == 0);
}

TEST_CASE("a warm timed frame allocates no more than an untimed one") {
  const size_t untimed = allocationsOfWarmFrames(false);

  const size_t timed = allocationsOfWarmFrames(true);

  CHECK(timed == untimed);
}
