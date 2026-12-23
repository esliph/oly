#include <doctest/doctest.h>

#include <cstdint>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "components.hpp"
#include "oly/ecs/detail/test_access.hpp"
#include "oly/ecs/world.hpp"

TEST_CASE("a spawned row carries the World's change tick in every column") {
  oly::ecs::World world;

  world.advanceChangeTick(4);

  const oly::ecs::Entity entity = world.spawn(A{1}, B{2, 3});

  CHECK(world.changeTick() == 5);
  CHECK(world.changeTickOf<A>(entity) == 5);
  CHECK(world.changeTickOf<B>(entity) == 5);
}

TEST_CASE("get<const T> and a const query do not mark") {
  oly::ecs::World world;
  const oly::ecs::Entity entity = world.spawn(A{1});

  world.advanceChangeTick(1);

  static_cast<void>(world.get<const A>(entity));
  static_cast<void>(world.tryGet<const A>(entity));
  static_cast<void>(std::as_const(world).tryGetById(entity, oly::ecs::componentId<A>()));

  CHECK(world.changeTickOf<A>(entity) == 1);
}

TEST_CASE("get<T> and tryGet<T> mark the row with the change tick") {
  oly::ecs::World world;
  const oly::ecs::Entity entity = world.spawn(A{1});

  world.advanceChangeTick(1);

  world.get<A>(entity).value = 2;

  CHECK(world.changeTickOf<A>(entity) == 2);

  world.advanceChangeTick(1);
  world.tryGet<A>(entity)->value = 3;

  CHECK(world.changeTickOf<A>(entity) == 3);
}

TEST_CASE("get<T>(entity, tick) marks with the given tick") {
  oly::ecs::World world;
  const oly::ecs::Entity entity = world.spawn(A{1});

  world.advanceChangeTick(5);

  world.get<A>(entity, 4).value = 2;

  CHECK(world.changeTickOf<A>(entity) == 4);
}

TEST_CASE("adding a tag marks every column the row keeps") {
  oly::ecs::World world;
  const oly::ecs::Entity entity = world.spawn(A{1}, B{2, 3});

  world.advanceChangeTick(1);

  world.add(entity, Tag{});

  CHECK(world.changeTickOf<A>(entity) == 2);
  CHECK(world.changeTickOf<B>(entity) == 2);
  CHECK_INVARIANTS(world);
}

TEST_CASE("adding a component the entity has marks only that column") {
  oly::ecs::World world;
  const oly::ecs::Entity entity = world.spawn(A{1}, B{2, 3});

  world.advanceChangeTick(1);

  world.add(entity, A{5});

  CHECK(world.changeTickOf<A>(entity) == 2);
  CHECK(world.changeTickOf<B>(entity) == 1);
  CHECK_INVARIANTS(world);
}

TEST_CASE("a flush that assigns a component the entity has marks only that column") {
  oly::ecs::World world;
  const oly::ecs::Entity entity = world.spawn(A{1}, B{2, 3});

  world.advanceChangeTick(1);

  oly::ecs::CommandBuffer commandBuffer = world.commands();

  commandBuffer.add(entity, A{5});

  world.flush(commandBuffer);

  CHECK(world.changeTickOf<A>(entity) == 2);
  CHECK(world.changeTickOf<B>(entity) == 1);
  CHECK_INVARIANTS(world);
}

TEST_CASE("the row that fills a hole keeps its ticks") {
  oly::ecs::World world;
  const oly::ecs::Entity first = world.spawn(A{1});

  world.advanceChangeTick(1);

  const oly::ecs::Entity second = world.spawn(A{2});

  world.destroy(first);

  CHECK(world.changeTickOf<A>(second) == 2);
  CHECK_INVARIANTS(world);
}

