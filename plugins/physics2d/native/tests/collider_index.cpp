#include <doctest/doctest.h>

#include <cstdint>
#include <vector>

#include "collision_fixture.hpp"
#include "oly/app/system_parameters.hpp"

namespace {
  using oly::ecs::Entity;
  using oly::physics2d::ColliderIndex;
  using oly::physics2d::ColliderSettings;

  struct Sightings {
    std::vector<Entity> updateAtFar;
    std::vector<Entity> updateAtNear;
    std::vector<Entity> afterAtFar;
    std::vector<Entity> afterAtNear;
  };

  std::vector<Entity> containingPoint(CollisionFixture& fixture, float x, float y, uint32_t mask = UINT32_MAX) {
    std::vector<Entity> found;

    fixture.index().containing(x, y, mask, found);

    return found;
  }

  template <class Shape>
  std::vector<Entity> overlappingShape(CollisionFixture& fixture, const Shape& shape, uint32_t mask = UINT32_MAX) {
    std::vector<Entity> found;

    fixture.index().overlapping(shape, mask, found);

    return sortedByKey(found);
  }

  void sightInUpdate(oly::app::Res<const ColliderIndex> index, oly::app::Res<Sightings> sightings) {
    sightings->updateAtFar.clear();
    sightings->updateAtNear.clear();
    index->containing(2.5f, 0.0f, UINT32_MAX, sightings->updateAtFar);
    index->containing(1.5f, 0.0f, UINT32_MAX, sightings->updateAtNear);
  }

  void sightInUpdateAfter(oly::app::Res<const ColliderIndex> index, oly::app::Res<Sightings> sightings) {
    sightings->afterAtFar.clear();
    sightings->afterAtNear.clear();
    index->containing(2.5f, 0.0f, UINT32_MAX, sightings->afterAtFar);
    index->containing(1.5f, 0.0f, UINT32_MAX, sightings->afterAtNear);
  }
}

TEST_CASE("the index is empty before the first Collision") {
  CollisionFixture fixture;

  fixture.spawnCircle(0.0f, 0.0f, 1.0f);

  CHECK(containingPoint(fixture, 0.0f, 0.0f).empty());
}

TEST_CASE("containing finds the colliders that contain a point") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 2.0f;

  const Entity first = fixture.spawnBox(1.0f, 1.0f, 1.0f, 1.0f);
  const Entity second = fixture.spawnBox(3.0f, 1.0f, 1.0f, 1.0f);
  const Entity circle = fixture.spawnCircle(10.0f, 10.0f, 1.0f);

  fixture.step();

  CHECK(containingPoint(fixture, 1.0f, 1.0f) == std::vector<Entity>{first});
  CHECK(sortedByKey(containingPoint(fixture, 2.0f, 1.0f)) == sortedByKey({first, second}));
  CHECK(containingPoint(fixture, 10.0f, 10.0f) == std::vector<Entity>{circle});
  CHECK(containingPoint(fixture, 50.0f, 50.0f).empty());
}

TEST_CASE("containing filters by layer and appends without clearing") {
  CollisionFixture fixture;
  const Entity first = fixture.spawnBox(0.0f, 0.0f, 1.0f, 1.0f, 0.0f, oly::physics2d::Collider{1, UINT32_MAX});
  const Entity second = fixture.spawnBox(0.0f, 0.0f, 1.0f, 1.0f, 0.0f, oly::physics2d::Collider{2, UINT32_MAX});

  fixture.step();

  std::vector<Entity> found;

  fixture.index().containing(0.0f, 0.0f, 2, found);

  CHECK(found == std::vector<Entity>{second});

  fixture.index().containing(0.0f, 0.0f, 1, found);

  CHECK(found == std::vector<Entity>{second, first});
}

TEST_CASE("containing sees a large collider") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 1.0f;

  const Entity box = fixture.spawnBox(0.0f, 0.0f, 100.0f, 100.0f);

  fixture.step();

  CHECK(containingPoint(fixture, 90.0f, 90.0f) == std::vector<Entity>{box});
}

TEST_CASE("a system in UpdateAfter sees this step's position, one in Update the previous step's") {
  CollisionFixture fixture(1, [](oly::app::Engine& engine) {
    engine.world().insertResource(Sightings{});
    engine.addSystem<&sightInUpdate>(oly::app::Update{}, "test.sightInUpdate");
    engine.addSystem<&sightInUpdateAfter>(oly::app::UpdateAfter{}, "test.sightInUpdateAfter");
  });

  const Entity circle = fixture.spawnCircle(0.0f, 0.0f, 1.0f);

  fixture.world.add(circle, oly::physics2d::Body{60.0f, 0.0f});
  fixture.step(2);

  const Sightings& sightings = fixture.world.resource<Sightings>();

  CHECK(sightings.afterAtFar == std::vector<Entity>{circle});
  CHECK(sightings.updateAtFar.empty());
  CHECK(sightings.updateAtNear == std::vector<Entity>{circle});
  CHECK(sightings.afterAtNear == std::vector<Entity>{circle});
}

