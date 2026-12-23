#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <random>
#include <string>
#include <vector>

#include "components.hpp"
#include "fixture.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/ecs/diagnostics.hpp"

using oly::ecs::Entity;

namespace {

  oly::essentials3d::Rotation rotationAboutZ(float angle) {
    return oly::essentials3d::Rotation{0, 0, std::sin(angle / 2), std::cos(angle / 2)};
  }

  float angleOf(const oly::essentials3d::WorldTransform& world) {
    return 2 * std::atan2(world.rotationZ, world.rotationW);
  }

  constexpr float HalfTurn = std::numbers::pi_v<float> / 2;

  struct Recomputed {
    std::vector<Entity> lastStep;
  };

  void collectRecomputed(oly::app::Query<const oly::essentials3d::WorldTransform, oly::ecs::Changed<oly::essentials3d::WorldTransform>> changed, oly::app::Res<Recomputed> recomputed) {
    recomputed->lastStep.clear();
    changed.each([&](Entity entity, const oly::essentials3d::WorldTransform&) { recomputed->lastStep.push_back(entity); });
  }

  void forceFullRecompute(oly::app::Query<oly::essentials3d::Position> positions) {
    positions.each([](oly::essentials3d::Position&) {});
  }

  struct Tree {
    Entity root;
    Entity leaf;
    std::vector<Entity> all;
  };

  // A root at the origin and one child per level, each one unit along x from the previous one.
  Tree spawnTree(oly::ecs::World& world, int depth) {
    Tree tree;
    tree.root = world.spawn(oly::essentials3d::Position{0, 0, 0});
    tree.all.push_back(tree.root);

    Entity previous = tree.root;

    for (int level = 0; level < depth; ++level) {
      previous = world.spawn(oly::essentials3d::Position{1, 0, 0}, oly::essentials3d::Parent{previous});
      tree.all.push_back(previous);
    }

    tree.leaf = previous;

    return tree;
  }

  std::vector<Entity> sorted(std::vector<Entity> entities) {
    std::ranges::sort(entities, [](Entity left, Entity right) static { return left.index < right.index; });
    return entities;
  }

  const float QuarterSine = std::sin(std::numbers::pi_v<float> / 4);
  const float QuarterCosine = std::cos(std::numbers::pi_v<float> / 4);

  oly::essentials3d::Rotation quarterTurnAboutZ() {
    return oly::essentials3d::Rotation{0, 0, QuarterSine, QuarterCosine};
  }

}

