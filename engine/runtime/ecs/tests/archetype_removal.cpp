#include <doctest/doctest.h>

#include <cstdint>
#include <vector>

#include "components.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/ecs/observer.hpp"
#include "oly/ecs/world.hpp"

namespace {
  struct Red {};
  struct Green {};
  struct Blue {};
  struct Value {
    uint64_t number;
  };

  void collect(oly::ecs::World& world, uint32_t idleCollections) {
    world.collectArchetypes(idleCollections);
    CHECK_INVARIANTS(world);
  }

  void countCall(oly::ecs::ObserverContext& context) {
    ++*static_cast<uint32_t*>(context.userData());
  }
}

TEST_CASE("an archetype empty for K collections is removed") {
  oly::ecs::World world;
  const oly::ecs::Entity entity = world.spawn(Red{});
  world.destroy(entity);
  CHECK_INVARIANTS(world);

  collect(world, 3);
  collect(world, 3);
  CHECK(oly::ecs::archetypeCount(world) == 2);

  collect(world, 3);
  CHECK(oly::ecs::archetypeCount(world) == 1);
  CHECK(oly::ecs::archetypeRemovalCount(world) == 1);
}

TEST_CASE("an archetype that refills before K is kept") {
  oly::ecs::World world;
  world.destroy(world.spawn(Red{}));
  collect(world, 3);
  collect(world, 3);

  world.spawn(Red{});
  CHECK_INVARIANTS(world);

  for (uint32_t round = 0; round < 5; ++round) {
    collect(world, 3);
  }

  CHECK(oly::ecs::archetypeCount(world) == 2);
  CHECK(oly::ecs::archetypeRemovalCount(world) == 0);
}

TEST_CASE("an archetype that refills and empties again counts from its last emptying") {
  oly::ecs::World world;
  world.destroy(world.spawn(Red{}));
  collect(world, 3);
  collect(world, 3);

  world.destroy(world.spawn(Red{}));
  collect(world, 3);
  collect(world, 3);
  CHECK(oly::ecs::archetypeCount(world) == 2);

  collect(world, 3);
  CHECK(oly::ecs::archetypeCount(world) == 1);
  CHECK(oly::ecs::archetypeRemovalCount(world) == 1);
}

TEST_CASE("an archetype that left the idle list when it refilled is collected after it empties again") {
  oly::ecs::World world;
  world.destroy(world.spawn(Red{}));
  collect(world, 3);
  collect(world, 3);

  const oly::ecs::Entity entity = world.spawn(Red{});
  collect(world, 3);
  world.destroy(entity);
  CHECK_INVARIANTS(world);

  for (uint32_t round = 0; round < 3; ++round) {
    collect(world, 3);
  }

  CHECK(oly::ecs::archetypeCount(world) == 1);
  CHECK(oly::ecs::archetypeRemovalCount(world) == 1);
}

TEST_CASE("the empty archetype is never removed") {
  oly::ecs::World world;
  world.destroy(world.spawn());

  for (uint32_t round = 0; round < 10; ++round) {
    collect(world, 1);
  }

  CHECK(oly::ecs::archetypeCount(world) == 1);
  CHECK(oly::ecs::archetypeRemovalCount(world) == 0);
}

TEST_CASE("K = 0 never removes") {
  oly::ecs::World world;
  world.destroy(world.spawn(Red{}));

  for (uint32_t round = 0; round < 10; ++round) {
    collect(world, 0);
  }

  CHECK(oly::ecs::archetypeCount(world) == 2);
}

TEST_CASE("an archetype created by an edge and never filled is removed") {
  oly::ecs::World world;
  const oly::ecs::Entity entity = world.spawn();
  world.add(entity, Red{});
  world.remove<Red>(entity);
  CHECK_INVARIANTS(world);

  collect(world, 2);
  collect(world, 2);
  CHECK(oly::ecs::archetypeCount(world) == 1);

  world.add(entity, Red{});
  CHECK_INVARIANTS(world);
  CHECK(world.has<Red>(entity));
}

TEST_CASE("edges into a removed archetype are cleared") {
  oly::ecs::World world;
  const oly::ecs::Entity entity = world.spawn(Red{});
  world.add(entity, Green{});
  world.remove<Green>(entity);
  CHECK_INVARIANTS(world);

  collect(world, 1);
  CHECK(oly::ecs::archetypeCount(world) == 2);

  world.add(entity, Green{});
  CHECK_INVARIANTS(world);
  CHECK(world.has<Green>(entity));
  CHECK(world.has<Red>(entity));
}

