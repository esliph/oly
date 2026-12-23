#include <doctest/doctest.h>

#include <algorithm>
#include <array>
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

using oly::app::Commands;
using oly::app::Lookup;
using oly::app::Query;
using oly::app::Res;
using oly::app::Update;
using oly::app::UpdateAfter;
using oly::ecs::Entity;

namespace {

  float angleOf(const oly::essentials2d::WorldTransform& world) {
    return world.angle;
  }

  struct Recomputed {
    std::vector<Entity> lastStep;
  };

  void collectRecomputed(oly::app::Query<const oly::essentials2d::WorldTransform, oly::ecs::Changed<oly::essentials2d::WorldTransform>> changed, oly::app::Res<Recomputed> recomputed) {
    recomputed->lastStep.clear();
    changed.each([&](Entity entity, const oly::essentials2d::WorldTransform&) { recomputed->lastStep.push_back(entity); });
  }

  void forceFullRecompute(oly::app::Query<oly::essentials2d::Position> positions) {
    positions.each([](oly::essentials2d::Position&) {});
  }

  struct Tree {
    Entity root;
    Entity leaf;
    std::vector<Entity> all;
  };

  // A root at the origin and one child per level, each one unit along x from the previous one.
  Tree spawnTree(oly::ecs::World& world, int depth) {
    Tree tree;
    tree.root = world.spawn(oly::essentials2d::Position{0, 0});
    tree.all.push_back(tree.root);

    Entity previous = tree.root;

    for (int level = 0; level < depth; ++level) {
      previous = world.spawn(oly::essentials2d::Position{1, 0}, oly::essentials2d::Parent{previous});
      tree.all.push_back(previous);
    }

    tree.leaf = previous;

    return tree;
  }

  std::vector<Entity> sorted(std::vector<Entity> entities) {
    std::ranges::sort(entities, [](Entity left, Entity right) static { return left.index < right.index; });
    return entities;
  }

  constexpr float HalfTurn = std::numbers::pi_v<float> / 2;

  void moveRightByOne(Query<oly::essentials2d::Position> positions) {
    positions.each([](oly::essentials2d::Position& position) { position.x += 1; });
  }

  struct Probe {
    Entity entity;
    float worldXSeen = -1;
    bool moved = false;
  };

  void readWorldThenMove(Res<Probe> probe, Lookup<const oly::essentials2d::WorldTransform> worlds, Lookup<oly::essentials2d::Position> positions) {
    probe->worldXSeen = worlds.get(probe->entity).x;

    if (!probe->moved) {
      positions.get(probe->entity).x = 7;
      probe->moved = true;
    }
  }

  struct Spawner {
    Entity child;
    Entity parent;
    bool spawned = false;
  };

  void spawnChildOfParent(Res<Spawner> spawner, Commands commands) {
    if (!spawner->spawned) {
      spawner->child = commands.spawn(oly::essentials2d::Position{1, 0}, oly::essentials2d::Parent{spawner->parent});
      spawner->spawned = true;
    }
  }

  void readSpawnedChild(Res<const Spawner> spawner, Lookup<const oly::essentials2d::WorldTransform> worlds) {
    const oly::essentials2d::WorldTransform& world = worlds.get(spawner->child);

    CHECK(world.x == doctest::Approx(11));
    CHECK(world.y == doctest::Approx(5));
  }

}

