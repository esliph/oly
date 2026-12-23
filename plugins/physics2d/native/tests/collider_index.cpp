#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "collision_fixture.hpp"
#include "oly/app/system_parameters.hpp"

namespace {

  using oly::ecs::Entity;
  using oly::physics2d::ColliderIndex;
  using oly::physics2d::ColliderSettings;
  using oly::physics2d::RaycastHit;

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

  std::optional<RaycastHit> castRay(CollisionFixture& fixture, float originX, float originY, float directionX, float directionY, float maxDistance = 100.0f, uint32_t mask = UINT32_MAX) {
    return fixture.index().raycast(oly::shapes2d::Ray{originX, originY, directionX, directionY}, maxDistance, mask);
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

TEST_CASE("a collider spawned after the first frame is not in the index before the next Collision") {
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

TEST_CASE("raycast returns the nearest collider") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 4.0f;

  const Entity first = fixture.spawnCircle(10.0f, 0.0f, 1.0f);

  fixture.spawnCircle(20.0f, 0.0f, 1.0f);

  const Entity last = fixture.spawnCircle(30.0f, 0.0f, 1.0f);

  fixture.step();

  const std::optional<RaycastHit> rightward = castRay(fixture, 0.0f, 0.0f, 1.0f, 0.0f);
  const std::optional<RaycastHit> leftward = castRay(fixture, 40.0f, 0.0f, -1.0f, 0.0f);
  const std::optional<RaycastHit> upward = castRay(fixture, 10.0f, -40.0f, 0.0f, 1.0f);

  REQUIRE(rightward);
  CHECK(rightward->entity == first);
  CHECK(rightward->distance == doctest::Approx(9.0f));
  CHECK(rightward->normalX == doctest::Approx(-1.0f));
  CHECK(rightward->normalY == doctest::Approx(0.0f));

  REQUIRE(leftward);
  CHECK(leftward->entity == last);
  CHECK(leftward->distance == doctest::Approx(9.0f));
  CHECK(leftward->normalX == doctest::Approx(1.0f));
  CHECK(leftward->normalY == doctest::Approx(0.0f));

  REQUIRE(upward);
  CHECK(upward->entity == first);
  CHECK(upward->distance == doctest::Approx(39.0f));
  CHECK(upward->normalX == doctest::Approx(0.0f));
  CHECK(upward->normalY == doctest::Approx(-1.0f));
}

TEST_CASE("raycast skips a collider the mask does not see") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 4.0f;
  fixture.spawnCircle(10.0f, 0.0f, 1.0f, oly::physics2d::Collider{2, UINT32_MAX});

  const Entity seen = fixture.spawnCircle(20.0f, 0.0f, 1.0f, oly::physics2d::Collider{1, UINT32_MAX});

  fixture.step();

  const std::optional<RaycastHit> hit = castRay(fixture, 0.0f, 0.0f, 1.0f, 0.0f, 100.0f, 1);

  REQUIRE(hit);
  CHECK(hit->entity == seen);
  CHECK(hit->distance == doctest::Approx(19.0f));
}

TEST_CASE("raycast hits a collider in many cells and a large collider") {
  SUBCASE("a collider binned in many cells") {
    CollisionFixture fixture;

    fixture.world.resource<ColliderSettings>().cellSize = 4.0f;

    const Entity box = fixture.spawnBox(50.0f, 0.0f, 10.0f, 10.0f);

    fixture.step();

    const std::optional<RaycastHit> hit = castRay(fixture, 0.0f, 0.0f, 1.0f, 0.0f);

    REQUIRE(hit);
    CHECK(hit->entity == box);
    CHECK(hit->distance == doctest::Approx(40.0f));
  }

  SUBCASE("a large collider behind a binned one, then alone") {
    CollisionFixture fixture;

    fixture.world.resource<ColliderSettings>().cellSize = 1.0f;

    const Entity box = fixture.spawnBox(300.0f, 0.0f, 100.0f, 100.0f);
    const Entity circle = fixture.spawnCircle(150.0f, 0.0f, 1.0f);

    fixture.step();

    const std::optional<RaycastHit> beforeRemoval = castRay(fixture, 0.0f, 0.0f, 1.0f, 0.0f, 1000.0f);

    fixture.world.destroy(circle);
    fixture.step();

    const std::optional<RaycastHit> afterRemoval = castRay(fixture, 0.0f, 0.0f, 1.0f, 0.0f, 1000.0f);

    REQUIRE(beforeRemoval);
    CHECK(beforeRemoval->entity == circle);
    CHECK(beforeRemoval->distance == doctest::Approx(149.0f));

    REQUIRE(afterRemoval);
    CHECK(afterRemoval->entity == box);
    CHECK(afterRemoval->distance == doctest::Approx(200.0f));
  }
}

TEST_CASE("a ray that starts inside a collider passes it") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 4.0f;
  fixture.spawnCircle(0.0f, 0.0f, 2.0f);

