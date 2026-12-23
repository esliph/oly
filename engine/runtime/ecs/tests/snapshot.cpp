#include "oly/ecs/snapshot.hpp"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <vector>

#include "components.hpp"
#include "oly/core/identity.hpp"
#include "oly/core/stable_id.hpp"
#include "oly/ecs/detail/test_access.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/ecs/resource.hpp"
#include "oly/ecs/world.hpp"

namespace {

  struct Wallet;

}

template <>
struct oly::core::Identity<Wallet> {
  static constexpr std::string_view qualifiedName = "tests::SnapshotWallet";
};

namespace {

  struct Wallet {
    uint64_t coins;
  };

  struct Count {
    int value = 0;
  };

  struct Late {
    uint32_t value;
  };

  std::vector<oly::ecs::Entity> visitOrder(oly::ecs::World& world) {
    std::vector<oly::ecs::Entity> order;

    world.query<const A>().each([&](oly::ecs::Entity entity, const A&) { order.push_back(entity); });

    return order;
  }

  void countAdd(oly::ecs::ObserverContext& context) {
    ++static_cast<Count*>(context.userData())->value;
  }

}

TEST_CASE("restore keeps the entity ids, generations and free list") {
  oly::ecs::World source;
  std::vector<oly::ecs::Entity> entities;

  for (uint64_t index = 0; index < 5; ++index) {
    entities.push_back(source.spawn(A{index}));
  }

  source.destroy(entities[1]);
  source.destroy(entities[3]);

  CHECK_INVARIANTS(source);

  oly::ecs::World target;

  target.restore(source.image());

  for (const size_t index : {0, 2, 4}) {
    CHECK(target.isAlive(entities[index]));
    CHECK(target.get<A>(entities[index]).value == index);
  }

  CHECK_FALSE(target.isAlive(entities[1]));
  CHECK_FALSE(target.isAlive(entities[3]));
  CHECK(target.slotCount() == source.slotCount());

  for (int spawned = 0; spawned < 2; ++spawned) {
    CHECK(target.spawn() == source.spawn());
  }

  CHECK_INVARIANTS(target);
}

TEST_CASE("restore keeps the archetypes in creation order, empty ones included") {
  oly::ecs::World source;
  const oly::ecs::Entity onlyB = source.spawn(B{1, 2});

  source.spawn(A{1}, B{3, 4}, Tag{});
  source.spawn(A{2});
  source.destroy(onlyB);

  CHECK_INVARIANTS(source);

  oly::ecs::World target;

  target.restore(source.image());

  const oly::ecs::WorldStats sourceStats = oly::ecs::stats(source);
  const oly::ecs::WorldStats targetStats = oly::ecs::stats(target);

  REQUIRE(targetStats.archetypeCount == sourceStats.archetypeCount);

  for (size_t index = 0; index < sourceStats.archetypes.size(); ++index) {
    CHECK(targetStats.archetypes[index].signature == sourceStats.archetypes[index].signature);
    CHECK(targetStats.archetypes[index].count == sourceStats.archetypes[index].count);
  }

  CHECK_INVARIANTS(target);
}

TEST_CASE("restore keeps the row order of each archetype") {
  oly::ecs::World source;
  std::vector<oly::ecs::Entity> entities;

  for (uint64_t index = 0; index < 20; ++index) {
    entities.push_back(source.spawn(A{index}));
  }

  source.destroy(entities[2]);
  source.destroy(entities[11]);

  oly::ecs::World target;

  target.restore(source.image());

  CHECK(visitOrder(target) == visitOrder(source));
  CHECK_INVARIANTS(target);
}

TEST_CASE("a query created before restore sees the restored rows") {
  oly::ecs::World source;

  for (uint64_t index = 0; index < 6; ++index) {
    source.spawn(A{index});
    source.spawn(A{index}, B{index, index});
  }

  oly::ecs::World target;
  auto& query = target.query<const A>();
  uint64_t sum = 0;

  query.each([&](const A& component) { sum += component.value; });

  REQUIRE(sum == 0);

  target.restore(source.image());

  std::vector<oly::ecs::Entity> seen;

  query.each([&](oly::ecs::Entity entity, const A&) { seen.push_back(entity); });

  CHECK(seen == visitOrder(source));
  CHECK(seen.size() == 12);
  CHECK_INVARIANTS(target);
}

TEST_CASE("restore runs no observer") {
  oly::ecs::World source;

  source.spawn(A{1}, B{1, 1});

  oly::ecs::World target;
  Count count;

  target.onAdd<A>(countAdd, &count);

  target.restore(source.image());

  CHECK(count.value == 0);
  CHECK_INVARIANTS(target);

  target.spawn(A{2});

  CHECK(count.value == 1);
}