TEST_CASE("an entity with Position gets WorldTransform in the same spawn") {
  Fixture fixture;
  const uint32_t archetypesBefore = oly::ecs::archetypeCount(fixture.world);

  const Entity entity = fixture.world.spawn(oly::essentials2d::Position{3, 4});

  CHECK(fixture.world.has<oly::essentials2d::WorldTransform>(entity));
  CHECK(oly::ecs::archetypeCount(fixture.world) == archetypesBefore + 1);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a root's WorldTransform copies its locals, with identity rotation and unit scale when missing") {
  Fixture fixture;
  const Entity plain = fixture.world.spawn(oly::essentials2d::Position{3, 4});
  const Entity full = fixture.world.spawn(oly::essentials2d::Position{1, 2}, oly::essentials2d::Rotation{0.5f}, oly::essentials2d::Scale{2, 3});

  fixture.step();

  const oly::essentials2d::WorldTransform& plainWorld = fixture.world.get<oly::essentials2d::WorldTransform>(plain);

  CHECK(plainWorld.x == doctest::Approx(3));
  CHECK(plainWorld.y == doctest::Approx(4));
  CHECK(plainWorld.angle == doctest::Approx(0));
  CHECK(plainWorld.scaleX == doctest::Approx(1));
  CHECK(plainWorld.scaleY == doctest::Approx(1));

  const oly::essentials2d::WorldTransform& fullWorld = fixture.world.get<oly::essentials2d::WorldTransform>(full);

  CHECK(fullWorld.x == doctest::Approx(1));
  CHECK(fullWorld.y == doctest::Approx(2));
  CHECK(fullWorld.angle == doctest::Approx(0.5));
  CHECK(fullWorld.scaleX == doctest::Approx(2));
  CHECK(fullWorld.scaleY == doctest::Approx(3));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a child's WorldTransform composes translate-rotate-scale") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials2d::Position{10, 0}, oly::essentials2d::Rotation{HalfTurn}, oly::essentials2d::Scale{2, 2});
  const Entity child = fixture.world.spawn(oly::essentials2d::Position{1, 0}, oly::essentials2d::Rotation{0.5f}, oly::essentials2d::Scale{3, 1}, oly::essentials2d::Parent{parent});

  fixture.step();

  const oly::essentials2d::WorldTransform& world = fixture.world.get<oly::essentials2d::WorldTransform>(child);

  CHECK(world.x == doctest::Approx(10));
  CHECK(world.y == doctest::Approx(2));
  CHECK(world.angle == doctest::Approx(HalfTurn + 0.5f));
  CHECK(world.scaleX == doctest::Approx(6));
  CHECK(world.scaleY == doctest::Approx(2));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a system of Update and a reader of UpdateAfter see the propagated WorldTransform in the same step") {
  Fixture fixture;

  fixture.engine.addSystem<&moveRightByOne>(Update{}, "moveRight");

  Probe& probe = fixture.world.insertResource(Probe{});
  probe.entity = fixture.world.spawn(oly::essentials2d::Position{0, 0});
  probe.moved = true;

  fixture.engine.addSystem<&readWorldThenMove>(UpdateAfter{}, "read");

  fixture.step();

  CHECK(probe.worldXSeen == doctest::Approx(1));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("the propagation phase runs after Update and before UpdateAfter") {
  Fixture fixture;

  fixture.engine.setTimingEnabled(true);

  fixture.start();

  CHECK(phaseNames(fixture.engine.flushTimings()) == std::vector<std::string>{"oly::app::RebuildDerived", "oly::app::UpdateBefore", "oly::app::Update", "oly::essentials2d::Propagation", "oly::app::UpdateAfter", "oly::app::ExtractBefore", "oly::app::Extract", "oly::app::Render"});

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a Position change in updateAfter reaches WorldTransform in the next step") {
  Fixture fixture;

  Probe& probe = fixture.world.insertResource(Probe{});
  probe.entity = fixture.world.spawn(oly::essentials2d::Position{1, 0});

  fixture.engine.addSystem<&readWorldThenMove>(UpdateAfter{}, "readAndMove");

  fixture.step();

  CHECK(probe.worldXSeen == doctest::Approx(1));
  CHECK(fixture.world.get<oly::essentials2d::WorldTransform>(probe.entity).x == doctest::Approx(1));

  fixture.step();

  CHECK(fixture.world.get<oly::essentials2d::WorldTransform>(probe.entity).x == doctest::Approx(7));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a child spawned by a CommandBuffer during update has its WorldTransform in updateAfter") {
  Fixture fixture;

  Spawner& spawner = fixture.world.insertResource(Spawner{});
  spawner.parent = fixture.world.spawn(oly::essentials2d::Position{10, 5});

  fixture.engine.addSystem<&spawnChildOfParent>(Update{}, "spawnChild");
  fixture.engine.addSystem<&readSpawnedChild>(UpdateAfter{}, "read");

  fixture.step();

  CHECK(spawner.spawned);

  const auto hierarchy = fixture.plugin.checkHierarchy(fixture.world);

  CHECK_MESSAGE(hierarchy.has_value(), hierarchy.error_or(""));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a parent without Position counts as the identity") {
  Fixture fixture;
  const Entity group = fixture.world.spawn();
  const Entity child = fixture.world.spawn(oly::essentials2d::Position{4, 5}, oly::essentials2d::Rotation{0.25f}, oly::essentials2d::Scale{2, 2}, oly::essentials2d::Parent{group});

  fixture.step();

  const oly::essentials2d::WorldTransform& world = fixture.world.get<oly::essentials2d::WorldTransform>(child);

  CHECK(world.x == doctest::Approx(4));
  CHECK(world.y == doctest::Approx(5));
  CHECK(world.angle == doctest::Approx(0.25));
  CHECK(world.scaleX == doctest::Approx(2));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("non-uniform scale under rotation keeps no shear") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials2d::Position{0, 0}, oly::essentials2d::Rotation{HalfTurn}, oly::essentials2d::Scale{4, 1});
  const Entity child = fixture.world.spawn(oly::essentials2d::Position{0, 0}, oly::essentials2d::Scale{1, 2}, oly::essentials2d::Parent{parent});

  fixture.step();

  const oly::essentials2d::WorldTransform& world = fixture.world.get<oly::essentials2d::WorldTransform>(child);

  CHECK(world.scaleX == doctest::Approx(4));
  CHECK(world.scaleY == doctest::Approx(2));
  CHECK(world.angle == doctest::Approx(HalfTurn));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a child with WorldTransform and no Position is skipped by propagation") {
  Fixture fixture;
  const Entity parent = fixture.world.spawn(oly::essentials2d::Position{1, 2});
  const Entity child = fixture.world.spawn(oly::essentials2d::WorldTransform{}, oly::essentials2d::Parent{parent});

  fixture.step();

  CHECK(fixture.world.isAlive(child));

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

  fixture.world.get<oly::essentials2d::Position>(moved.root).x += 1;

  fixture.step();

  CHECK(sorted(fixture.world.resource<Recomputed>().lastStep) == sorted(moved.all));

  CHECK(fixture.world.get<oly::essentials2d::WorldTransform>(moved.leaf).x == doctest::Approx(4));
  CHECK(fixture.world.get<oly::essentials2d::WorldTransform>(still.leaf).x == doctest::Approx(3));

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

  const Entity root = fixture.world.spawn(oly::essentials2d::Position{0, 0}, oly::essentials2d::Rotation{HalfTurn});
  const Entity child = fixture.world.spawn(oly::essentials2d::Position{1, 0}, oly::essentials2d::Rotation{0.5f}, oly::essentials2d::Parent{root});

  fixture.step();
  fixture.step();

  fixture.world.remove<oly::essentials2d::Rotation>(child);

  fixture.step();

  CHECK(angleOf(fixture.world.get<oly::essentials2d::WorldTransform>(child)) == doctest::Approx(HalfTurn));

  CHECK(sorted(fixture.world.resource<Recomputed>().lastStep) == sorted({child}));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a root whose Position changed keeps its Rotation") {
  Fixture fixture;
  const Entity root = fixture.world.spawn(oly::essentials2d::Position{0, 0}, oly::essentials2d::Rotation{0.5f});

  fixture.step();
  fixture.step();

  fixture.world.get<oly::essentials2d::Position>(root).x = 5;

  fixture.step();

  const oly::essentials2d::WorldTransform& world = fixture.world.get<oly::essentials2d::WorldTransform>(root);

  CHECK(world.x == doctest::Approx(5));
  CHECK(angleOf(world) == doctest::Approx(0.5f));

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a child under a parent without WorldTransform is recomputed every step") {
  Fixture fixture;

  fixture.world.insertResource(Recomputed{});
  fixture.engine.addSystem<&collectRecomputed>(oly::app::UpdateAfter{}, "collectRecomputed");

  const Entity group = fixture.world.spawn();
  const Entity child = fixture.world.spawn(oly::essentials2d::Position{4, 5}, oly::essentials2d::Parent{group});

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
        parent = spawnBoth(oly::essentials2d::Position{0, 0});
        break;
      case 1:
        parent = spawnBoth(oly::essentials2d::Position{0, 0}, oly::essentials2d::Rotation{0.3f});
        break;
      case 2:
        parent = spawnBoth(oly::essentials2d::Position{0, 0}, oly::essentials2d::Scale{2, 2});
        break;
      default:
        parent = spawnBoth(oly::essentials2d::Position{0, 0}, oly::essentials2d::Rotation{0.6f}, oly::essentials2d::Scale{1.5f, 0.5f});
        break;
    }

    roots.push_back(parent);

    for (int level = 0; level < 3; ++level) {
      if (level == 0) {
        parent = spawnBoth(oly::essentials2d::Position{1, 0}, oly::essentials2d::Scale{1.2f, 0.8f}, oly::essentials2d::Parent{parent});
      } else if (level == 1) {
        parent = spawnBoth(oly::essentials2d::Position{1, 0}, oly::essentials2d::Parent{parent});
      } else {
        parent = spawnBoth(oly::essentials2d::Position{1, 0}, oly::essentials2d::Rotation{0.2f}, oly::essentials2d::Parent{parent});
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

          incremental.world.get<oly::essentials2d::Position>(entity).x = x;
          full.world.get<oly::essentials2d::Position>(entity).x = x;

          break;
        }
        case 1: {
          if (incremental.world.has<oly::essentials2d::Rotation>(entity)) {
            const oly::essentials2d::Rotation rotation = oly::essentials2d::Rotation{value()};

            incremental.world.get<oly::essentials2d::Rotation>(entity) = rotation;
            full.world.get<oly::essentials2d::Rotation>(entity) = rotation;
          }

          break;
        }
        case 2: {
          if (incremental.world.has<oly::essentials2d::Scale>(entity)) {
            const oly::essentials2d::Scale scale = oly::essentials2d::Scale{1 + value(), 1 + value()};

            incremental.world.get<oly::essentials2d::Scale>(entity) = scale;
            full.world.get<oly::essentials2d::Scale>(entity) = scale;
          }

          break;
        }
        case 3: {
          if (incremental.world.has<oly::essentials2d::Rotation>(entity)) {
            incremental.world.remove<oly::essentials2d::Rotation>(entity);
            full.world.remove<oly::essentials2d::Rotation>(entity);
          } else {
            const oly::essentials2d::Rotation rotation = oly::essentials2d::Rotation{value()};

            incremental.world.add(entity, rotation);
            full.world.add(entity, rotation);
          }

          break;
        }
        case 4: {
          const Entity child = pick(children);
          const oly::essentials2d::Parent parent{pick(roots)};

          incremental.world.add(child, parent);
          full.world.add(child, parent);

          break;
        }
        case 5: {
          if (incremental.world.has<oly::essentials2d::Parent>(entity)) {
            incremental.world.remove<oly::essentials2d::Parent>(entity);
            full.world.remove<oly::essentials2d::Parent>(entity);
          }

          break;
        }
        case 6: {
          oly::essentials2d::WorldTransform foreign = incremental.world.get<const oly::essentials2d::WorldTransform>(entity);
          foreign.x = value();

          incremental.world.get<oly::essentials2d::WorldTransform>(entity) = foreign;
          full.world.get<oly::essentials2d::WorldTransform>(entity) = foreign;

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
      const oly::essentials2d::WorldTransform& left = incremental.world.get<const oly::essentials2d::WorldTransform>(entity);
      const oly::essentials2d::WorldTransform& right = full.world.get<const oly::essentials2d::WorldTransform>(entity);

      REQUIRE_MESSAGE(std::memcmp(&left, &right, sizeof(oly::essentials2d::WorldTransform)) == 0, "step ", step, " entity ", entity.index);
    }
  }

  const auto hierarchy = incremental.plugin.checkHierarchy(incremental.world);

  CHECK_MESSAGE(hierarchy.has_value(), hierarchy.error_or(""));

  CHECK_INVARIANTS(incremental.world);
  CHECK_INVARIANTS(full.world);
}