  const Entity second = fixture.spawnCircle(10.0f, 0.0f, 1.0f);

  fixture.step();

  const std::optional<RaycastHit> hit = castRay(fixture, 0.0f, 0.0f, 1.0f, 0.0f);

  REQUIRE(hit);
  CHECK(hit->entity == second);
  CHECK(hit->distance == doctest::Approx(9.0f));
}

TEST_CASE("a ray in empty space hits nothing, even a very long one") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 4.0f;
  fixture.spawnCircle(10.0f, 0.0f, 1.0f);
  fixture.spawnCircle(20.0f, 0.0f, 1.0f);
  fixture.spawnCircle(30.0f, 0.0f, 1.0f);
  fixture.step();

  CHECK_FALSE(castRay(fixture, 0.0f, 1000.0f, 1.0f, 0.0f, 1e30f));
}

TEST_CASE("a ray along a grid line hits the colliders that touch it") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 4.0f;

  const Entity above = fixture.spawnBox(10.0f, 5.0f, 1.0f, 1.0f);
  const Entity below = fixture.spawnBox(20.0f, 3.0f, 1.0f, 1.0f);

  fixture.step();

  const std::optional<RaycastHit> fromStart = castRay(fixture, 0.0f, 4.0f, 1.0f, 0.0f);
  const std::optional<RaycastHit> fromBetween = castRay(fixture, 15.0f, 4.0f, 1.0f, 0.0f);

  REQUIRE(fromStart);
  CHECK(fromStart->entity == above);
  CHECK(fromStart->distance == doctest::Approx(9.0f));

  REQUIRE(fromBetween);
  CHECK(fromBetween->entity == below);
  CHECK(fromBetween->distance == doctest::Approx(4.0f));
}

TEST_CASE("two hits at the same distance resolve to the lower entity key") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 4.0f;

  const Entity upper = fixture.spawnCircle(10.0f, 0.5f, 1.0f);
  const Entity lower = fixture.spawnCircle(10.0f, -0.5f, 1.0f);

  fixture.step();

  const std::optional<RaycastHit> hit = castRay(fixture, 0.0f, 0.0f, 1.0f, 0.0f);

  REQUIRE(hit);
  CHECK(hit->entity == sortedByKey({upper, lower}).front());
}

TEST_CASE("a tie at the exit of a cell is resolved in the next cell") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 4.0f;

  const Entity box = fixture.spawnBox(5.0f, 2.0f, 1.0f, 1.0f);
  const Entity circle = fixture.spawnCircle(4.0f, 3.0f, 1.0f);

  fixture.step();

  const std::optional<RaycastHit> hit = castRay(fixture, 0.5f, 2.0f, 1.0f, 0.0f);

  REQUIRE(hit);
  REQUIRE(sortedByKey({box, circle}).front() == box);
  CHECK(hit->entity == box);
  CHECK(hit->distance == doctest::Approx(3.5f));
}

TEST_CASE("a diagonal ray that grazes a collider at a grid corner hits it") {
  struct Graze {
    float boxCenterX;
    float originX;
    float originY;
    float directionX;
    float directionY;
  };

  const float diagonal = 1.0f / std::sqrt(2.0f);
  const Graze grazes[] = {
    {5.0f, 6.0f, 2.0f, -diagonal, diagonal},
    {5.0f, 2.0f, 6.0f, diagonal, -diagonal},
    {3.0f, 2.0f, 2.0f, diagonal, diagonal},
    {3.0f, 6.0f, 6.0f, -diagonal, -diagonal},
  };

  for (const Graze& graze : grazes) {
    CAPTURE(graze.originX);
    CAPTURE(graze.originY);

    CollisionFixture fixture;

    fixture.world.resource<ColliderSettings>().cellSize = 4.0f;

    const Entity box = fixture.spawnBox(graze.boxCenterX, 5.0f, 1.0f, 1.0f);

    fixture.spawnCircle(-10.0f, -10.0f, 1.0f);
    fixture.step();

    const std::optional<RaycastHit> hit = castRay(fixture, graze.originX, graze.originY, graze.directionX, graze.directionY);

    REQUIRE(hit);
    CHECK(hit->entity == box);
    CHECK(hit->distance == doctest::Approx(2.0f * std::sqrt(2.0f)));
  }
}

