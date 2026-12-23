#include <doctest/doctest.h>

#include <cstdint>
#include <set>
#include <span>
#include <vector>

#include "components.hpp"
#include "oly/ecs/world.hpp"

namespace {

  void spawnTwoTables(oly::ecs::World& world) {
    for (uint64_t index = 0; index < 5; ++index) {
      world.spawn(A{index});

      CHECK_INVARIANTS(world);
    }

    for (uint64_t index = 0; index < 3; ++index) {
      world.spawn(A{100 + index}, B{index, 2 * index});

      CHECK_INVARIANTS(world);
    }
  }

}

TEST_CASE("same instance for the same combination; filters change the key") {
  oly::ecs::World world;

  auto& firstQuery = world.query<A, const B>();
  auto& secondQuery = world.query<A, const B>();

  CHECK(&firstQuery == &secondQuery);
  CHECK(static_cast<void*>(&world.query<A, const B>(oly::ecs::Without<Tag>{})) != static_cast<void*>(&firstQuery));
  CHECK(static_cast<void*>(&world.query<A, B>()) != static_cast<void*>(&firstQuery)); // constness is part of the key
}

TEST_CASE("archetypes created before and after the query; with/without of a tag") {
  oly::ecs::World world;

  world.spawn(A{1});
  world.spawn(A{2}, Tag{});

  const auto& all = world.query<A>();
  const auto& tagged = world.query<A>(oly::ecs::With<Tag>{});
  const auto& untagged = world.query<A>(oly::ecs::Without<Tag>{});

  world.spawn(A{3}, B{0, 0});
  world.spawn(A{4}, B{0, 0}, Tag{});

  CHECK(all.matchedCount() == 4);
  CHECK(tagged.matchedCount() == 2);
  CHECK(untagged.matchedCount() == 2);
  CHECK_INVARIANTS(world);
}

TEST_CASE("query created before any archetype with its types exists") {
  oly::ecs::World world;
  const auto& query = world.query<A, B>();

  CHECK(query.matchedCount() == 0);

  world.spawn(A{1}, B{2, 3});

  CHECK(query.matchedCount() == 1);

  world.spawn(A{1});

  CHECK(query.matchedCount() == 1);
  CHECK_INVARIANTS(world);
}

TEST_CASE("Query stores read/write metadata per type") {
  using ReadWriteQuery = oly::ecs::Query<A, const B>;

  static_assert(ReadWriteQuery::writes[0] == true);
  static_assert(ReadWriteQuery::writes[1] == false);

  CHECK(ReadWriteQuery::writes.size() == 2);
}

TEST_CASE("each visits exactly the model's entities and allows writing") {
  oly::ecs::World world;
  std::set<uint32_t> expected;
  std::vector<oly::ecs::Entity> withB;

  for (uint64_t i = 0; i < 300; ++i) {
    const auto entity = (i % 3) ? world.spawn(A{i}, B{i, 0}) : world.spawn(A{i});

    if (i % 3) {
      expected.insert(entity.index);
      withB.push_back(entity);
    }
  }

  world.spawn(B{0, 0}); // archetype without A

  const auto empty = world.spawn(A{0}, B{0, 0}, Tag{});

  world.destroy(empty); // empty archetype is skipped

  std::set<uint32_t> seen;
  size_t visits = 0;

  world.query<A, const B>().each([&](oly::ecs::Entity entity, A& componentA, const B&) {
    seen.insert(entity.index);
    ++visits;
    componentA.value += 1000;
  });

  CHECK(seen == expected);
  CHECK(visits == expected.size()); // each entity exactly once

  for (const auto entity : withB) {
    CHECK(world.get<A>(entity).value >= 1000);
  }
}

TEST_CASE("each without entity in the lambda") {
  oly::ecs::World world;

  for (uint64_t i = 0; i < 10; ++i) {
    world.spawn(A{i});
  }

  uint64_t sum = 0;

  world.query<const A>().each([&](const A& componentA) { sum += componentA.value; });

  CHECK(sum == 45);
}

TEST_CASE("eachBlock hands contiguous spans with count == table size") {
  oly::ecs::World world;
  size_t expected = 0;

  for (uint64_t i = 0; i < 200; ++i) {
    if (i % 2) {
      world.spawn(A{i}, B{i, i});
      ++expected;
    } else {
      world.spawn(A{i});
    }
  }

  size_t total = 0, blocks = 0;

  world.query<A, const B>().eachBlock([&](std::span<A> componentsA, std::span<const B> componentsB) {
    CHECK(componentsA.size() == componentsB.size());

    total += componentsA.size();
    ++blocks;

    for (size_t i = 0; i < componentsA.size(); ++i) {
      CHECK(componentsA[i].value == componentsB[i].first);
    }
  });

  CHECK(total == expected);
  CHECK(blocks == 1);
}

TEST_CASE("isIterating nests and returns to zero, even with an exception") {
  oly::ecs::World world;

  world.spawn(A{1});

  world.query<A>().each([&](A&) {
    CHECK(world.isIterating());

    world.query<A>().each([&](A&) { CHECK(world.isIterating()); });

    CHECK(world.isIterating());
  });

  CHECK_FALSE(world.isIterating());

  CHECK_THROWS(world.query<A>().each([](A&) { throw 42; }));
  CHECK_FALSE(world.isIterating());

  world.spawn(A{2});

  CHECK_INVARIANTS(world);
}

