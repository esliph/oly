#include <doctest/doctest.h>

#include <span>
#include <string>
#include <vector>

#include "components.hpp"
#include "log.hpp"
#include "machines.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/parallel.hpp"

using oly::app::Engine;
using oly::app::Extract;
using oly::app::FlushTiming;
using oly::app::Render;
using oly::app::SystemTiming;
using oly::app::Update;
using oly::app::UpdateBefore;

namespace {

  void idleRender(const oly::app::StepInfo&) {}

  struct Fixture {
    oly::ecs::World world;
    Engine engine{world};
    Log& log = world.insertResource(Log());
    double now = 0.0;

    void step() {
      now += 1.0 / 60;
      engine.frame(now);
    }
  };

  std::vector<std::string> namesOf(std::span<const SystemTiming> timings) {
    std::vector<std::string> names;

    for (const SystemTiming& timing : timings) {
      names.emplace_back(timing.name);
    }

    return names;
  }

  // Short names fit in std::string's inline buffer, so they move with the entries when the system vectors grow. Each
  // system runs after the previous one: they all write the Log, and the numbers do not sort as names.
  std::vector<std::string> addNumberedSystems(Fixture& fixture, int count) {
    std::vector<std::string> names;

    for (int index = 0; index < count; ++index) {
      names.push_back("s" + std::to_string(index));

      auto registration = fixture.engine.addSystem<&recordName>(Update{}, names.back());

      if (index > 0) {
        registration.after(names[index - 1]);
      }
    }

    return names;
  }

}

