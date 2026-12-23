#include <doctest/doctest.h>

#include <stdexcept>
#include <string>
#include <vector>

#include "components.hpp"
#include "machines.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/state_context.hpp"
#include "oly/core/type_name.hpp"
#include "oly/ecs/component.hpp"
#include "oly/ecs/resource.hpp"

using oly::app::Engine;
using oly::app::EngineConfig;
using oly::app::Events;
using oly::app::Extract;
using oly::app::Query;
using oly::app::RebuildDerived;
using oly::app::Render;
using oly::app::Res;
using oly::app::SystemInfo;
using oly::app::Update;

namespace {

  struct Health {
    int value;
  };

  struct Score {
    int value = 0;
  };

  struct Ping {
    int value;
  };

  std::vector<std::string> trace;

  void record(const SystemInfo& self) {
    trace.emplace_back(self.name);
  }

  void recordEntry(oly::app::StateContext&) {
    trace.emplace_back("enterMenu");
  }

  void readScore(const SystemInfo& self, Res<const Score>) {
    trace.emplace_back(self.name);
  }

  void announce(const SystemInfo& self, Events<Ping>) {
    trace.emplace_back(self.name);
  }

  void heal(const SystemInfo& self, Query<Health>) {
    trace.emplace_back(self.name);
  }

  // The text of the exception that left the frame, or "none".
  std::string errorOfFrame(Engine& engine, double nowSeconds) {
    try {
      engine.frame(nowSeconds);
    } catch (const std::runtime_error& error) {
      return error.what();
    }

    return "none";
  }

  struct Fixture {
    oly::ecs::World world;
    Engine engine;

    explicit Fixture(const EngineConfig& config = {})
      : engine(world, config) {
      trace.clear();

      engine.declareMachine(machines::game);
      engine.onEnter(machines::menu, "enterMenu", &recordEntry);
      engine.addSystem<&record>(RebuildDerived{}, "rebuild");
      engine.addSystem<&record>(Update{}, "step");
      engine.addSystem<&record>(Extract{}, "extract");
      engine.addSystem<&record>(Render{}, "render");
    }
  };

}

TEST_CASE("a complete registration runs every schedule") {
  Fixture fixture;

  fixture.world.insertResource(Score{});
  fixture.engine.declareEvent<Ping>("Ping");
  fixture.engine.addSystem<&readScore>(Update{}, "needy");
  fixture.engine.addSystem<&announce>(Update{}, "announcer");
  fixture.engine.addSystem<&heal>(Update{}, "healA");
  fixture.engine.addSystem<&heal>(Update{}, "healB").after("healA");

  const std::string firstError = errorOfFrame(fixture.engine, 0.0);
  const std::string secondError = errorOfFrame(fixture.engine, 1.0 / 60);

  CHECK(firstError == "none");
  CHECK(secondError == "none");
  CHECK(trace == std::vector<std::string>{"rebuild", "enterMenu", "extract", "render", "announcer", "healA", "healB", "needy", "step", "extract", "render"});

  CHECK_INVARIANTS(fixture.world);
}

