#include <doctest/doctest.h>

#include <cmath>
#include <vector>

#include "collision_fixture.hpp"
#include "components.hpp"
#include "drive.hpp"
#include "oly/ecs/diagnostics.hpp"

namespace {

  using oly::ecs::Entity;
  using oly::physics2d::Body;

  constexpr float Slop = 0.01f;
  constexpr float TileHalfSize = 2.0f;
  constexpr float TileSpacing = 4.0f;
  constexpr int TileCount = 40;
  constexpr int SlideSteps = 60;

  void addDriveSystem(oly::app::Engine& engine) {
    engine.addSystem<&applyDrive>(oly::app::Update{}, "test.applyDrive");
  }

  void checkSlidesOverTiles(bool circle, float direction, float rowStart) {
    CollisionFixture fixture(1, addDriveSystem);

    for (int tile = 0; tile < TileCount; ++tile) {
      fixture.spawnBox(rowStart + TileSpacing * static_cast<float>(tile), -TileHalfSize, TileHalfSize, TileHalfSize);
    }

    const float startX = rowStart + TileSpacing * static_cast<float>(TileCount - 1) / 2 + direction * 0.3f;
    const Entity body = circle ? fixture.spawnCircle(startX, 1.0f, 1.0f) : fixture.spawnBox(startX, 1.0f, 1.0f, 1.0f);

    fixture.addBody(body, 0.0f, 0.0f);
    fixture.world.add(body, Drive{direction * 60.0f, -30.0f});

    for (int step = 0; step < SlideSteps; ++step) {
      fixture.step();

      CHECK(fixture.velocity(body).velocityX == direction * 60.0f);
      CHECK(fixture.velocity(body).velocityY == 0.0f);

      CHECK(fixture.position(body).y >= 1.0f - Slop - 1e-3f);
      CHECK(fixture.position(body).y <= 1.0f);
    }

    CHECK((fixture.position(body).x - startX) * direction == doctest::Approx(60.0f).epsilon(0.05 / 60.0));

    CHECK_INVARIANTS(fixture.world);
  }

}

TEST_CASE("a body pressed on a wall keeps one contact") {
  CollisionFixture fixture(1, addDriveSystem);

  fixture.spawnBox(0.0f, 0.0f, 1.0f, 10.0f);

  const Entity body = fixture.spawnCircle(2.5f, 0.0f, 1.0f);

  fixture.addBody(body, 0.0f, 0.0f);
  fixture.world.add(body, Drive{-60.0f, 0.0f});

  fixture.step(120);

  CHECK(fixture.began.size() == 1);
  CHECK(fixture.ended.empty());

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a body slides over aligned tiles without losing speed") {
  for (const bool circle : {true, false}) {
    for (const float direction : {1.0f, -1.0f}) {
      for (const float rowStart : {0.0f, 4096.0f}) {
        CAPTURE(circle);
        CAPTURE(direction);
        CAPTURE(rowStart);

        checkSlidesOverTiles(circle, direction, rowStart);
      }
    }
  }
}

TEST_CASE("a crowd does not push a body into a wall it touches") {
  CollisionFixture fixture(1, addDriveSystem);

  fixture.spawnBox(-9.0f, 0.0f, 10.0f, 10.0f);

  const Entity first = fixture.spawnCircle(2.0f - Slop, 0.0f, 1.0f);

  fixture.addBody(first, 0.0f, 0.0f);

  for (int index = 1; index <= 8; ++index) {
    const Entity follower = fixture.spawnCircle(2.0f - Slop + 1.9f * static_cast<float>(index), 0.0f, 1.0f);

    fixture.addBody(follower, 0.0f, 0.0f);
    fixture.world.add(follower, Drive{-60.0f, 0.0f});
  }

  for (int step = 0; step < 120; ++step) {
    fixture.step();

    CHECK(fixture.position(first).x >= 2.0f - Slop - 1e-3f);
  }

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a body pushed into a wall it did not touch is out after the next step") {
  CollisionFixture fixture;

  fixture.spawnBox(-9.0f, 0.0f, 10.0f, 10.0f);

  const Entity target = fixture.spawnCircle(2.5f, 0.0f, 1.0f);
  const Entity pusher = fixture.spawnCircle(2.6f, 0.0f, 1.0f);

  fixture.addBody(target, 0.0f, 0.0f);
  fixture.addBody(pusher, 0.0f, 0.0f);

  fixture.step();

  CHECK(fixture.position(target).x < 2.0f - Slop);

  fixture.step();

  CHECK(fixture.position(target).x >= 2.0f - Slop - 1e-3f);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a body squeezed between two walls stays bounded") {
  CollisionFixture fixture;

  fixture.spawnBox(-10.5f, 0.0f, 10.0f, 10.0f);
  fixture.spawnBox(10.5f, 0.0f, 10.0f, 10.0f);

  const Entity body = fixture.spawnCircle(0.0f, 0.0f, 1.0f);

  fixture.addBody(body, 0.0f, 0.0f);

  for (int step = 0; step < 120; ++step) {
    fixture.step();

    CHECK(std::isfinite(fixture.position(body).x));
    CHECK(fixture.position(body).x >= -1.0f);
    CHECK(fixture.position(body).x <= 1.0f);
    CHECK(fixture.position(body).y == 0.0f);
  }

  CHECK_INVARIANTS(fixture.world);
}