TEST_CASE("queries use the cell size the grid was built with") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 32.0f;

  const Entity circle = fixture.spawnCircle(100.0f, 100.0f, 1.0f);

  fixture.step();

  fixture.world.resource<ColliderSettings>().cellSize = 1.0f;

  CHECK(containingPoint(fixture, 100.0f, 100.0f) == std::vector<Entity>{circle});
}

TEST_CASE("an entity destroyed after Collision is still in the answer") {
  CollisionFixture fixture;
  const Entity circle = fixture.spawnCircle(0.0f, 0.0f, 1.0f);

  fixture.step();
  fixture.world.destroy(circle);

  CHECK(containingPoint(fixture, 0.0f, 0.0f) == std::vector<Entity>{circle});
  CHECK_FALSE(fixture.world.isAlive(circle));
}

TEST_CASE("overlapping finds the colliders that overlap each query shape") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 4.0f;

  const Entity left = fixture.spawnCircle(0.0f, 0.0f, 1.0f);
  const Entity middle = fixture.spawnCircle(10.0f, 0.0f, 1.0f);
  const Entity right = fixture.spawnCircle(20.0f, 0.0f, 1.0f);

  fixture.step();

  CHECK(overlappingShape(fixture, oly::shapes2d::WorldCircle{10.0f, 0.0f, 0.5f}) == sortedByKey({middle}));
  CHECK(overlappingShape(fixture, oly::shapes2d::Aabb{9.0f, -1.0f, 21.0f, 1.0f}) == sortedByKey({middle, right}));
  CHECK(overlappingShape(fixture, oly::shapes2d::Obb{5.0f, 0.0f, 6.0f, 0.5f, 1.0f, 0.0f}) == sortedByKey({left, middle}));
  CHECK(overlappingShape(fixture, oly::shapes2d::WorldCapsule{0.0f, 0.0f, 20.0f, 0.0f, 0.1f}) == sortedByKey({left, middle, right}));
}

TEST_CASE("a collider that spans many cells comes out once") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 4.0f;

  fixture.spawnBox(0.0f, 0.0f, 10.0f, 10.0f);
  fixture.step();

  CHECK(overlappingShape(fixture, oly::shapes2d::Aabb{-20.0f, -20.0f, 20.0f, 20.0f}).size() == 1);
}

TEST_CASE("an overlap that covers more cells than the grid has entries scans the colliders") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 4.0f;

  const Entity left = fixture.spawnCircle(0.0f, 0.0f, 1.0f);
  const Entity middle = fixture.spawnCircle(10.0f, 0.0f, 1.0f);
  const Entity right = fixture.spawnCircle(20.0f, 0.0f, 1.0f);

  fixture.step();

  CHECK(overlappingShape(fixture, oly::shapes2d::Aabb{-4000.0f, -4000.0f, 4000.0f, 4000.0f}) == sortedByKey({left, middle, right}));
}

TEST_CASE("overlapping filters by layer and sees a large collider") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 1.0f;

  const Entity box = fixture.spawnBox(0.0f, 0.0f, 100.0f, 100.0f, 0.0f, oly::physics2d::Collider{1, UINT32_MAX});
  const Entity circle = fixture.spawnCircle(50.0f, 50.0f, 1.0f, oly::physics2d::Collider{2, UINT32_MAX});

  fixture.step();

  const oly::shapes2d::WorldCircle query{50.0f, 50.0f, 1.0f};

  CHECK(overlappingShape(fixture, query) == sortedByKey({box, circle}));
  CHECK(overlappingShape(fixture, query, 1) == std::vector<Entity>{box});
  CHECK(overlappingShape(fixture, query, 2) == std::vector<Entity>{circle});
}

TEST_CASE("an overlap far outside the scene does not walk the grid") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 4.0f;

  fixture.spawnCircle(0.0f, 0.0f, 1.0f);
  fixture.spawnCircle(10.0f, 0.0f, 1.0f);
  fixture.spawnCircle(20.0f, 0.0f, 1.0f);
  fixture.step();

  CHECK(overlappingShape(fixture, oly::shapes2d::Aabb{1e12f, 1e12f, 1e12f + 1.0f, 1e12f + 1.0f}).empty());
}