TEST_CASE("propagateFrom updates a root, its child and its grandchild and leaves the others alone") {
  Fixture fixture;
  const Entity root = fixture.world.spawn(oly::essentials2d::Position{10, 0}, oly::essentials2d::Rotation{HalfTurn}, oly::essentials2d::Scale{2, 2});
  const Entity child = fixture.world.spawn(oly::essentials2d::Position{1, 0}, oly::essentials2d::Parent{root});
  const Entity grandchild = fixture.world.spawn(oly::essentials2d::Position{1, 0}, oly::essentials2d::Parent{child});
  const Entity other = fixture.world.spawn(oly::essentials2d::Position{3, 3});
  const Entity otherChild = fixture.world.spawn(oly::essentials2d::Position{1, 0}, oly::essentials2d::Parent{other});

  fixture.step();

  const oly::essentials2d::WorldTransform otherBefore = fixture.world.get<const oly::essentials2d::WorldTransform>(other);
  const oly::essentials2d::WorldTransform otherChildBefore = fixture.world.get<const oly::essentials2d::WorldTransform>(otherChild);
  const auto otherTick = fixture.world.changeTickOf<oly::essentials2d::WorldTransform>(other);
  const auto otherChildTick = fixture.world.changeTickOf<oly::essentials2d::WorldTransform>(otherChild);

  fixture.world.get<oly::essentials2d::Position>(root) = oly::essentials2d::Position{20, 5};
  fixture.world.get<oly::essentials2d::Position>(other) = oly::essentials2d::Position{7, 7};

  const std::array<Entity, 1> roots{root};

  oly::essentials2d::propagateFrom(fixture.world, roots);

  const auto& rootWorld = fixture.world.get<const oly::essentials2d::WorldTransform>(root);
  const auto& childWorld = fixture.world.get<const oly::essentials2d::WorldTransform>(child);
  const auto& grandchildWorld = fixture.world.get<const oly::essentials2d::WorldTransform>(grandchild);

  CHECK(rootWorld.x == doctest::Approx(20));
  CHECK(rootWorld.y == doctest::Approx(5));

  CHECK(childWorld.x == doctest::Approx(20));
  CHECK(childWorld.y == doctest::Approx(7));

  CHECK(grandchildWorld.x == doctest::Approx(20));
  CHECK(grandchildWorld.y == doctest::Approx(9));

  CHECK(std::memcmp(&otherBefore, &fixture.world.get<const oly::essentials2d::WorldTransform>(other), sizeof(oly::essentials2d::WorldTransform)) == 0);
  CHECK(std::memcmp(&otherChildBefore, &fixture.world.get<const oly::essentials2d::WorldTransform>(otherChild), sizeof(oly::essentials2d::WorldTransform)) == 0);
  CHECK(fixture.world.changeTickOf<oly::essentials2d::WorldTransform>(other) == otherTick);
  CHECK(fixture.world.changeTickOf<oly::essentials2d::WorldTransform>(otherChild) == otherChildTick);

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("propagateFrom agrees with the propagation") {
  Fixture fixture;
  std::vector<Entity> all;
  const Entity root = fixture.world.spawn(oly::essentials2d::Position{1, 2}, oly::essentials2d::Rotation{0.4f}, oly::essentials2d::Scale{1.5f, 0.5f});
  std::vector<Entity> level{root};
  float seed = 0.0f;

  all.push_back(root);

  for (int depth = 0; depth < 3; ++depth) {
    std::vector<Entity> next;

    for (const Entity parent : level) {
      for (int index = 0; index < 3; ++index) {
        seed += 1.0f;

        const Entity child = fixture.world.spawn(oly::essentials2d::Position{seed, -seed / 3}, oly::essentials2d::Rotation{seed / 7}, oly::essentials2d::Scale{1 + seed / 50, 1 - seed / 90}, oly::essentials2d::Parent{parent});

        next.push_back(child);
        all.push_back(child);
      }
    }

    level = next;
  }

  fixture.step();

  fixture.world.get<oly::essentials2d::Position>(root) = oly::essentials2d::Position{-6, 4};

  const std::array<Entity, 1> roots{root};

  oly::essentials2d::propagateFrom(fixture.world, roots);

  std::vector<oly::essentials2d::WorldTransform> direct;

  for (const Entity entity : all) {
    direct.push_back(fixture.world.get<const oly::essentials2d::WorldTransform>(entity));
  }

  fixture.step();

  for (size_t index = 0; index < all.size(); ++index) {
    const oly::essentials2d::WorldTransform& stepped = fixture.world.get<const oly::essentials2d::WorldTransform>(all[index]);

    CHECK_MESSAGE(std::memcmp(&direct[index], &stepped, sizeof(oly::essentials2d::WorldTransform)) == 0, "entity ", all[index].index);
  }

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("propagateFrom keeps the WorldTransform of an entity without Position") {
  Fixture fixture;
  const Entity root = fixture.world.spawn(oly::essentials2d::WorldTransform{3, 4, 0, 1, 1});
  const Entity child = fixture.world.spawn(oly::essentials2d::Position{1, 0}, oly::essentials2d::Parent{root});
  const std::array<Entity, 1> roots{root};

  oly::essentials2d::propagateFrom(fixture.world, roots);

  const auto& rootWorld = fixture.world.get<const oly::essentials2d::WorldTransform>(root);
  const auto& childWorld = fixture.world.get<const oly::essentials2d::WorldTransform>(child);

  CHECK(rootWorld.x == doctest::Approx(3));
  CHECK(rootWorld.y == doctest::Approx(4));

  CHECK(childWorld.x == doctest::Approx(4));
  CHECK(childWorld.y == doctest::Approx(4));

  CHECK_INVARIANTS(fixture.world);
}
