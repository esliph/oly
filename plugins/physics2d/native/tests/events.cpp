#include <doctest/doctest.h>

#include "collision_fixture.hpp"
#include "components.hpp"
#include "oly/ecs/diagnostics.hpp"

namespace {

  using oly::physics2d::Body;

  uint64_t keyOf(oly::ecs::Entity entity) {
    return (uint64_t(entity.index) << 32) | entity.generation;
  }

  oly::ecs::Entity spawnMover(CollisionFixture& fixture, float x, Body body) {
    const oly::ecs::Entity entity = fixture.spawnCircle(x, 0.0f, 1.0f);

    fixture.world.add(entity, Body{body});

    return entity;
  }

}

TEST_CASE("ContactBegan once when two bodies meet, nothing while they rest") {
  CollisionFixture fixture;
  const oly::ecs::Entity mover = spawnMover(fixture, -2.5f, Body{60.0f, 0.0f});
  const oly::ecs::Entity target = fixture.spawnCircle(0.0f, 0.0f, 1.0f);

  fixture.step();

  REQUIRE(fixture.began.size() == 1);
  CHECK(fixture.ended.empty());

  CHECK(fixture.began[0].first == (keyOf(mover) < keyOf(target) ? mover : target));
  CHECK(fixture.began[0].second == (keyOf(mover) < keyOf(target) ? target : mover));

  fixture.world.get<Body>(mover) = Body{0.0f, 0.0f};
  fixture.step(10);

  CHECK(fixture.began.size() == 1);
  CHECK(fixture.ended.empty());

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("ContactEnded once when they part") {
  CollisionFixture fixture;
  const oly::ecs::Entity mover = spawnMover(fixture, -1.0f, Body{0.0f, 0.0f});

  fixture.spawnCircle(0.0f, 0.0f, 1.0f);
  fixture.step();

  REQUIRE(fixture.began.size() == 1);

  fixture.world.get<Body>(mover) = Body{-600.0f, 0.0f};
  fixture.step();

  CHECK(fixture.ended.size() == 1);

  fixture.step(5);

  CHECK(fixture.ended.size() == 1);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a collider destroyed while touching ends its contact on the next step") {
  CollisionFixture fixture;

  fixture.spawnCircle(0.0f, 0.0f, 1.0f);

  const oly::ecs::Entity second = fixture.spawnCircle(0.5f, 0.0f, 1.0f);

  fixture.step();

  fixture.world.destroy(second);
  fixture.step();

  REQUIRE(fixture.ended.size() == 1);
  CHECK((fixture.ended[0].first == second || fixture.ended[0].second == second));

  CHECK_FALSE(fixture.world.isAlive(second));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("removing the Collider while touching ends the contact") {
  CollisionFixture fixture;

  fixture.spawnCircle(0.0f, 0.0f, 1.0f);

  const oly::ecs::Entity second = fixture.spawnCircle(0.5f, 0.0f, 1.0f);

  fixture.step();

  fixture.world.remove<oly::physics2d::Collider>(second);
  fixture.step();

  CHECK(fixture.ended.size() == 1);
  CHECK(fixture.contacts().pairs().empty());

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a recycled index is a new contact, not the old one") {
  CollisionFixture fixture;
  const oly::ecs::Entity first = fixture.spawnCircle(0.0f, 0.0f, 1.0f);
  const oly::ecs::Entity second = fixture.spawnCircle(0.5f, 0.0f, 1.0f);

  fixture.step();

  fixture.world.destroy(second);

  const oly::ecs::Entity recycled = fixture.spawnCircle(0.5f, 0.0f, 1.0f);

  REQUIRE(recycled.index == second.index);
  REQUIRE(recycled.generation != second.generation);

  fixture.step();

  REQUIRE(fixture.ended.size() == 1);
  CHECK((fixture.ended[0].first == second || fixture.ended[0].second == second));

  REQUIRE(fixture.began.size() == 2);
  CHECK((fixture.began[1].first == recycled || fixture.began[1].second == recycled));

  CHECK(fixture.contacts().touching(first, recycled));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("changing the cell size while a pair rests emits nothing") {
  CollisionFixture fixture;

  fixture.spawnCircle(0.0f, 0.0f, 1.0f);
  fixture.spawnCircle(0.5f, 0.0f, 1.0f);
  fixture.step();

  fixture.world.resource<oly::physics2d::ColliderSettings>().cellSize = 0.25f;
  fixture.step(3);

  CHECK(fixture.began.size() == 1);
  CHECK(fixture.ended.empty());

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a handler sees the contacts of the step that just ran") {
  CollisionFixture fixture;

  fixture.spawnCircle(0.0f, 0.0f, 1.0f);
  fixture.spawnCircle(0.5f, 0.0f, 1.0f);

  fixture.step();

  REQUIRE(fixture.touchingWhenBegan.size() == 1);
  CHECK(fixture.touchingWhenBegan[0]);

  CHECK_INVARIANTS(fixture.world);
}
