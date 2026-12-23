#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "components.hpp"
#include "log.hpp"
#include "machines.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/state_context.hpp"

using oly::app::Engine;
using oly::app::EngineConfig;
using oly::app::Extract;
using oly::app::Rebuild;
using oly::app::RebuildDerived;
using oly::app::Render;
using oly::app::Res;
using oly::app::StepInfo;
using oly::app::Update;
using oly::app::UpdateAfter;

TEST_CASE("first frame records the time, runs no step and still renders") {
  oly::ecs::World world;
  Engine engine(world);

  Log& log = world.insertResource(Log());

  engine.addSystem<&recordName>(Update{}, "u");
  engine.addSystem<&recordName>(Extract{}, "r");

  engine.frame(10.0);
  engine.frame(10.0 + 1.0 / 60);

  CHECK(log.calls == std::vector<std::string>{"r", "u", "r"});

  CHECK_INVARIANTS(world);
}

TEST_CASE("frame at exact multiples of 1/60 runs one step per frame") {
  oly::ecs::World world;
  Engine engine(world);

  Log& log = world.insertResource(Log());

  engine.addSystem<&recordName>(Update{}, "u");
  engine.addSystem<&recordName>(Extract{}, "r");

  for (int frameIndex = 0; frameIndex <= 120; ++frameIndex) {
    engine.frame(frameIndex / 60.0);
  }

  CHECK(log.count("u") == 120);
  CHECK(log.count("r") == 121);

  CHECK_INVARIANTS(world);
}

TEST_CASE("fractions accumulate across frames") {
  oly::ecs::World world;
  Engine engine(world);

  Log& log = world.insertResource(Log());

  engine.addSystem<&recordName>(Update{}, "u");
  engine.addSystem<&recordName>(Extract{}, "r");

  engine.frame(0.0);

  engine.frame(0.5 / 60);
  engine.frame(1.0 / 60);

  CHECK(log.calls == std::vector<std::string>{"r", "r", "u", "r"});

  CHECK_INVARIANTS(world);
}

TEST_CASE("frame with a large jump runs at most maxStepsPerFrame steps") {
  oly::ecs::World world;
  Engine engine(world, EngineConfig{.fixedHz = 60.0, .maxStepsPerFrame = 5});

  Log& log = world.insertResource(Log());

  engine.addSystem<&recordName>(Update{}, "u");

  engine.frame(0.0);

  engine.frame(10.0);

  CHECK(log.count("u") == 5);

  CHECK_INVARIANTS(world);
}

TEST_CASE("steps beyond maxStepsPerFrame are discarded") {
  oly::ecs::World world;
  Engine engine(world, EngineConfig{.fixedHz = 60.0, .maxStepsPerFrame = 5});

  Log& log = world.insertResource(Log());

  engine.addSystem<&recordName>(Update{}, "u");

  engine.frame(0.0);
  engine.frame(10.0);

  engine.frame(10.0 + 1.0 / 60);

  CHECK(log.count("u") == 6);

  CHECK_INVARIANTS(world);
}

TEST_CASE("render receives the interpolation") {
  oly::ecs::World world;
  Engine engine(world);

  Log& log = world.insertResource(Log());

  engine.addSystem<&recordName>(Extract{}, "r");

  engine.frame(0.0);

  engine.frame(1.5 / 60);

  REQUIRE(!log.interpolations.empty());
  CHECK(log.interpolations.back() == doctest::Approx(0.5).epsilon(1e-6));

  CHECK_INVARIANTS(world);
}

namespace {

  struct FixedDelta {
    float value = 0;
  };

  void checkFixedDelta(Res<FixedDelta> fixedDelta, const StepInfo& step) {
    fixedDelta->value = step.fixedDeltaTime;
  }

}

TEST_CASE("time is the start of the step and fixedDeltaTime comes from fixedHz") {
  oly::ecs::World world;
  Engine engine(world, EngineConfig{.fixedHz = 50.0});

  Log& log = world.insertResource(Log());
  FixedDelta& fixedDelta = world.insertResource(FixedDelta());

  engine.addSystem<&recordName>(Update{}, "u");
  engine.addSystem<&checkFixedDelta>(UpdateAfter{}, "d");

  engine.frame(0.0);

  engine.frame(0.06);

  REQUIRE(log.times.size() == 3);
  CHECK(log.times[0] == doctest::Approx(0.0));
  CHECK(log.times[1] == doctest::Approx(0.02));
  CHECK(log.times[2] == doctest::Approx(0.04));

  CHECK(fixedDelta.value == 0.02f);

  CHECK(engine.time() == doctest::Approx(0.06));

  CHECK_INVARIANTS(world);
}

namespace {

  void recordEnter(oly::app::StateContext& context) {
    static_cast<Log*>(context.userData())->calls.push_back("enter");
  }

}

TEST_CASE("a rebuild system runs once, on the first frame, before any step and before the root machines start") {
  oly::ecs::World world;
  Engine engine(world);

  Log& log = world.insertResource(Log());

  engine.declareMachine(machines::game);
  engine.onEnter(machines::menu, "game.menu", recordEnter, &log);
  engine.addSystem<&recordName>(RebuildDerived{}, "rebuild");
  engine.addSystem<&recordName>(Update{}, "update");

  engine.frame(0.0);
  engine.frame(1.0 / 60);
  engine.frame(2.0 / 60);

  CHECK(log.calls == std::vector<std::string>{"rebuild", "enter", "update", "update"});

  CHECK_INVARIANTS(world);
}

TEST_CASE("a rebuild system runs on a hidden first frame") {
  oly::ecs::World world;
  Engine engine(world);

  Log& log = world.insertResource(Log());

  engine.declareMachine(machines::game);
  engine.onEnter(machines::menu, "game.menu", recordEnter, &log);
  engine.addSystem<&recordName>(RebuildDerived{}, "rebuild");

  engine.setHidden(true);

  engine.frame(0.0);

  CHECK(log.calls == std::vector<std::string>{"rebuild", "enter"});

  CHECK_INVARIANTS(world);
}

TEST_CASE("a phase of the rebuild schedule runs after RebuildDerived when it is ordered so") {
  struct Late {};

  oly::ecs::World world;
  Engine engine(world);

  Log& log = world.insertResource(Log());

  engine.addPhase<Late>(Rebuild{}).after<RebuildDerived>();
  engine.addSystem<&recordName>(Late{}, "late");
  engine.addSystem<&recordName>(RebuildDerived{}, "derived");

  engine.frame(0.0);

  CHECK(log.calls == std::vector<std::string>{"derived", "late"});

  CHECK_INVARIANTS(world);
}

TEST_CASE("reflection is empty until declared and is the declared table afterwards") {
  static constexpr oly::core::TypeDescriptor table[] = {{"tests::Wallet", 1, oly::core::DescriptorKind::Resource, 4, 4, false, {}, {}}};

  oly::ecs::World world;
  Engine engine(world);

  const bool emptyBefore = engine.reflection().empty();

  engine.declareReflection(table);

  CHECK(emptyBefore);
  CHECK(engine.reflection().data() == table);
  CHECK(engine.reflection().size() == 1);

  CHECK_INVARIANTS(world);
}