TEST_CASE("single returns the entity and references of the only row") {
  oly::ecs::World world;
  const auto expected = world.spawn(A{1}, B{2, 3});

  world.spawn(B{4, 5});

  auto [entity, componentA, componentB] = world.query<A, const B>().single();

  componentA.value = 7;

  CHECK(entity == expected);
  CHECK(componentB.second == 3);
  CHECK(world.get<A>(expected).value == 7);
  CHECK_INVARIANTS(world);
}

TEST_CASE("single finds the row in any matched table and honors With/Without") {
  oly::ecs::World world;
  const auto emptied = world.spawn(A{1});
  const auto excluded = world.spawn(A{2}, Tag{});
  const auto expected = world.spawn(A{3}, B{0, 0});
  auto& query = world.query<A>(oly::ecs::Without<Tag>{});

  world.destroy(emptied);

  CHECK(std::get<0>(query.single()) == expected);
  CHECK(world.isAlive(excluded));
  CHECK_INVARIANTS(world);
}

TEST_CASE("trySingle: empty with no rows and the row with one") {
  oly::ecs::World world;

  CHECK(!world.query<A>().trySingle());

  const auto entity = world.spawn(A{1});
  const auto row = world.query<A>().trySingle();

  REQUIRE(row.has_value());
  CHECK(std::get<0>(*row) == entity);
  CHECK(std::get<1>(*row).value == 1);
  CHECK_INVARIANTS(world);
}

TEST_CASE("collectBlocks cuts each table into blocks of at most blockRows rows, in table then row order") {
  oly::ecs::World world;

  spawnTwoTables(world);

  auto& query = world.query<A>();
  std::vector<oly::ecs::RowBlock> blocks;

  query.collectBlocks(2, blocks);

  CHECK(blocks.size() == 5);

  CHECK(blocks[0].firstRow == 0);
  CHECK(blocks[2].rowCount == 1);
  CHECK(blocks[3].table != blocks[2].table);
  CHECK(blocks[4].rowCount == 1);
}

TEST_CASE("eachIn over every block visits the rows once, in the order each gives, and entitiesOf matches") {
  oly::ecs::World world;

  spawnTwoTables(world);

  auto& query = world.query<A>();
  std::vector<std::pair<oly::ecs::Entity, uint64_t>> expected;

  query.each([&](oly::ecs::Entity entity, A& a) { expected.emplace_back(entity, a.value); });

  std::vector<oly::ecs::RowBlock> blocks;

  query.collectBlocks(2, blocks);

  std::vector<std::pair<oly::ecs::Entity, uint64_t>> visited;
  std::vector<oly::ecs::Entity> fromSpans;

  {
    const auto guard = query.iterationGuard();

    for (const oly::ecs::RowBlock& block : blocks) {
      query.eachIn(block, [&](oly::ecs::Entity entity, A& a) { visited.emplace_back(entity, a.value); });

      for (const oly::ecs::Entity entity : query.entitiesOf(block)) {
        fromSpans.push_back(entity);
      }
    }
  }

  CHECK(visited == expected);
  CHECK(visited.size() == 8);
  REQUIRE(fromSpans.size() == expected.size());

  for (size_t index = 0; index < expected.size(); ++index) {
    CHECK(fromSpans[index] == expected[index].first);
  }

  CHECK_INVARIANTS(world);
}

TEST_CASE("eachIn without the entity hands only the components") {
  oly::ecs::World world;

  spawnTwoTables(world);

  auto& query = world.query<A>();
  std::vector<oly::ecs::RowBlock> blocks;

  query.collectBlocks(100, blocks);

  uint64_t sum = 0;

  {
    const auto guard = query.iterationGuard();

    for (const oly::ecs::RowBlock& block : blocks) {
      query.eachIn(block, [&](A& a) { sum += a.value; });
    }
  }

  CHECK(sum == 0 + 1 + 2 + 3 + 4 + 100 + 101 + 102);
}

TEST_CASE("eachBlockIn hands spans of rowCount elements starting at firstRow") {
  oly::ecs::World world;

  spawnTwoTables(world);

  auto& query = world.query<A>();
  std::vector<oly::ecs::RowBlock> blocks;

  query.collectBlocks(2, blocks);

  std::vector<uint64_t> firstValues;
  std::vector<size_t> sizes;

  {
    const auto guard = query.iterationGuard();

    for (const oly::ecs::RowBlock& block : blocks) {
      query.eachBlockIn(block, [&](std::span<A> as) {
        sizes.push_back(as.size());
        firstValues.push_back(as[0].value);
      });
    }
  }

  CHECK(sizes == std::vector<size_t>{2, 2, 1, 2, 1});
  CHECK(firstValues == std::vector<uint64_t>{0, 2, 4, 100, 102});
}

TEST_CASE("collectBlocks skips an empty table and empties the vector first") {
  oly::ecs::World world;

  world.spawn(A{1});

  const auto emptied = world.spawn(A{2}, B{1, 2});

  world.destroy(emptied);

  CHECK_INVARIANTS(world);

  auto& query = world.query<A>();
  std::vector<oly::ecs::RowBlock> blocks(7);

  query.collectBlocks(4, blocks);

  CHECK(query.matchedCount() == 2);
  REQUIRE(blocks.size() == 1);
  CHECK(blocks[0].rowCount == 1);
}

TEST_CASE("iterationGuard marks the World as iterating for its lifetime") {
  oly::ecs::World world;

  world.spawn(A{1});

  auto& query = world.query<A>();

  CHECK_FALSE(world.isIterating());

  {
    const auto guard = query.iterationGuard();

    CHECK(world.isIterating());

    const auto second = query.iterationGuard();

    CHECK(world.isIterating());
  }

  CHECK_FALSE(world.isIterating());
  CHECK_INVARIANTS(world);
}
