#include <cmath>
#include <cstdint>
#include <cstdio>

#include "oly/app/engine.hpp"
#include "oly/camera2d/plugin.hpp"
#include "oly/camera2d/schema.generated.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/input/physical_button.hpp"
#include "oly/physics2d/plugin.hpp"
#include "oly/physics2d/schema.generated.hpp"
#include "railgun/plugin.hpp"
#include "railgun/schema.generated.hpp"

namespace {

  constexpr double FixedStep = 1.0 / 60;

  int failures = 0;

  void check(bool condition, const char* description) {
    if (!condition) {
      std::fprintf(stderr, "FAIL %s\n", description);
      ++failures;
    }
  }

  struct Fixture {
    oly::ecs::World world;
    oly::app::Engine engine{world};
    uint32_t steps = 0;

    Fixture() {
      engine.installPlugin<oly::essentials2d::Plugin>();
      engine.installPlugin<oly::physics2d::Plugin>();
      engine.installPlugin<oly::camera2d::Plugin>();
      engine.installPlugin<railgun::Plugin>();

      engine.declareAction(oly::camera2d::pan.id);
      engine.declareAction(oly::camera2d::zoomIn.id);
      engine.declareAction(oly::camera2d::zoomOut.id);
      engine.declareAction(railgun::fire.id);

      engine.actions().bind(railgun::fire, oly::input::Key::Space);

      engine.frame(0.0);
    }

    void step(uint32_t count) {
      for (uint32_t index = 0; index < count; ++index) {
        engine.frame(++steps * FixedStep);
        check(oly::ecs::checkInvariants(world).has_value(), "the World keeps its invariants after a step");
      }
    }

    uint32_t slugCount() {
      uint32_t count = 0;

      world.query<const railgun::Body>().each([&](const railgun::Body&) {
        ++count;
      });

      return count;
    }
  };

  void pressingFireSpawnsOneSlugAtTheCameraCentre() {
    Fixture fixture;

    fixture.world.resource<oly::camera2d::Camera>() = oly::camera2d::Camera{10.0f, -5.0f, 1.0f};
    fixture.engine.actions().buttonDown(oly::input::Key::Space);

    fixture.step(1);

    check(fixture.slugCount() == 1, "fire: a press spawns one slug");

    fixture.world.query<const oly::essentials2d::Position, const oly::physics2d::Body, const railgun::Body>().each([&](const oly::essentials2d::Position& position, const oly::physics2d::Body& body, const railgun::Body& slug) {
      check(position.x == 10.0f && position.y == -5.0f, "fire: the slug starts at the camera centre");
      check(body.velocityX == railgun::SlugSpeed && body.velocityY == 0.0f, "fire: the slug flies along x at SlugSpeed");
      check(slug.life == railgun::SlugLife, "fire: the slug starts with SlugLife");
    });
  }

  void holdingFireSpawnsOnlyOnThePress() {
    Fixture fixture;

    fixture.engine.actions().buttonDown(oly::input::Key::Space);

    fixture.step(5);

    check(fixture.slugCount() == 1, "fire: holding the button spawns one slug, not one per step");
  }

  void physicsMovesTheSlug() {
    Fixture fixture;

    fixture.engine.actions().buttonDown(oly::input::Key::Space);

    fixture.step(4);

    fixture.world.query<const oly::essentials2d::Position, const railgun::Body>().each([&](const oly::essentials2d::Position& position, const railgun::Body&) {
      const float expected = railgun::SlugSpeed * static_cast<float>(FixedStep) * 3.0f;

      check(std::fabs(position.x - expected) < 0.001f, "physics2d integrates the slug by SlugSpeed each step");
    });
  }

  void aSlugExpiresAfterSlugLife() {
    Fixture fixture;

    fixture.engine.actions().buttonDown(oly::input::Key::Space);

    fixture.step(1);
    fixture.engine.actions().buttonUp(oly::input::Key::Space);
    fixture.step(static_cast<uint32_t>(railgun::SlugLife / FixedStep) - 5);

    check(fixture.slugCount() == 1, "expireSlugs: the slug is alive before SlugLife");

    fixture.step(10);

    check(fixture.slugCount() == 0, "expireSlugs: the slug is destroyed once SlugLife has passed");
  }

}

int main() {
  pressingFireSpawnsOneSlugAtTheCameraCentre();
  holdingFireSpawnsOnlyOnThePress();
  physicsMovesTheSlug();
  aSlugExpiresAfterSlugLife();

  return failures == 0 ? 0 : 1;
}