TEST_CASE("ticks survive a table growing past its capacity") {
  oly::ecs::World world;
  const oly::ecs::Entity first = world.spawn(A{0});

  for (uint64_t i = 1; i < 64; ++i) {
    world.spawn(A{i});
  }

  world.advanceChangeTick(1);

  const oly::ecs::Entity last = world.spawn(A{64});

  CHECK(world.changeTickOf<A>(first) == 1);
  CHECK(world.changeTickOf<A>(last) == 2);
  CHECK_INVARIANTS(world);
}

TEST_CASE("restore marks every restored row with the World's change tick") {
  oly::ecs::World source;
  std::vector<oly::ecs::Entity> entities;

  for (uint64_t i = 0; i < 3; ++i) {
    entities.push_back(source.spawn(A{i}));
  }

  oly::ecs::World restored;

  restored.advanceChangeTick(2);

  restored.restore(source.image());

  for (const oly::ecs::Entity entity : entities) {
    CHECK(restored.changeTickOf<A>(entity) == 3);
  }

  CHECK_INVARIANTS(restored);
}

TEST_CASE("an add in place with an observer marks the component") {
  oly::ecs::World world;

  world.onAdd<A>([](oly::ecs::ObserverContext&) {});

  const oly::ecs::Entity entity = world.spawn(A{1}, B{2, 3});

  world.advanceChangeTick(1);

  world.add(entity, A{5});

  CHECK(world.changeTickOf<A>(entity) == 2);
  CHECK(world.changeTickOf<B>(entity) == 1);
  CHECK_INVARIANTS(world);
}

TEST_CASE("an entity spawned through a flush carries the change tick of the flush") {
  oly::ecs::World world;
  oly::ecs::CommandBuffer commandBuffer = world.commands();
  const oly::ecs::Entity empty = commandBuffer.spawn();
  const oly::ecs::Entity full = commandBuffer.spawn();

  commandBuffer.add(full, A{1});

  world.advanceChangeTick(3);

  world.flush(commandBuffer);

  CHECK(world.changeTickOf<A>(full) == 4);
  CHECK(world.isAlive(empty));
  CHECK_INVARIANTS(world);
}

TEST_CASE("a Changed query skips a table whose largest tick is not newer than lastRun, without reading its rows") {
  oly::ecs::World world;
  const oly::ecs::Entity quiet = world.spawn(A{1});
  const oly::ecs::Entity moved = world.spawn(A{2}, B{0, 0});
  const oly::ecs::Tick lastRun = world.changeTick();

  world.advanceChangeTick(1);
  world.get<A>(moved).value = 3;

  // A row tick above its column's largest tick breaks I-15 on purpose: the query would visit the row if it read the table's rows.
  oly::ecs::detail::WorldTestAccess::setRowTick(world, quiet, oly::ecs::componentId<A>(), world.changeTick());

  std::vector<oly::ecs::Entity> visited;

  world.query<const A>(oly::ecs::Changed<A>{}).each(oly::ecs::ChangeTicks{world.changeTick(), lastRun}, [&](oly::ecs::Entity entity, const A&) { visited.push_back(entity); });

  CHECK(visited == std::vector<oly::ecs::Entity>{moved});
}

TEST_CASE("a Changed query visits only the rows changed since lastRun, across tables") {
  oly::ecs::World world;
  std::vector<oly::ecs::Entity> plain, paired;

  for (uint64_t i = 0; i < 3; ++i) {
    plain.push_back(world.spawn(A{i}));
  }

  for (uint64_t i = 0; i < 2; ++i) {
    paired.push_back(world.spawn(A{i}, B{i, i}));
  }

  world.advanceChangeTick(1);
  world.get<A>(plain[1]).value = 10;
  world.get<A>(paired[1]).value = 11;

  std::vector<oly::ecs::Entity> visited;

  world.query<const A>(oly::ecs::Changed<A>{}).each(oly::ecs::ChangeTicks{world.changeTick(), 1}, [&](oly::ecs::Entity entity, const A&) { visited.push_back(entity); });

  CHECK(visited == std::vector<oly::ecs::Entity>{plain[1], paired[1]});
}