TEST_CASE("implication edges are cleared both ways") {
  oly::ecs::World world;
  world.imply<Red, Value>();

  const oly::ecs::Entity first = world.spawn();
  world.add(first, Red{});
  CHECK(world.has<Value>(first));
  world.destroy(first);
  CHECK_INVARIANTS(world);

  collect(world, 1);
  CHECK(oly::ecs::archetypeCount(world) == 1);

  const oly::ecs::Entity second = world.spawn();
  world.add(second, Red{});
  CHECK_INVARIANTS(world);
  CHECK(world.has<Value>(second));
}

TEST_CASE("jump edges are cleared") {
  oly::ecs::World world;
  const oly::ecs::Entity first = world.spawn(Blue{});
  const oly::ecs::Entity second = world.spawn(Blue{});

  oly::ecs::CommandBuffer commands = world.commands();
  commands.add(first, Red{});
  commands.add(first, Green{});
  world.flush(commands);
  CHECK_INVARIANTS(world);

  world.destroy(first);
  collect(world, 1);
  CHECK(oly::ecs::archetypeRemovalCount(world) == 1);

  commands = world.commands();
  commands.add(second, Red{});
  commands.add(second, Green{});
  world.flush(commands);
  CHECK_INVARIANTS(world);
  CHECK(world.has<Red>(second));
  CHECK(world.has<Green>(second));
}

TEST_CASE("a query drops a removed archetype") {
  oly::ecs::World world;
  const oly::ecs::Entity kept = world.spawn(Value{1});
  const oly::ecs::Entity removed = world.spawn(Value{2}, Red{});
  auto& typed = world.query<const Value>();
  auto& byId = world.queryById({.read = {oly::ecs::componentId<Value>()}});
  CHECK(typed.matchedCount() == 2);
  CHECK(byId.matchedCount() == 2);

  world.destroy(removed);
  collect(world, 1);

  CHECK(typed.matchedCount() == 1);
  CHECK(byId.matchedCount() == 1);

  std::vector<oly::ecs::Entity> visited;
  typed.each([&](oly::ecs::Entity entity, const Value&) { visited.push_back(entity); });
  CHECK(visited == std::vector<oly::ecs::Entity>{kept});
}

TEST_CASE("observer flags after a removal") {
  oly::ecs::World world;
  world.destroy(world.spawn(Red{}));
  collect(world, 1);
  CHECK(oly::ecs::archetypeCount(world) == 1);

  uint32_t calls = 0;
  const oly::ecs::ObserverId observer = world.onAdd<Red>(&countCall, &calls);
  CHECK_INVARIANTS(world);

  const oly::ecs::Entity entity = world.spawn();
  world.add(entity, Red{});
  CHECK(calls == 1);

  world.removeObserver(observer);
  CHECK_INVARIANTS(world);
}

TEST_CASE("stats skip removed archetypes") {
  oly::ecs::World world;
  world.spawn(Value{1});
  world.destroy(world.spawn(Value{2}, Red{}));
  collect(world, 1);

  const oly::ecs::WorldStats worldStats = oly::ecs::stats(world);
  CHECK(worldStats.archetypes.size() == oly::ecs::archetypeCount(world));
  CHECK(worldStats.archetypeRemovals == 1);

  for (const oly::ecs::ArchetypeStats& archetype : worldStats.archetypes) {
    CHECK(archetype.signature.size() != 2);
  }
}

TEST_CASE("an image and a query without a with component skip a removed archetype") {
  oly::ecs::World world;
  const oly::ecs::Entity kept = world.spawn(Value{1});
  world.destroy(world.spawn(Value{2}, Red{}));
  collect(world, 1);
  CHECK(oly::ecs::archetypeCount(world) == 2);

  const oly::ecs::WorldImage image = world.image();
  CHECK(image.archetypes.size() == 2);

  auto& withoutRed = world.queryById({.read = {}, .without = {oly::ecs::componentId<Red>()}});
  CHECK(withoutRed.matchedCount() == 2);
  CHECK_INVARIANTS(world);
  CHECK(world.isAlive(kept));
}
