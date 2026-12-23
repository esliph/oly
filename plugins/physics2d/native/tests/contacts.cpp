#include <doctest/doctest.h>

#include <cstdint>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

#include "collision_fixture.hpp"
#include "components.hpp"
#include "oly/ecs/diagnostics.hpp"

TEST_CASE("the plugin inserts the default settings and an empty Contacts") {
  CollisionFixture fixture;

  fixture.step();

  CHECK(fixture.world.resource<oly::physics2d::ColliderSettings>().cellSize == oly::physics2d::DefaultCellSize);

  CHECK(fixture.contacts().pairs().empty());

  CHECK_INVARIANTS(fixture.world);
}

namespace {

  enum class Kind { Circle,
                    Box,
                    Capsule };

  oly::ecs::Entity spawnKind(CollisionFixture& fixture, Kind kind, float x) {
    switch (kind) {
      case Kind::Circle:
        return fixture.spawnCircle(x, 0.0f, 1.0f);
      case Kind::Box:
        return fixture.spawnBox(x, 0.0f, 1.0f, 1.0f);
      case Kind::Capsule:
        return fixture.spawnCapsule(x, 0.0f, 1.0f, 1.0f);
    }

    return oly::ecs::NullEntity;
  }

  float extentX(Kind kind) {
    return kind == Kind::Capsule ? 2.0f : 1.0f;
  }

  uint64_t keyOf(oly::ecs::Entity entity) {
    return (uint64_t(entity.index) << 32) | entity.generation;
  }

}

TEST_CASE("each kind pair is reported when touching, overlapping or separated") {
  const std::vector<std::pair<Kind, Kind>> kindPairs{{Kind::Circle, Kind::Circle}, {Kind::Circle, Kind::Box}, {Kind::Circle, Kind::Capsule}, {Kind::Box, Kind::Box}, {Kind::Box, Kind::Capsule}, {Kind::Capsule, Kind::Capsule}};
  const std::vector<std::pair<float, bool>> gaps{{0.0f, true}, {-0.5f, true}, {0.5f, false}};

  for (const auto& [firstKind, secondKind] : kindPairs) {
    for (const auto& [gap, expected] : gaps) {
      CAPTURE(int(firstKind));
      CAPTURE(int(secondKind));
      CAPTURE(gap);

      CollisionFixture fixture;
      const oly::ecs::Entity first = spawnKind(fixture, firstKind, 0.0f);
      const oly::ecs::Entity second = spawnKind(fixture, secondKind, extentX(firstKind) + extentX(secondKind) + gap);

      fixture.step();

      CHECK(fixture.contacts().touching(first, second) == expected);
      CHECK(fixture.contacts().touching(second, first) == expected);

      CHECK_INVARIANTS(fixture.world);
    }
  }
}

