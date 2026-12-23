#include <doctest/doctest.h>

#include <cstdint>

#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/app/plugin_configs.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/tuning/plugin.hpp"

using oly::app::Engine;
using oly::app::FrameRes;
using oly::app::Render;
using oly::app::Res;
using oly::app::Update;

namespace {

  void raiseGain(FrameRes<oly::tuning::FrameSettings> settings) {
    settings->gain = 2.0f;
  }

  void raiseStep(Res<oly::tuning::SimulationSettings> settings) {
    settings->step = 5;
  }

  void runFrames(Engine& engine, uint32_t count) {
    double now = 0.0;

    for (uint32_t frame = 0; frame < count; ++frame) {
      engine.frame(now);
      now += 1.0 / 60;
    }
  }

}

TEST_CASE("a config set for tuning reaches the plugin") {
  oly::ecs::World world;
  Engine engine(world);

  oly::app::PluginConfigs configs;

  configs.set<oly::tuning::Plugin>({.slots = 3});

  oly::app::setUpGame(engine, std::move(configs));

  CHECK(engine.plugin<oly::tuning::Plugin>().slots() == 3);
}

TEST_CASE("tuning without a config gets the defaults") {
  oly::ecs::World world;
  Engine engine(world);

  oly::app::setUpGame(engine);

  CHECK(engine.plugin<oly::tuning::Plugin>().slots() == 8);
  CHECK(engine.frameResource<oly::tuning::FrameSettings>().gain == 1.0f);
  CHECK(world.resource<oly::tuning::SimulationSettings>().step == 1);
}

TEST_CASE("a render system changes the frame-side settings") {
  oly::ecs::World world;
  Engine engine(world);

  oly::app::setUpGame(engine);
  engine.addSystem<&raiseGain>(Render{}, "raiseGain").after("tuning.applyGain");

  runFrames(engine, 2);

  CHECK(engine.frameResource<oly::tuning::AppliedGain>().value == 2.0f);
}

TEST_CASE("a step system changes the simulation-side settings") {
  oly::ecs::World world;
  Engine engine(world);

  oly::app::setUpGame(engine);
  engine.addSystem<&raiseStep>(Update{}, "raiseStep").before("tuning.addStep");

  double now = 0.0;

  const auto frame = [&] {
    engine.frame(now);
    now += 1.0 / 60;
  };

  const oly::tuning::Total& total = world.resource<oly::tuning::Total>();

  while (total.value == 0) {
    frame();
    REQUIRE(now < 1.0);
  }

  const int32_t before = total.value;

  frame();

  CHECK(total.value - before == 5);
}