TEST_CASE("a tie between identical boxes goes to the lower key even when it is visited second") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 4.0f;

  const Entity recycled = fixture.spawnCircle(100.0f, 100.0f, 1.0f);
  const Entity first = fixture.spawnBox(-47.165253f, 0.0f, 4.195249f, 4.195249f);

  fixture.world.destroy(recycled);

  const Entity second = fixture.spawnBox(-47.165253f, 0.0f, 4.195249f, 4.195249f);

  fixture.step();

  const std::optional<RaycastHit> hit = castRay(fixture, -79.383194f, 0.0f, 1.0f, 0.0f);

  REQUIRE(sortedByKey({first, second}).front() == second);

  REQUIRE(hit);
  CHECK(hit->entity == second);
}

TEST_CASE("a hit at exactly maxDistance in the next cell is not lost to rounding") {
  for (const float cellSize : {1.0f, 4.0f}) {
    CAPTURE(cellSize);

    CollisionFixture fixture;

    fixture.world.resource<ColliderSettings>().cellSize = cellSize;

    const Entity box = fixture.spawnBox(1.5f, 0.5f, 0.5f, 0.5f);

    fixture.spawnCircle(-10.0f, 0.5f, 1.0f);
    fixture.step();

    const std::optional<RaycastHit> hit = castRay(fixture, 0.1f, 0.5f, 1.0f, 0.0f, 0.9f);

    REQUIRE(hit);
    CHECK(hit->entity == box);
    CHECK(hit->distance == 0.9f);
  }
}

TEST_CASE("a tie that rounds below the exit of a cell is still resolved in the next cell") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 1.0f;

  const Entity box = fixture.spawnBox(1.5f, 0.5f, 0.5f, 0.5f);
  const Entity circle = fixture.spawnCircle(1.0f, 0.75f, 0.25f);

  fixture.step();

  const std::optional<RaycastHit> hit = castRay(fixture, 0.1f, 0.5f, 1.0f, 0.0f);

  REQUIRE(sortedByKey({box, circle}).front() == box);

  REQUIRE(hit);
  CHECK(hit->entity == box);
  CHECK(hit->distance == 0.9f);
}

TEST_CASE("a stray collider far away does not make a ray walk every cell up to it") {
  constexpr uint32_t RayCount = 200;

  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 1.0f;

  const Entity upper = fixture.spawnCircle(10.0f, 0.0f, 1.0f);

  fixture.spawnCircle(10.0f, -20.0f, 1.0f);

  const Entity large = fixture.spawnBox(0.0f, -200.0f, 50.0f, 50.0f);

  fixture.spawnCircle(1e8f, 1e8f, 1.0f);
  fixture.spawnCircle(-1e8f, -1e8f, 1.0f);
  fixture.step();

  for (uint32_t rayIndex = 0; rayIndex < RayCount; ++rayIndex) {
    const std::optional<RaycastHit> missing = castRay(fixture, 0.0f, 50.0f, 1.0f, 0.0f, 1e30f);
    const std::optional<RaycastHit> hitting = castRay(fixture, 10.0f, 1e7f, 0.0f, -1.0f, 1e30f);
    const std::optional<RaycastHit> hittingLarge = castRay(fixture, 15.0f, 1e7f, 0.0f, -1.0f, 1e30f);

    CHECK_FALSE(missing);

    REQUIRE(hitting);
    CHECK(hitting->entity == upper);
    CHECK(hitting->distance == doctest::Approx(1e7f - 1.0f));

    REQUIRE(hittingLarge);
    CHECK(hittingLarge->entity == large);
    CHECK(hittingLarge->distance == doctest::Approx(1e7f + 150.0f));
  }
}

TEST_CASE("a ray almost parallel to an axis finds the collider ahead and misses the rest") {
  CollisionFixture fixture;

  fixture.world.resource<ColliderSettings>().cellSize = 4.0f;

  const Entity right = fixture.spawnCircle(20.0f, 0.0f, 1.0f);
  const Entity above = fixture.spawnCircle(0.0f, 20.0f, 1.0f);

  fixture.spawnCircle(20.0f, 20.0f, 1.0f);
  fixture.step();

  const std::optional<RaycastHit> rightward = castRay(fixture, 0.0f, 0.0f, 1.0f, 1e-38f);
  const std::optional<RaycastHit> upward = castRay(fixture, 0.0f, 0.0f, 1e-38f, 1.0f);

  REQUIRE(rightward);
  CHECK(rightward->entity == right);

  REQUIRE(upward);
  CHECK(upward->entity == above);

  CHECK_FALSE(castRay(fixture, 0.0f, -50.0f, 1.0f, 1e-38f));
  CHECK_FALSE(castRay(fixture, -50.0f, 0.0f, 1e-38f, 1.0f));
}