TEST_CASE("a rotated box is tested as an oriented box") {
  CollisionFixture fixture;
  const oly::ecs::Entity box = fixture.spawnBox(0.0f, 0.0f, 2.0f, 0.1f, std::numbers::pi_v<float> / 4);
  const oly::ecs::Entity circle = fixture.spawnCircle(1.0f, -1.0f, 0.1f);

  fixture.step();

  CHECK_FALSE(fixture.contacts().touching(box, circle));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("pairs are sorted by entity key, the lower key first") {
  CollisionFixture fixture;

  for (int index = 0; index < 4; ++index) {
    fixture.spawnCircle(0.0f, 0.0f, 1.0f);
  }

  fixture.step();

  const std::span<const oly::physics2d::ContactPair> pairs = fixture.contacts().pairs();

  CHECK(pairs.size() == 6);

  for (size_t index = 0; index < pairs.size(); ++index) {
    CHECK(keyOf(pairs[index].first) < keyOf(pairs[index].second));

    if (index > 0) {
      const bool increasing = keyOf(pairs[index - 1].first) < keyOf(pairs[index].first) || (pairs[index - 1].first == pairs[index].first && keyOf(pairs[index - 1].second) < keyOf(pairs[index].second));

      CHECK(increasing);
    }
  }

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a pair is tested only when both masks accept the other's layer") {
  CollisionFixture fixture;

  SUBCASE("accepted") {
    const oly::ecs::Entity first = fixture.spawnCircle(0.0f, 0.0f, 1.0f, oly::physics2d::Collider{1, 2});
    const oly::ecs::Entity second = fixture.spawnCircle(0.0f, 0.0f, 1.0f, oly::physics2d::Collider{2, 1});

    fixture.step();

    CHECK(fixture.contacts().touching(first, second));
  }

  SUBCASE("refused by one side") {
    const oly::ecs::Entity first = fixture.spawnCircle(0.0f, 0.0f, 1.0f, oly::physics2d::Collider{1, 2});
    const oly::ecs::Entity second = fixture.spawnCircle(0.0f, 0.0f, 1.0f, oly::physics2d::Collider{2, 4});

    fixture.step();

    CHECK_FALSE(fixture.contacts().touching(first, second));
  }

  SUBCASE("refused by both") {
    const oly::ecs::Entity first = fixture.spawnCircle(0.0f, 0.0f, 1.0f, oly::physics2d::Collider{1, 4});
    const oly::ecs::Entity second = fixture.spawnCircle(0.0f, 0.0f, 1.0f, oly::physics2d::Collider{2, 8});

    fixture.step();

    CHECK_FALSE(fixture.contacts().touching(first, second));
  }

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a collider over many cells is reported once with each neighbor") {
  CollisionFixture fixture;

  fixture.world.resource<oly::physics2d::ColliderSettings>().cellSize = 1.0f;

  const oly::ecs::Entity box = fixture.spawnBox(0.0f, 0.0f, 3.0f, 3.0f);
  const oly::ecs::Entity circle = fixture.spawnCircle(2.5f, 2.5f, 0.5f);

  fixture.step();

  CHECK(fixture.contacts().pairs().size() == 1);
  CHECK(fixture.contacts().touching(box, circle));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a collider over more than MaxCellsPerCollider cells goes through the large list") {
  CollisionFixture fixture;

  fixture.world.resource<oly::physics2d::ColliderSettings>().cellSize = 1.0f;

  const oly::ecs::Entity box = fixture.spawnBox(0.0f, 0.0f, 20.0f, 20.0f);
  const oly::ecs::Entity left = fixture.spawnCircle(-19.0f, 0.0f, 0.5f);
  const oly::ecs::Entity corner = fixture.spawnCircle(19.0f, 19.0f, 0.5f);
  const oly::ecs::Entity far = fixture.spawnCircle(30.0f, 0.0f, 0.5f);

  fixture.step();

  CHECK(fixture.contacts().touching(box, left));
  CHECK(fixture.contacts().touching(box, corner));
  CHECK_FALSE(fixture.contacts().touching(box, far));
  CHECK(fixture.contacts().pairs().size() == 2);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("two colliders touching on a cell boundary are reported once") {
  CollisionFixture fixture;

  fixture.world.resource<oly::physics2d::ColliderSettings>().cellSize = 1.0f;

  const oly::ecs::Entity left = fixture.spawnBox(0.5f, 0.5f, 0.5f, 0.5f);
  const oly::ecs::Entity right = fixture.spawnBox(1.5f, 0.5f, 0.5f, 0.5f);

  fixture.step();

  CHECK(fixture.contacts().pairs().size() == 1);
  CHECK(fixture.contacts().touching(left, right));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a collider far from the origin still collides") {
  CollisionFixture fixture;

  fixture.world.resource<oly::physics2d::ColliderSettings>().cellSize = 1.0f;

  const oly::ecs::Entity first = fixture.spawnCircle(1e10f, 0.0f, 1.0f);
  const oly::ecs::Entity second = fixture.spawnCircle(1e10f, 0.0f, 1.0f);

  fixture.step();

  CHECK(fixture.contacts().pairs().size() == 1);
  CHECK(fixture.contacts().touching(first, second));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("colliders at the same position and a zero radius are reported") {
  CollisionFixture fixture;
  const oly::ecs::Entity big = fixture.spawnCircle(0.0f, 0.0f, 2.0f);
  const oly::ecs::Entity point = fixture.spawnCircle(0.5f, 0.0f, 0.0f);

  fixture.step();

  CHECK(fixture.contacts().touching(big, point));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("an entity with a shape and no Collider is not a collider") {
  CollisionFixture fixture;

  fixture.spawnCircle(0.0f, 0.0f, 1.0f);
  fixture.world.spawn(oly::essentials2d::Position{0.0f, 0.0f}, oly::shapes2d::CircleShape{oly::shapes2d::Circle{1.0f}});

  fixture.step();

  CHECK(fixture.contacts().pairs().empty());

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a collider whose shape is added after the Collider is valid at the step") {
  CollisionFixture fixture;
  const oly::ecs::Entity late = fixture.world.spawn(oly::essentials2d::Position{0.0f, 0.0f}, oly::essentials2d::Rotation{0.0f}, AcceptAll);

  fixture.world.add(late, oly::shapes2d::CircleShape{oly::shapes2d::Circle{1.0f}});

  const oly::ecs::Entity other = fixture.spawnCircle(0.5f, 0.0f, 1.0f);

  fixture.step();

  CHECK(fixture.contacts().touching(late, other));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a collider that swaps its shape kind is valid at the step") {
  CollisionFixture fixture;
  const oly::ecs::Entity swapped = fixture.spawnCircle(0.0f, 0.0f, 1.0f);
  const oly::ecs::Entity other = fixture.spawnCircle(0.5f, 0.0f, 1.0f);

  fixture.world.add(swapped, oly::shapes2d::BoxShape{oly::shapes2d::Box{1.0f, 1.0f}});
  fixture.world.remove<oly::shapes2d::CircleShape>(swapped);
  fixture.step();

  CHECK(fixture.contacts().touching(swapped, other));

  CHECK_INVARIANTS(fixture.world);
}