TEST_CASE("a retired slot stays retired") {
  oly::ecs::World source;
  const oly::ecs::Entity first = source.spawn(A{1});
  const oly::ecs::Entity second = source.spawn(A{2});

  oly::ecs::detail::EntityStoreTestAccess::setGeneration(oly::ecs::detail::WorldTestAccess::store(source), first.index, UINT32_MAX - 1);
  source.destroy(oly::ecs::Entity{first.index, UINT32_MAX - 1});

  CHECK_INVARIANTS(source);

  oly::ecs::World target;

  target.restore(source.image());

  CHECK_FALSE(target.isAlive(oly::ecs::Entity{first.index, UINT32_MAX}));
  CHECK(target.isAlive(second));
  CHECK(target.spawn().index != first.index);
  CHECK_INVARIANTS(target);
}

TEST_CASE("restoreResource inserts a missing resource and overwrites an inserted one") {
  oly::ecs::World world;
  const uint64_t first = 41;
  const uint64_t second = 99;

  world.restoreResource(oly::ecs::resourceId<Wallet>(), std::as_bytes(std::span(&first, 1)));

  REQUIRE(world.tryResource<Wallet>() != nullptr);
  CHECK(world.resource<Wallet>().coins == 41);
  CHECK(world.insertedResources().size() == 1);

  const Wallet& address = world.resource<Wallet>();

  world.restoreResource(oly::ecs::resourceId<Wallet>(), std::as_bytes(std::span(&second, 1)));

  CHECK(&world.resource<Wallet>() == &address);
  CHECK(address.coins == 99);
  CHECK_INVARIANTS(world);
}

TEST_CASE("restore keeps the values of every column, with a tag between the data components") {
  const oly::ecs::ComponentId tagId = oly::ecs::componentId<Tag>();
  const oly::ecs::ComponentId lateId = oly::ecs::componentId<Late>();

  REQUIRE(tagId < lateId);

  oly::ecs::World source;
  std::vector<oly::ecs::Entity> entities;

  for (uint64_t index = 0; index < 10; ++index) {
    entities.push_back(source.spawn(A{index}, Tag{}, B{index + 100, index + 200}, Late{static_cast<uint32_t>(index + 300)}));
    source.spawn(B{index, index * 2});
  }

  oly::ecs::World target;

  target.restore(source.image());

  for (uint64_t index = 0; index < 10; ++index) {
    CHECK(target.get<A>(entities[index]).value == index);
    CHECK(target.get<B>(entities[index]).first == index + 100);
    CHECK(target.get<B>(entities[index]).second == index + 200);
    CHECK(target.get<Late>(entities[index]).value == index + 300);
    CHECK(target.has<Tag>(entities[index]));
  }

  uint64_t sum = 0;

  target.query<const B>().each([&](const B& component) { sum += component.first; });

  CHECK(sum == 10 * 100 + 45 + 45);
  CHECK_INVARIANTS(target);
}

TEST_CASE("a restored World keeps working: destroy, add, remove and spawn") {
  oly::ecs::World source;
  std::vector<oly::ecs::Entity> entities;

  for (uint64_t index = 0; index < 70; ++index) {
    entities.push_back(source.spawn(A{index}));
  }

  for (uint64_t index = 0; index < 5; ++index) {
    source.spawn(A{index}, B{index, index});
  }

  oly::ecs::World target;

  target.restore(source.image());

  target.destroy(entities[0]);

  CHECK_INVARIANTS(target);

  target.destroy(entities[35]);

  CHECK_INVARIANTS(target);

  target.destroy(entities[69]);

  CHECK_INVARIANTS(target);

  target.add(entities[1], B{7, 8});

  CHECK_INVARIANTS(target);

  target.remove<A>(entities[2]);

  CHECK_INVARIANTS(target);

  for (uint64_t index = 0; index < 80; ++index) {
    target.spawn(A{1000 + index});
  }

  CHECK_INVARIANTS(target);
  CHECK(target.get<B>(entities[1]).second == 8);
  CHECK(target.get<A>(entities[36]).value == 36);
}

TEST_CASE("the free list of a restored World hands out the same slots in the same order") {
  oly::ecs::World source;
  std::vector<oly::ecs::Entity> entities;

  for (uint64_t index = 0; index < 12; ++index) {
    entities.push_back(source.spawn(A{index}));
  }

  for (const size_t index : {7, 3, 11, 0, 5}) {
    source.destroy(entities[index]);
  }

  oly::ecs::World target;

  target.restore(source.image());

  for (int spawned = 0; spawned < 8; ++spawned) {
    CHECK(target.spawn() == source.spawn());
  }

  CHECK_INVARIANTS(target);
}