TEST_CASE("a Changed query marks only the rows it visits") {
  oly::ecs::World world;
  const oly::ecs::Entity quiet = world.spawn(A{1}, B{0, 0});
  const oly::ecs::Entity moved = world.spawn(A{2}, B{0, 0});

  world.advanceChangeTick(1);
  world.get<B>(moved).first = 1;
  world.advanceChangeTick(1);

  world.query<A>(oly::ecs::Changed<B>{}).each(oly::ecs::ChangeTicks{world.changeTick(), 1}, [](A&) {});

  CHECK(world.changeTickOf<A>(moved) == 3);
  CHECK(world.changeTickOf<A>(quiet) == 1);
  CHECK_INVARIANTS(world);
}

TEST_CASE("a mutable each marks every row it visits and its table's largest tick") {
  oly::ecs::World world;
  const oly::ecs::Entity first = world.spawn(A{1}, B{0, 0});
  const oly::ecs::Entity second = world.spawn(A{2}, B{0, 0});

  world.advanceChangeTick(1);

  world.query<A, const B>().each([](A&, const B&) {});

  CHECK(world.changeTickOf<A>(first) == 2);
  CHECK(world.changeTickOf<A>(second) == 2);
  CHECK(world.changeTickOf<B>(first) == 1);

  std::vector<oly::ecs::Entity> visited;

  world.query<const A>(oly::ecs::Changed<A>{}).each(oly::ecs::ChangeTicks{world.changeTick(), 1}, [&](oly::ecs::Entity entity, const A&) { visited.push_back(entity); });

  CHECK(visited == std::vector<oly::ecs::Entity>{first, second});
  CHECK_INVARIANTS(world);
}

TEST_CASE("eachBlock and single mark like each") {
  oly::ecs::World world;
  const oly::ecs::Entity first = world.spawn(A{1});
  const oly::ecs::Entity second = world.spawn(A{2});
  const oly::ecs::Entity alone = world.spawn(B{1, 2});

  world.advanceChangeTick(1);

  world.query<A>().eachBlock([](std::span<A>) {});
  std::get<1>(world.query<B>().single()).first = 5;

  CHECK(world.changeTickOf<A>(first) == 2);
  CHECK(world.changeTickOf<A>(second) == 2);
  CHECK(world.changeTickOf<B>(alone) == 2);
  CHECK_INVARIANTS(world);
}

TEST_CASE("trySingle marks its row, and marks nothing when there is none") {
  oly::ecs::World world;
  const oly::ecs::Entity alone = world.spawn(B{1, 2});

  world.advanceChangeTick(1);

  CHECK_FALSE(world.query<A>().trySingle().has_value());

  std::get<1>(*world.query<B>().trySingle()).first = 5;

  CHECK(world.changeTickOf<B>(alone) == 2);
  CHECK_INVARIANTS(world);
}

TEST_CASE("Changed is part of the key, and Changed<T> matches like With<T>") {
  oly::ecs::World world;

  world.spawn(A{1});

  const oly::ecs::Entity both = world.spawn(A{2}, B{0, 0});
  oly::ecs::Query<const A>& changed = world.query<const A>(oly::ecs::Changed<B>{});
  oly::ecs::Query<const A>& with = world.query<const A>(oly::ecs::With<B>{});
  std::vector<oly::ecs::Entity> visited;

  changed.each(oly::ecs::ChangeTicks{world.changeTick(), 0}, [&](oly::ecs::Entity entity, const A&) { visited.push_back(entity); });

  CHECK(&changed != &with);
  CHECK(visited == std::vector<oly::ecs::Entity>{both});
}

TEST_CASE("the no-ticks each uses lastRun 0") {
  oly::ecs::World world;
  const oly::ecs::Entity first = world.spawn(A{1});
  const oly::ecs::Entity second = world.spawn(A{2});

  world.advanceChangeTick(3);

  std::vector<oly::ecs::Entity> visited;

  world.query<const A>(oly::ecs::Changed<A>{}).each([&](oly::ecs::Entity entity, const A&) { visited.push_back(entity); });

  CHECK(visited == std::vector<oly::ecs::Entity>{first, second});
}