// With asserts on, the first frame stops the process (contract_death). A web build compiles the Engine without exceptions.
#if !OLY_ENABLE_ASSERTS && !defined(__EMSCRIPTEN__)
TEST_CASE("a missing resource fails every frame and no system runs") {
  Fixture fixture;

  fixture.engine.addSystem<&readScore>(Update{}, "needy");

  const std::string expected = "frame: system \"needy\" needs resource \"" + std::string(oly::ecs::resourceName(oly::ecs::resourceId<Score>())) + "\", which is not inserted";

  const std::string firstError = errorOfFrame(fixture.engine, 0.0);
  const std::string secondError = errorOfFrame(fixture.engine, 1.0 / 60);

  CHECK(firstError == expected);
  CHECK(secondError == expected);
  CHECK(trace.empty());

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("an undeclared event fails every frame and no system runs") {
  Fixture fixture;

  fixture.engine.addSystem<&announce>(Update{}, "announcer");

  const std::string expected = "frame: system \"announcer\" emits event \"" + std::string(oly::core::typeName<Ping>()) + "\", which is not declared";

  const std::string firstError = errorOfFrame(fixture.engine, 0.0);
  const std::string secondError = errorOfFrame(fixture.engine, 1.0 / 60);

  CHECK(firstError == expected);
  CHECK(secondError == expected);
  CHECK(trace.empty());

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("an unordered conflict fails every frame and no system runs") {
  Fixture fixture(EngineConfig{.threadCount = 4});

  fixture.engine.addSystem<&heal>(Update{}, "healA");
  fixture.engine.addSystem<&heal>(Update{}, "healB");

  const std::string expected = "frame: systems \"healA\" and \"healB\" of phase \"oly::app::Update\" have no order and both access component \"" + std::string(oly::ecs::typeInfo(oly::ecs::componentId<Health>()).name) + "\" (healA writes, healB writes)";

  const std::string firstError = errorOfFrame(fixture.engine, 0.0);
  const std::string secondError = errorOfFrame(fixture.engine, 1.0 / 60);

  CHECK(firstError == expected);
  CHECK(secondError == expected);
  CHECK(trace.empty());

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("the exception of a failed registration has one line per problem") {
  Fixture fixture;

  fixture.engine.addSystem<&readScore>(Update{}, "needy");
  fixture.engine.addSystem<&announce>(Update{}, "announcer");

  const std::string error = errorOfFrame(fixture.engine, 0.0);

  CHECK(error.starts_with("frame: system \"needy\" needs resource"));
  CHECK(error.contains("\nframe: system \"announcer\" emits event"));
}

TEST_CASE("a failed registration is not retried after its cause is fixed") {
  Fixture fixture;

  fixture.engine.addSystem<&readScore>(Update{}, "needy");

  const std::string firstError = errorOfFrame(fixture.engine, 0.0);

  fixture.world.insertResource(Score{});

  const std::string secondError = errorOfFrame(fixture.engine, 1.0 / 60);

  CHECK(firstError != "none");
  CHECK(secondError == firstError);
  CHECK_FALSE(fixture.engine.registrationClosed());
  CHECK(trace.empty());
}

TEST_CASE("a hidden Engine fails its frames too") {
  Fixture fixture;

  fixture.engine.addSystem<&readScore>(Update{}, "needy");
  fixture.engine.setHidden(true);

  const std::string firstError = errorOfFrame(fixture.engine, 0.0);
  const std::string secondError = errorOfFrame(fixture.engine, 1.0 / 60);

  CHECK(firstError != "none");
  CHECK(secondError == firstError);
}

TEST_CASE("a pipelined Engine launches no step after a failed registration") {
  Fixture fixture(EngineConfig{.threadCount = 4, .pipelined = true});

  fixture.engine.addSystem<&readScore>(Update{}, "needy");

  const std::string firstError = errorOfFrame(fixture.engine, 0.0);
  const std::string secondError = errorOfFrame(fixture.engine, 1.0);
  const std::string thirdError = errorOfFrame(fixture.engine, 2.0);

  fixture.engine.waitForSimulation();

  CHECK(firstError != "none");
  CHECK(secondError == firstError);
  CHECK(thirdError == firstError);
  CHECK(fixture.engine.time() == 0.0);
  CHECK(trace.empty());
}

TEST_CASE("the calls between frames stay valid after a failed registration") {
  for (const bool pipelined : {false, true}) {
    CAPTURE(pipelined);

    Fixture fixture(EngineConfig{.pipelined = pipelined});

    fixture.engine.setTimingEnabled(true);
    fixture.engine.addSystem<&readScore>(Update{}, "needy");

    const std::string firstError = errorOfFrame(fixture.engine, 0.0);

    fixture.engine.waitForSimulation();
    fixture.engine.setTimingEnabled(false);
    fixture.engine.setTimingEnabled(true);
    fixture.engine.requestState(machines::playing);
    fixture.engine.setHidden(true);

    CHECK(firstError != "none");
    CHECK(fixture.engine.systemTimings().empty());
    CHECK(fixture.engine.flushTimings().empty());
    CHECK(fixture.engine.state(machines::game).index == oly::app::NoStateIndex);

    CHECK_INVARIANTS(fixture.world);
  }
}
#endif