TEST_CASE("an image lists live archetypes in ascending id with their marks") {
  oly::ecs::World world;
  const oly::ecs::Entity first = world.spawn(A{1});
  const oly::ecs::Entity second = world.spawn(B{1, 2});

  world.spawn(A{2}, Tag{});

  world.destroy(first);
  world.collectArchetypes(1);
  world.destroy(second);
  world.collectArchetypes(5);

  CHECK_INVARIANTS(world);

  const oly::ecs::WorldImage image = world.image();

  REQUIRE(image.archetypes.size() == 3);
  CHECK(image.archetypes[0].id == 0);
  CHECK(image.archetypes[1].id == 2);
  CHECK(image.archetypes[2].id == 3);
  CHECK(image.archetypeSlots == 4);
  CHECK(image.collections == 2);
  CHECK(image.archetypes[1].emptySince == 1);
}

TEST_CASE("a restored World removes and reuses like the original") {
  const auto operate = [](oly::ecs::World& world) {
    world.collectArchetypes(3);
    world.collectArchetypes(3);

    const oly::ecs::Entity reusing = world.spawn(A{5}, B{5, 6}, Tag{});

    world.spawn(B{7, 8}, Tag{});

    return reusing;
  };

  oly::ecs::World source;
  const oly::ecs::Entity onlyA = source.spawn(A{1});
  const oly::ecs::Entity onlyB = source.spawn(B{1, 2});

  source.spawn(A{3}, Tag{});
  source.spawn(A{4}, B{4, 5});

  source.destroy(onlyA);

  for (int call = 0; call < 3; ++call) {
    source.collectArchetypes(3);
  }

  source.destroy(onlyB);
  source.collectArchetypes(3);

  CHECK_INVARIANTS(source);

  oly::ecs::World target;
  auto& targetQuery = target.query<const A>();

  target.restore(source.image());

  CHECK_INVARIANTS(target);

  const oly::ecs::Entity sourceReusing = operate(source);
  const oly::ecs::Entity targetReusing = operate(target);

  CHECK_INVARIANTS(source);
  CHECK_INVARIANTS(target);

  CHECK(sourceReusing == targetReusing);

  const oly::ecs::WorldStats sourceStats = oly::ecs::stats(source);
  const oly::ecs::WorldStats targetStats = oly::ecs::stats(target);

  REQUIRE(sourceStats.archetypes.size() == targetStats.archetypes.size());

  for (size_t index = 0; index < sourceStats.archetypes.size(); ++index) {
    CHECK(sourceStats.archetypes[index].id == targetStats.archetypes[index].id);
    CHECK(sourceStats.archetypes[index].signature == targetStats.archetypes[index].signature);
  }

  std::vector<oly::ecs::Entity> sourceOrder, targetOrder;

  source.query<const A>().each([&](oly::ecs::Entity entity, const A&) { sourceOrder.push_back(entity); });
  targetQuery.each([&](oly::ecs::Entity entity, const A&) { targetOrder.push_back(entity); });

  CHECK(sourceOrder.size() == 3);
  CHECK(sourceOrder == targetOrder);
}

TEST_CASE("a restored World reuses several free ids lowest first, one of them past the last live archetype") {
  oly::ecs::World source;
  const oly::ecs::Entity onlyA = source.spawn(A{1});
  const oly::ecs::Entity onlyB = source.spawn(B{1, 2});

  source.spawn(Tag{});
  source.spawn(A{2}, B{3, 4});

  const oly::ecs::Entity onlyWide = source.spawn(Wide{});

  source.destroy(onlyA);
  source.destroy(onlyB);
  source.destroy(onlyWide);
  source.collectArchetypes(1);

  CHECK(oly::ecs::stats(source).archetypes.size() == 3);

  oly::ecs::World target;

  target.restore(source.image());

  CHECK_INVARIANTS(target);

  for (oly::ecs::World* world : {&source, &target}) {
    world->spawn(A{5}, Tag{});
    world->spawn(B{5, 6}, Tag{});
    world->spawn(A{7}, Wide{});

    CHECK_INVARIANTS(*world);
  }

  const oly::ecs::WorldStats sourceStats = oly::ecs::stats(source);
  const oly::ecs::WorldStats targetStats = oly::ecs::stats(target);

  REQUIRE(sourceStats.archetypes.size() == targetStats.archetypes.size());
  CHECK(sourceStats.archetypes.size() == 6);

  for (size_t index = 0; index < sourceStats.archetypes.size(); ++index) {
    CHECK(sourceStats.archetypes[index].id == targetStats.archetypes[index].id);
    CHECK(sourceStats.archetypes[index].signature == targetStats.archetypes[index].signature);
  }

  CHECK(sourceStats.archetypes[5].id == 5);
}