TEST_CASE("eachIn with Changed visits the rows each visits") {
  oly::ecs::World world;
  std::vector<oly::ecs::Entity> rows;

  for (uint64_t i = 0; i < 5; ++i) {
    rows.push_back(world.spawn(A{i}));
  }

  for (uint64_t i = 0; i < 3; ++i) {
    rows.push_back(world.spawn(A{i}, B{i, i}));
  }

  world.advanceChangeTick(1);
  world.get<A>(rows[1]).value = 10;
  world.get<A>(rows[4]).value = 10;
  world.get<A>(rows[6]).value = 10;

  const oly::ecs::ChangeTicks ticks{world.changeTick(), 1};
  oly::ecs::Query<const A>& query = world.query<const A>(oly::ecs::Changed<A>{});

  std::vector<oly::ecs::Entity> sequential, byBlock;
  std::vector<oly::ecs::RowBlock> blocks;

  query.each(ticks, [&](oly::ecs::Entity entity, const A&) { sequential.push_back(entity); });

  query.collectBlocks(2, ticks, blocks);

  {
    const auto guard = query.iterationGuard();

    for (const oly::ecs::RowBlock& block : blocks) {
      query.eachIn(ticks, block, [&](oly::ecs::Entity entity, const A&) { byBlock.push_back(entity); });
    }
  }

  CHECK(sequential == std::vector<oly::ecs::Entity>{rows[1], rows[4], rows[6]});
  CHECK(byBlock == sequential);
  CHECK_INVARIANTS(world);
}

TEST_CASE("collectBlocks raises the largest tick of the tables it keeps, and eachIn and eachBlockIn mark only their rows") {
  oly::ecs::World world;
  const oly::ecs::Entity quiet = world.spawn(A{1});
  const oly::ecs::Entity first = world.spawn(A{2}, B{0, 0});
  const oly::ecs::Entity second = world.spawn(A{3}, B{0, 0});

  world.advanceChangeTick(1);
  world.get<B>(first).first = 1;
  world.get<B>(second).first = 1;
  world.advanceChangeTick(1);

  const oly::ecs::ChangeTicks ticks{world.changeTick(), 1};
  oly::ecs::Query<A>& filtered = world.query<A>(oly::ecs::Changed<B>{});
  oly::ecs::Query<A>& plain = world.query<A>();

  std::vector<oly::ecs::RowBlock> blocks;

  filtered.collectBlocks(1, ticks, blocks);

  {
    const auto guard = filtered.iterationGuard();

    filtered.eachIn(ticks, blocks[0], [](A&) {});
  }

  CHECK(blocks.size() == 2);
  CHECK(world.changeTickOf<A>(first) == 3);
  CHECK(world.changeTickOf<A>(second) == 1);
  CHECK(world.changeTickOf<A>(quiet) == 1);
  CHECK_INVARIANTS(world);

  plain.collectBlocks(1, ticks, blocks);

  {
    const auto guard = plain.iterationGuard();

    plain.eachBlockIn(ticks, blocks[2], [](std::span<A>) {});
  }

  CHECK(world.changeTickOf<A>(second) == 3);
  CHECK_INVARIANTS(world);
}

TEST_CASE("Changed finds its column when a tag comes before it in the signature") {
  struct Late {
    uint64_t value;
  };

  static_cast<void>(oly::ecs::componentId<Tag>());

  oly::ecs::World world;
  const oly::ecs::Entity entity = world.spawn(Tag{}, Late{1});

  world.advanceChangeTick(1);
  world.get<Late>(entity).value = 2;

  std::vector<oly::ecs::Entity> visited;

  world.query<const Late>(oly::ecs::Changed<Late>{}).each(oly::ecs::ChangeTicks{world.changeTick(), 1}, [&](oly::ecs::Entity visitedEntity, const Late&) { visited.push_back(visitedEntity); });

  CHECK(visited == std::vector<oly::ecs::Entity>{entity});
}
