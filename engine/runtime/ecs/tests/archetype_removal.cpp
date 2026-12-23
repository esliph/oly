#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>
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

  template <int Index>
  struct Mutation {};

  template <size_t... Indices>
  std::array<oly::ecs::ComponentId, sizeof...(Indices)> mutationIdsOf(std::index_sequence<Indices...>) {
    return {oly::ecs::componentId<Mutation<static_cast<int>(Indices)>>()...};
  }

  // The id of the archetype whose signature is exactly `components`, or UINT32_MAX.
  uint32_t idOf(const oly::ecs::World& world, std::vector<oly::ecs::ComponentId> components) {
    std::sort(components.begin(), components.end());

    for (const oly::ecs::ArchetypeStats& archetype : oly::ecs::stats(world).archetypes) {
      if (archetype.signature == components) {
        return archetype.id;
      }
    }

    return UINT32_MAX;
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
  const auto& byId = world.queryById({.read = {oly::ecs::componentId<Value>()}});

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

  const auto& withoutRed = world.queryById({.read = {}, .without = {oly::ecs::componentId<Red>()}});

  CHECK(withoutRed.matchedCount() == 2);
  CHECK_INVARIANTS(world);
  CHECK(world.isAlive(kept));
}

TEST_CASE("a removed id is reused lowest first") {
  oly::ecs::World world;
  const oly::ecs::ComponentId red = oly::ecs::componentId<Red>(), green = oly::ecs::componentId<Green>(), blue = oly::ecs::componentId<Blue>();

  const oly::ecs::Entity first = world.spawn(Red{});
  const oly::ecs::Entity second = world.spawn(Green{});

  world.spawn(Blue{});

  CHECK(idOf(world, {red}) == 1);
  CHECK(idOf(world, {green}) == 2);
  CHECK(idOf(world, {blue}) == 3);

  world.destroy(second);
  world.destroy(first);
  collect(world, 1);

  CHECK(oly::ecs::archetypeCount(world) == 2);

  world.spawn(Blue{}, Red{});
  world.spawn(Blue{}, Green{});
  world.spawn(Red{}, Green{});

  CHECK_INVARIANTS(world);

  CHECK(idOf(world, {blue, red}) == 1);
  CHECK(idOf(world, {blue, green}) == 2);
  CHECK(idOf(world, {red, green}) == 4);
}

TEST_CASE("archetypes_ does not grow with the combinations ever seen") {
  constexpr size_t TagCount = 8;
  const std::array<oly::ecs::ComponentId, TagCount> tags = mutationIdsOf(std::make_index_sequence<TagCount>());
  oly::ecs::World world;

  for (size_t round = 0; round < 100; ++round) {
    const oly::ecs::Entity entity = world.spawn();

    world.addById(entity, tags[round % TagCount], nullptr);
    world.addById(entity, tags[(round / TagCount + 1) % TagCount], nullptr);
    world.destroy(entity);
    collect(world, 1);

    for (const oly::ecs::ArchetypeStats& archetype : oly::ecs::stats(world).archetypes) {
      CHECK(archetype.id <= 2);
    }
  }
}

TEST_CASE("queries created before and after visit tables in ascending id") {
  oly::ecs::World world;
  auto& earlyTyped = world.query<const Value>();
  auto& earlyById = world.queryById({.read = {oly::ecs::componentId<Value>()}});

  const oly::ecs::Entity first = world.spawn(Value{1}, Red{});
  const oly::ecs::Entity second = world.spawn(Value{2}, Green{});
  const oly::ecs::Entity third = world.spawn(Value{3}, Blue{});
  const oly::ecs::Entity fourth = world.spawn(Value{4}, Blue{}, Red{});

  world.destroy(first);
  world.destroy(second);
  collect(world, 1);

  const oly::ecs::Entity recreated = world.spawn(Value{5}, Green{}, Red{});

  CHECK_INVARIANTS(world);

  auto& lateTyped = world.query<const Value>(oly::ecs::Without<Wide>{});
  auto& lateById = world.queryById({.read = {oly::ecs::componentId<Value>()}, .without = {oly::ecs::componentId<Wide>()}});
  const std::vector<oly::ecs::Entity> expected{recreated, third, fourth};

  const auto visitedBy = [](auto& query) {
    std::vector<oly::ecs::Entity> visited;

    query.each([&](oly::ecs::Entity entity, const Value&) { visited.push_back(entity); });

    return visited;
  };

  CHECK(visitedBy(earlyTyped) == expected);
  CHECK(visitedBy(lateTyped) == expected);

  std::vector<oly::ecs::Entity> byIdEarly, byIdLate;

  earlyById.eachBlock([&](const oly::ecs::BlockById& block) { byIdEarly.insert(byIdEarly.end(), block.entities().begin(), block.entities().end()); });
  lateById.eachBlock([&](const oly::ecs::BlockById& block) { byIdLate.insert(byIdLate.end(), block.entities().begin(), block.entities().end()); });

  CHECK(byIdEarly == expected);
  CHECK(byIdLate == expected);

  std::vector<oly::ecs::RowBlock> earlyBlocks, lateBlocks;

  earlyTyped.collectBlocks(16, earlyBlocks);
  lateTyped.collectBlocks(16, lateBlocks);

  REQUIRE(earlyBlocks.size() == 3);
  REQUIRE(lateBlocks.size() == 3);

  for (size_t index = 0; index < 3; ++index) {
    CHECK(earlyTyped.entitiesOf(earlyBlocks[index])[0] == expected[index]);
    CHECK(lateTyped.entitiesOf(lateBlocks[index])[0] == expected[index]);
  }
}