TEST_CASE("an entity with Position gets WorldTransform in the same spawn") {
  Fixture fixture;
  const uint32_t archetypesBefore = oly::ecs::archetypeCount(fixture.world);

  const Entity entity = fixture.world.spawn(oly::essentials3d::Position{3, 4, 5});

  CHECK(fixture.world.has<oly::essentials3d::WorldTransform>(entity));
  CHECK(oly::ecs::archetypeCount(fixture.world) == archetypesBefore + 1);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a root's WorldTransform copies its locals, with identity rotation and unit scale when missing") {
  Fixture fixture;
  const Entity plain = fixture.world.spawn(oly::essentials3d::Position{3, 4, 5});
  const Entity full = fixture.world.spawn(oly::essentials3d::Position{1, 2, 3}, quarterTurnAboutZ(), oly::essentials3d::Scale{2, 3, 4});

  fixture.step();

  const oly::essentials3d::WorldTransform& plainWorld = fixture.world.get<oly::essentials3d::WorldTransform>(plain);

  CHECK(plainWorld.x == doctest::Approx(3));
  CHECK(plainWorld.y == doctest::Approx(4));
  CHECK(plainWorld.z == doctest::Approx(5));
  CHECK(plainWorld.rotationX == doctest::Approx(0));
  CHECK(plainWorld.rotationY == doctest::Approx(0));
  CHECK(plainWorld.rotationZ == doctest::Approx(0));
  CHECK(plainWorld.rotationW == doctest::Approx(1));
  CHECK(plainWorld.scaleX == doctest::Approx(1));
  CHECK(plainWorld.scaleY == doctest::Approx(1));
  CHECK(plainWorld.scaleZ == doctest::Approx(1));

  const oly::essentials3d::WorldTransform& fullWorld = fixture.world.get<oly::essentials3d::WorldTransform>(full);

  CHECK(fullWorld.z == doctest::Approx(3));
  CHECK(fullWorld.rotationZ == doctest::Approx(QuarterSine));
  CHECK(fullWorld.rotationW == doctest::Approx(QuarterCosine));
  CHECK(fullWorld.scaleX == doctest::Approx(2));
  CHECK(fullWorld.scaleY == doctest::Approx(3));
  CHECK(fullWorld.scaleZ == doctest::Approx(4));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("quaternion composition: two 90° turns about z equal one 180° turn") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0}, quarterTurnAboutZ());
  const Entity child = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0}, quarterTurnAboutZ(), oly::essentials3d::Parent{parent});

  fixture.step();

  const oly::essentials3d::WorldTransform& world = fixture.world.get<oly::essentials3d::WorldTransform>(child);

  CHECK(world.rotationX == doctest::Approx(0).epsilon(1e-5));
  CHECK(world.rotationY == doctest::Approx(0).epsilon(1e-5));
  CHECK(world.rotationZ == doctest::Approx(1));
  CHECK(world.rotationW == doctest::Approx(0).epsilon(1e-5));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a child's position is rotated by the parent's quaternion") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials3d::Position{10, 0, 0}, quarterTurnAboutZ(), oly::essentials3d::Scale{2, 2, 2});
  const Entity child = fixture.world.spawn(oly::essentials3d::Position{1, 0, 0}, oly::essentials3d::Scale{3, 1, 1}, oly::essentials3d::Parent{parent});

  fixture.step();

  const oly::essentials3d::WorldTransform& world = fixture.world.get<oly::essentials3d::WorldTransform>(child);

  CHECK(world.x == doctest::Approx(10));
  CHECK(world.y == doctest::Approx(2));
  CHECK(world.z == doctest::Approx(0));
  CHECK(world.scaleX == doctest::Approx(6));
  CHECK(world.scaleY == doctest::Approx(2));
  CHECK(world.scaleZ == doctest::Approx(2));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a missing Rotation is the identity quaternion") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials3d::Position{1, 2, 3});
  const Entity child = fixture.world.spawn(oly::essentials3d::Position{10, 20, 30}, oly::essentials3d::Parent{parent});

  fixture.step();

  const oly::essentials3d::WorldTransform& world = fixture.world.get<oly::essentials3d::WorldTransform>(child);

  CHECK(world.x == doctest::Approx(11));
  CHECK(world.y == doctest::Approx(22));
  CHECK(world.z == doctest::Approx(33));
  CHECK(world.rotationW == doctest::Approx(1));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a child with WorldTransform and no Position is skipped by propagation") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials3d::Position{1, 2, 3});
  const Entity child = fixture.world.spawn(oly::essentials3d::WorldTransform{}, oly::essentials3d::Parent{parent});

  fixture.step();

  CHECK(fixture.world.isAlive(child));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("the propagation phase runs after Update and before UpdateAfter") {
  Fixture fixture;

  fixture.engine.setTimingEnabled(true);

  fixture.start();

  CHECK(phaseNames(fixture.engine.flushTimings()) == std::vector<std::string>{"oly::app::RebuildDerived", "oly::app::UpdateBefore", "oly::app::Update", "oly::essentials3d::Propagation", "oly::app::UpdateAfter", "oly::app::ExtractBefore", "oly::app::Extract", "oly::app::Render"});

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("moving only a root recomputes its subtree and nothing else") {
  Fixture fixture;

  fixture.world.insertResource(Recomputed{});
  fixture.engine.addSystem<&collectRecomputed>(oly::app::UpdateAfter{}, "collectRecomputed");

  const Tree moved = spawnTree(fixture.world, 3);
  const Tree still = spawnTree(fixture.world, 3);

  fixture.step();
  fixture.step();

  fixture.world.get<oly::essentials3d::Position>(moved.root).x += 1;

  fixture.step();

  CHECK(sorted(fixture.world.resource<Recomputed>().lastStep) == sorted(moved.all));

  CHECK(fixture.world.get<oly::essentials3d::WorldTransform>(moved.leaf).x == doctest::Approx(4));
  CHECK(fixture.world.get<oly::essentials3d::WorldTransform>(still.leaf).x == doctest::Approx(3));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("an unchanged hierarchy is not recomputed") {
  Fixture fixture;

  fixture.world.insertResource(Recomputed{});
  fixture.engine.addSystem<&collectRecomputed>(oly::app::UpdateAfter{}, "collectRecomputed");

  spawnTree(fixture.world, 3);
  fixture.step();
  fixture.step();

  fixture.step();

  CHECK(fixture.world.resource<Recomputed>().lastStep.empty());
}

TEST_CASE("removing a child's Rotation recomputes it") {
  Fixture fixture;

  fixture.world.insertResource(Recomputed{});
  fixture.engine.addSystem<&collectRecomputed>(oly::app::UpdateAfter{}, "collectRecomputed");

  const Entity root = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0}, rotationAboutZ(HalfTurn));
  const Entity child = fixture.world.spawn(oly::essentials3d::Position{1, 0, 0}, rotationAboutZ(0.5f), oly::essentials3d::Parent{root});

  fixture.step();
  fixture.step();

  fixture.world.remove<oly::essentials3d::Rotation>(child);

  fixture.step();

  CHECK(angleOf(fixture.world.get<oly::essentials3d::WorldTransform>(child)) == doctest::Approx(HalfTurn));

  CHECK(sorted(fixture.world.resource<Recomputed>().lastStep) == sorted({child}));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a root whose Position changed keeps its Rotation") {
  Fixture fixture;
  const Entity root = fixture.world.spawn(oly::essentials3d::Position{0, 0, 0}, rotationAboutZ(0.5f));

  fixture.step();
  fixture.step();

  fixture.world.get<oly::essentials3d::Position>(root).x = 5;

  fixture.step();

  const oly::essentials3d::WorldTransform& world = fixture.world.get<oly::essentials3d::WorldTransform>(root);

  CHECK(world.x == doctest::Approx(5));
  CHECK(angleOf(world) == doctest::Approx(0.5f));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a child under a parent without WorldTransform is recomputed every step") {
  Fixture fixture;

  fixture.world.insertResource(Recomputed{});
  fixture.engine.addSystem<&collectRecomputed>(oly::app::UpdateAfter{}, "collectRecomputed");

  const Entity group = fixture.world.spawn();
  const Entity child = fixture.world.spawn(oly::essentials3d::Position{4, 5, 0}, oly::essentials3d::Parent{group});

  for (int step = 0; step < 3; ++step) {
    fixture.step();

    CHECK(sorted(fixture.world.resource<Recomputed>().lastStep) == sorted({child}));
  }

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("incremental propagation equals a full recompute over random changes") {
  Fixture incremental;
  Fixture full;

  full.engine.addSystem<&forceFullRecompute>(oly::app::Update{}, "forceFullRecompute");

  std::mt19937 random{20261206};

  std::vector<Entity> roots;
  std::vector<Entity> children;
  std::vector<Entity> leaves;

  const auto spawnBoth = [&](auto... components) {
    const Entity entity = incremental.world.spawn(components...);

    REQUIRE(full.world.spawn(components...) == entity);

    return entity;
  };

  const auto everyone = [&] {
    std::vector<Entity> entities = roots;

    entities.insert(entities.end(), children.begin(), children.end());

    return entities;
  };

  const auto pick = [&](const std::vector<Entity>& entities) { return entities[random() % entities.size()]; };
  const auto value = [&] { return static_cast<float>(random() % 100) / 10.0f; };

  for (int tree = 0; tree < 4; ++tree) {
    Entity parent;

    switch (tree) {
      case 0:
        parent = spawnBoth(oly::essentials3d::Position{0, 0, 0});
        break;
      case 1:
        parent = spawnBoth(oly::essentials3d::Position{0, 0, 0}, rotationAboutZ(0.3f));
        break;
      case 2:
        parent = spawnBoth(oly::essentials3d::Position{0, 0, 0}, oly::essentials3d::Scale{2, 2, 1});
        break;
      default:
        parent = spawnBoth(oly::essentials3d::Position{0, 0, 0}, rotationAboutZ(0.6f), oly::essentials3d::Scale{1.5f, 0.5f, 1});
        break;
    }

    roots.push_back(parent);

    for (int level = 0; level < 3; ++level) {
      if (level == 0) {
        parent = spawnBoth(oly::essentials3d::Position{1, 0, 0}, oly::essentials3d::Scale{1.2f, 0.8f, 1}, oly::essentials3d::Parent{parent});
      } else if (level == 1) {
        parent = spawnBoth(oly::essentials3d::Position{1, 0, 0}, oly::essentials3d::Parent{parent});
      } else {
        parent = spawnBoth(oly::essentials3d::Position{1, 0, 0}, rotationAboutZ(0.2f), oly::essentials3d::Parent{parent});
      }

      children.push_back(parent);
    }

    leaves.push_back(parent);
  }

  for (int step = 0; step < 200; ++step) {
    const uint32_t operations = random() % 4;

    for (uint32_t operation = 0; operation < operations; ++operation) {
      const Entity entity = pick(everyone());

      switch (random() % 8) {
        case 0: {
          const float x = value();

          incremental.world.get<oly::essentials3d::Position>(entity).x = x;
          full.world.get<oly::essentials3d::Position>(entity).x = x;

          break;
        }
        case 1: {
          if (incremental.world.has<oly::essentials3d::Rotation>(entity)) {
            const oly::essentials3d::Rotation rotation = rotationAboutZ(value());

            incremental.world.get<oly::essentials3d::Rotation>(entity) = rotation;
            full.world.get<oly::essentials3d::Rotation>(entity) = rotation;
          }

          break;
        }
        case 2: {
          if (incremental.world.has<oly::essentials3d::Scale>(entity)) {
            const oly::essentials3d::Scale scale = oly::essentials3d::Scale{1 + value(), 1 + value(), 1};

            incremental.world.get<oly::essentials3d::Scale>(entity) = scale;
            full.world.get<oly::essentials3d::Scale>(entity) = scale;
          }

          break;
        }
        case 3: {
          if (incremental.world.has<oly::essentials3d::Rotation>(entity)) {
            incremental.world.remove<oly::essentials3d::Rotation>(entity);
            full.world.remove<oly::essentials3d::Rotation>(entity);
          } else {
            const oly::essentials3d::Rotation rotation = rotationAboutZ(value());

            incremental.world.add(entity, rotation);
            full.world.add(entity, rotation);
          }

          break;
        }
        case 4: {
          const Entity child = pick(children);
          const oly::essentials3d::Parent parent{pick(roots)};

          incremental.world.add(child, parent);
          full.world.add(child, parent);

          break;
        }
        case 5: {
          if (incremental.world.has<oly::essentials3d::Parent>(entity)) {
            incremental.world.remove<oly::essentials3d::Parent>(entity);
            full.world.remove<oly::essentials3d::Parent>(entity);
          }

          break;
        }
        case 6: {
          oly::essentials3d::WorldTransform foreign = incremental.world.get<const oly::essentials3d::WorldTransform>(entity);
          foreign.x = value();

          incremental.world.get<oly::essentials3d::WorldTransform>(entity) = foreign;
          full.world.get<oly::essentials3d::WorldTransform>(entity) = foreign;

          break;
        }
        default: {
          if (!leaves.empty()) {
            const Entity leaf = leaves[random() % leaves.size()];

            incremental.world.destroy(leaf);
            full.world.destroy(leaf);

            std::erase(leaves, leaf);
            std::erase(children, leaf);
          }

          break;
        }
      }
    }

    incremental.step();
    full.step();

    for (const Entity entity : everyone()) {
      const oly::essentials3d::WorldTransform& left = incremental.world.get<const oly::essentials3d::WorldTransform>(entity);
      const oly::essentials3d::WorldTransform& right = full.world.get<const oly::essentials3d::WorldTransform>(entity);

      REQUIRE_MESSAGE(std::memcmp(&left, &right, sizeof(oly::essentials3d::WorldTransform)) == 0, "step ", step, " entity ", entity.index);
    }
  }

  const auto hierarchy = incremental.plugin.checkHierarchy(incremental.world);

  CHECK_MESSAGE(hierarchy.has_value(), hierarchy.error_or(""));

  CHECK_INVARIANTS(incremental.world);
  CHECK_INVARIANTS(full.world);
}