TEST_CASE("timing off: a frame records no system and no flush") {
  Fixture fixture;

  fixture.engine.addSystem<&recordName>(Update{}, "update");
  fixture.engine.frame(0.0);

  fixture.step();

  CHECK(fixture.engine.systemTimings().empty());
  CHECK(fixture.engine.flushTimings().empty());

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("timing on: one entry per system, in dispatch order, with its id and phase") {
  Fixture fixture;
  const auto last = fixture.engine.addSystem<&recordName>(Update{}, "last").after("update").id();
  const auto update = fixture.engine.addSystem<&recordName>(Update{}, "update").id();
  const auto before = fixture.engine.addSystem<&recordName>(UpdateBefore{}, "before").id();
  const auto extract = fixture.engine.addSystem<&recordName>(Extract{}, "extract").id();

  fixture.engine.setTimingEnabled(true);
  fixture.engine.frame(0.0);

  fixture.step();

  const std::span<const SystemTiming> timings = fixture.engine.systemTimings();

  REQUIRE(timings.size() == 4);
  CHECK(namesOf(timings) == std::vector<std::string>{"before", "update", "last", "extract"});
  CHECK(timings[0].system == before);
  CHECK(timings[0].phase == fixture.engine.phaseId<oly::app::UpdateBefore>());
  CHECK(timings[1].system == update);
  CHECK(timings[2].system == last);
  CHECK(timings[2].phase == fixture.engine.phaseId<oly::app::Update>());
  CHECK(timings[3].system == extract);
  CHECK(timings[3].phase == fixture.engine.phaseId<oly::app::Extract>());
  CHECK(timings[0].ran);
  CHECK(timings[1].ran);
  CHECK(timings[2].ran);
  CHECK(timings[3].ran);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a system skipped by the pause or by its states has ran false and 0 ns") {
  Fixture fixture;

  fixture.engine.declareMachine(machines::game);

  const auto playing = machines::playing;

  fixture.engine.addSystem<&recordName>(Update{}, "gameplay");
  fixture.engine.addSystem<&recordName>(Update{}, "paused").after("gameplay").whilePaused();
  fixture.engine.addSystem<&recordName>(Update{}, "restricted").after("paused").whilePaused().inStates({playing});
  fixture.engine.setTimingEnabled(true);
  fixture.engine.frame(0.0);
  fixture.engine.pause();

  fixture.step();

  const std::span<const SystemTiming> timings = fixture.engine.systemTimings();

  REQUIRE(timings.size() == 3);
  CHECK_FALSE(timings[0].ran);
  CHECK(timings[0].nanoseconds == 0);
  CHECK(timings[1].ran);
  CHECK_FALSE(timings[2].ran);
  CHECK(timings[2].nanoseconds == 0);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("each gameplay phase, Extract, Render and RebuildDerived has its flush entry, in run order") {
  Fixture fixture;

  fixture.engine.setTimingEnabled(true);
  fixture.engine.frame(0.0);

  fixture.step();

  const std::span<const FlushTiming> flushes = fixture.engine.flushTimings();

  REQUIRE(flushes.size() == 7);
  CHECK(flushes[0].phase == fixture.engine.phaseId<oly::app::RebuildDerived>());
  CHECK(flushes[1].phase == fixture.engine.phaseId<oly::app::UpdateBefore>());
  CHECK(flushes[2].phase == fixture.engine.phaseId<oly::app::Update>());
  CHECK(flushes[3].phase == fixture.engine.phaseId<oly::app::UpdateAfter>());
  CHECK(flushes[4].phase == fixture.engine.phaseId<oly::app::ExtractBefore>());
  CHECK(flushes[5].phase == fixture.engine.phaseId<oly::app::Extract>());
  CHECK(flushes[6].phase == fixture.engine.phaseId<oly::app::Render>());

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a flush lies after its phase's systems and before the next phase") {
  Fixture fixture;

  fixture.engine.addSystem<&recordName>(UpdateBefore{}, "before");
  fixture.engine.addSystem<&recordName>(Update{}, "update");
  fixture.engine.setTimingEnabled(true);
  fixture.engine.frame(0.0);

  fixture.step();

  const std::span<const SystemTiming> timings = fixture.engine.systemTimings();
  const std::span<const FlushTiming> flushes = fixture.engine.flushTimings();

  REQUIRE(timings.size() == 2);
  REQUIRE(flushes.size() == 7);

  for (const FlushTiming& flush : flushes.subspan(1, 3)) {
    CHECK(flush.endNanoseconds >= flush.startNanoseconds);
    CHECK(flush.nanoseconds == flush.endNanoseconds - flush.startNanoseconds);

    for (const SystemTiming& timing : timings) {
      if (timing.phase == flush.phase) {
        CHECK(flush.startNanoseconds >= timing.endNanoseconds);
      }
    }
  }

  CHECK(flushes[1].endNanoseconds <= timings[1].startNanoseconds);
}

TEST_CASE("a render phase records an empty flush at its end") {
  Fixture fixture;

  fixture.engine.addSystem<&idleRender>(Render{}, "draw");
  fixture.engine.setTimingEnabled(true);
  fixture.engine.frame(0.0);

  fixture.step();

  const std::span<const SystemTiming> timings = fixture.engine.systemTimings();
  const FlushTiming flush = fixture.engine.flushTimings().back();

  REQUIRE(timings.size() == 1);
  REQUIRE(flush.phase == fixture.engine.phaseId<oly::app::Render>());
  CHECK(flush.startNanoseconds == flush.endNanoseconds);
  CHECK(flush.startNanoseconds > 0);
  CHECK(flush.startNanoseconds >= timings[0].endNanoseconds);
}

TEST_CASE("a frame with no fixed step keeps the record of the last step") {
  Fixture fixture;

  fixture.engine.addSystem<&recordName>(Update{}, "update");
  fixture.engine.setTimingEnabled(true);
  fixture.engine.frame(0.0);
  fixture.step();

  fixture.engine.frame(fixture.now);

  CHECK(fixture.log.count("update") == 1);
  CHECK(fixture.engine.systemTimings()[0].ran);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("systems added while timing is on are recorded with their names") {
  Fixture fixture;

  fixture.engine.setTimingEnabled(true);

  const std::vector<std::string> expected = addNumberedSystems(fixture, 40);

  fixture.engine.frame(0.0);

  fixture.step();

  CHECK(namesOf(fixture.engine.systemTimings()) == expected);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("turning timing off empties the record") {
  Fixture fixture;

  fixture.engine.addSystem<&recordName>(Update{}, "update");
  fixture.engine.setTimingEnabled(true);
  fixture.engine.frame(0.0);
  fixture.step();

  fixture.engine.setTimingEnabled(false);

  CHECK_FALSE(fixture.engine.timingEnabled());
  CHECK(fixture.engine.systemTimings().empty());
  CHECK(fixture.engine.flushTimings().empty());

  CHECK_INVARIANTS(fixture.world);
}

// The web build has no threads: its pool takes only a threadCount of 1, so these cases run on native only.
#if !defined(__EMSCRIPTEN__)
namespace {

  void sumBlocks(oly::app::Query<const A> query) {
    query.eachBlockParallel([](oly::app::BlockContext<oly::app::NoOutput>&, std::span<const A> values) {
      volatile uint64_t sink = 0;

      for (const A& value : values) {
        sink = sink + value.value;
      }
    });
  }

  struct ThreadedFixture {
    oly::ecs::World world;
    Engine engine;
    double now = 0.0;

    ThreadedFixture()
      : engine(world, threads()) {
      for (uint64_t index = 0; index < oly::app::ParallelBlockRows * 8; ++index) {
        world.spawn(A{index});
      }
    }

    static oly::app::EngineConfig threads() {
      oly::app::EngineConfig config;
      config.threadCount = 4;

      return config;
    }

    void step() {
      now += 1.0 / 60;
      engine.frame(now);
    }

    const SystemTiming& timingOf(oly::app::SystemId system) const {
      for (const SystemTiming& timing : engine.systemTimings()) {
        if (timing.system == system) {
          return timing;
        }
      }

      FAIL("no timing for the system");

      return engine.systemTimings().front();
    }
  };

}

TEST_CASE("timing on: a system with a parallel query records its span, its thread and one record per thread that took blocks") {
  ThreadedFixture fixture;
  const auto parallel = fixture.engine.addSystem<&sumBlocks>(Update{}, "parallel").id();

  fixture.engine.setTimingEnabled(true);
  fixture.engine.frame(0.0);

  fixture.step();

  const SystemTiming& timing = fixture.timingOf(parallel);
  const std::span<const oly::app::BlockTiming> blocks = fixture.engine.blockTimings(parallel);

  CHECK(timing.ran);
  CHECK(timing.blocks == 8);
  CHECK(timing.startNanoseconds <= timing.endNanoseconds);
  CHECK(timing.nanoseconds == timing.endNanoseconds - timing.startNanoseconds);
  CHECK(timing.thread < 4);
  REQUIRE_FALSE(blocks.empty());

  uint32_t total = 0;
  std::vector<uint32_t> threads;

  for (const oly::app::BlockTiming& block : blocks) {
    CHECK(block.thread < 4);
    CHECK(block.startNanoseconds <= block.endNanoseconds);
    CHECK(block.blocks > 0);

    for (const uint32_t other : threads) {
      CHECK(other != block.thread);
    }

    threads.push_back(block.thread);
    total += block.blocks;
  }

  CHECK(total == 8);
  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("timing on: a system with no parallel query has no blocks and no block records") {
  ThreadedFixture fixture;
  const auto plain = fixture.engine.addSystem<&recordName>(Update{}, "plain").id();

  fixture.world.insertResource(Log());
  fixture.engine.setTimingEnabled(true);
  fixture.engine.frame(0.0);

  fixture.step();

  CHECK(fixture.timingOf(plain).ran);
  CHECK(fixture.timingOf(plain).blocks == 0);
  CHECK(fixture.engine.blockTimings(plain).empty());
}

TEST_CASE("timing off: there are no block records") {
  ThreadedFixture fixture;
  const auto parallel = fixture.engine.addSystem<&sumBlocks>(Update{}, "parallel").id();

  fixture.engine.frame(0.0);

  fixture.step();

  CHECK(fixture.engine.blockTimings(parallel).empty());
}

#endif

namespace {

  void idleStep(const oly::app::StepInfo&) {}

}

TEST_CASE("frameTiming holds the bounds of the last frame, and zeros while timing is off") {
  Fixture fixture;

  fixture.engine.addSystem<&idleStep>(Update{}, "idle");
  fixture.engine.setTimingEnabled(true);

  fixture.step();
  fixture.step();

  const oly::app::FrameTiming timing = fixture.engine.frameTiming();

  CHECK(timing.steps == 1);
  CHECK(timing.stepsEndNanoseconds >= timing.stepsStartNanoseconds);
  CHECK(timing.extractStartNanoseconds >= timing.stepsEndNanoseconds);
  CHECK(timing.extractEndNanoseconds >= timing.extractStartNanoseconds);
  CHECK(timing.renderStartNanoseconds >= timing.extractEndNanoseconds);
  CHECK(timing.renderEndNanoseconds >= timing.renderStartNanoseconds);

  fixture.engine.setTimingEnabled(false);

  CHECK(fixture.engine.frameTiming().steps == 0);
  CHECK(fixture.engine.frameTiming().renderEndNanoseconds == 0);
}