TEST_CASE("a query with no with component after a removal matches the live archetypes without the component in ascending id") {
  oly::ecs::World world;
  const oly::ecs::Entity removed = world.spawn(Value{1}, Red{});
  const oly::ecs::Entity withRed = world.spawn(Value{2}, Green{}, Red{});
  const oly::ecs::Entity keptGreen = world.spawn(Value{3}, Green{});
  const oly::ecs::Entity keptBlue = world.spawn(Value{4}, Blue{});

  world.destroy(removed);
  collect(world, 1);

  const oly::ecs::Entity recreated = world.spawn(Value{5}, Red{}, Blue{});

  auto& withoutGreen = world.queryById({.without = {oly::ecs::componentId<Green>()}});
  std::vector<oly::ecs::Entity> visited;

  withoutGreen.eachBlock([&](const oly::ecs::BlockById& block) { visited.insert(visited.end(), block.entities().begin(), block.entities().end()); });

  CHECK_INVARIANTS(world);
  CHECK(visited == std::vector<oly::ecs::Entity>{recreated, keptBlue});
  CHECK(world.isAlive(withRed));
  CHECK(world.isAlive(keptGreen));
}

TEST_CASE("collectBlocks after a collection covers each live row once") {
  oly::ecs::World world;
  const oly::ecs::Entity removed = world.spawn(Value{1}, Red{});
  std::vector<oly::ecs::Entity> kept;

  for (uint64_t index = 0; index < 5; ++index) {
    kept.push_back(world.spawn(Value{10 + index}, Green{}));
    kept.push_back(world.spawn(Value{20 + index}, Blue{}));
  }

  auto& query = world.query<const Value>();
  std::vector<oly::ecs::RowBlock> blocks;

  query.collectBlocks(2, blocks);

  CHECK(blocks.size() == 7);

  world.destroy(removed);
  collect(world, 1);

  query.collectBlocks(2, blocks);

  std::vector<oly::ecs::Entity> visited;

  {
    const auto guard = query.iterationGuard();

    for (const oly::ecs::RowBlock& block : blocks) {
      query.eachIn(block, [&](oly::ecs::Entity entity, const Value&) { visited.push_back(entity); });
    }
  }

  std::sort(visited.begin(), visited.end(), [](oly::ecs::Entity left, oly::ecs::Entity right) static { return left.index < right.index; });

  CHECK(blocks.size() == 6);
  CHECK(visited == kept);
}

TEST_CASE("a reused id shares nothing with the archetype that held it") {
  oly::ecs::World world;
  const oly::ecs::Entity removed = world.spawn(Red{}, Value{1});

  world.spawn(Green{});

  auto& redQuery = world.query<const Value>(oly::ecs::With<Red>{});

  world.destroy(removed);
  collect(world, 1);

  const oly::ecs::Entity reborn = world.spawn(Blue{});

  CHECK_INVARIANTS(world);
  CHECK(oly::ecs::stats(world).archetypes.size() == 3);
  CHECK(redQuery.matchedCount() == 0);
  CHECK_FALSE(world.has<Red>(reborn));
}

TEST_CASE("a jump edge does not follow a reused id") {
  oly::ecs::World world;
  const oly::ecs::Entity first = world.spawn(Blue{});
  const oly::ecs::Entity second = world.spawn(Blue{});

  oly::ecs::CommandBuffer commands = world.commands();

  commands.add(first, Red{});
  commands.add(first, Green{});

  world.flush(commands);

  world.destroy(first);
  collect(world, 1);

  const oly::ecs::Entity occupant = world.spawn(Value{1});

  CHECK_INVARIANTS(world);

  commands = world.commands();
  commands.add(second, Value{2});
  commands.add(second, Red{});

  world.flush(commands);

  CHECK_INVARIANTS(world);
  CHECK(world.has<Value>(second));
  CHECK_FALSE(world.has<Green>(second));
  CHECK(world.has<Value>(occupant));
}

TEST_CASE("ids freed in ascending destroy order are still reused lowest first") {
  oly::ecs::World world;
  const oly::ecs::Entity first = world.spawn(Red{});
  const oly::ecs::Entity second = world.spawn(Green{});

  world.spawn(Blue{});

  world.destroy(first);
  world.destroy(second);
  collect(world, 1);

  world.spawn(Value{1});

  CHECK(idOf(world, {oly::ecs::componentId<Value>()}) == 1);
  CHECK_INVARIANTS(world);
}
