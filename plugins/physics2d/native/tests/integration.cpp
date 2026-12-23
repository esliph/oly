#include <doctest/doctest.h>

#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/physics2d/plugin.hpp"
#include "oly/physics2d/schema.generated.hpp"

namespace {

  constexpr double FixedStep = 1.0 / 60;

  struct Fixture {
    oly::ecs::World world;
    oly::app::Engine engine{world};

    Fixture() {
      engine.declareEvent<oly::physics2d::ContactBegan>();
      engine.declareEvent<oly::physics2d::ContactEnded>();

      engine.installPlugin<oly::essentials2d::Plugin>();
      engine.installPlugin<oly::physics2d::Plugin>();

      engine.frame(0.0);
    }

    void step(uint32_t count) {
      for (uint32_t step = 1; step <= count; ++step) {
        engine.frame(step * FixedStep);
      }
    }
  };

}

TEST_CASE("a body moves by its velocity each step") {
  Fixture fixture;
  const oly::ecs::Entity entity = fixture.world.spawn(oly::essentials2d::Position{1.0f, 2.0f}, oly::physics2d::Body{60.0f, -120.0f});

  fixture.step(3);

  CHECK(fixture.world.get<oly::essentials2d::Position>(entity).x == doctest::Approx(4.0f));
  CHECK(fixture.world.get<oly::essentials2d::Position>(entity).y == doctest::Approx(-4.0f));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("an entity with no Body does not move") {
  Fixture fixture;
  const oly::ecs::Entity entity = fixture.world.spawn(oly::essentials2d::Position{1.0f, 2.0f});

  fixture.step(3);

  CHECK(fixture.world.get<oly::essentials2d::Position>(entity).x == doctest::Approx(1.0f));
  CHECK(fixture.world.get<oly::essentials2d::Position>(entity).y == doctest::Approx(2.0f));

  CHECK_INVARIANTS(fixture.world);
}
