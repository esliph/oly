#include <doctest/doctest.h>

#include "components.hpp"
#include "oly/app/engine.hpp"

using oly::app::Engine;
using oly::app::FrameRes;
using oly::app::Render;

namespace {

  struct Counter {
    int value = 0;
  };

  void countRender(FrameRes<Counter> counter) {
    ++counter->value;
  }

}

TEST_CASE("a frame resource is found by type and is not a World resource") {
  oly::ecs::World world;
  Engine engine(world);

  engine.insertFrameResource(Counter{3});

  CHECK(engine.frameResource<Counter>().value == 3);
  CHECK(engine.tryFrameResource<Counter>() != nullptr);
  CHECK(world.tryResource<Counter>() == nullptr);
}

TEST_CASE("an absent frame resource is not found") {
  oly::ecs::World world;
  Engine engine(world);

  CHECK(engine.tryFrameResource<Counter>() == nullptr);
}

TEST_CASE("a Render system reads and writes a frame resource") {
  oly::ecs::World world;
  Engine engine(world);

  Counter& counter = engine.insertFrameResource(Counter{});

  engine.addSystem<&countRender>(Render{}, "countRender");

  engine.frame(0.0);
  engine.frame(1.0 / 60);
  engine.frame(2.0 / 60);
  engine.frame(3.0 / 60);

  CHECK(counter.value == 4);
}
