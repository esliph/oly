#include <doctest/doctest.h>

#include <numbers>
#include <string>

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

  CHECK(phaseNames(fixture.engine.flushTimings()) == std::vector<std::string>{"oly::app::RebuildDerived", "oly::app::UpdateBefore", "oly::app::Update", "oly::essentials2d::Propagation", "oly::app::UpdateAfter", "oly::app::Render"});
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
  std::string why;
  CHECK_MESSAGE(fixture.plugin.checkHierarchy(fixture.world, &why), why);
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
