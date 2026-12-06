#include <doctest/doctest.h>

#include <cstdint>
#include <utility>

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
