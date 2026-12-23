#include <doctest/doctest.h>

#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

#include "components.hpp"
#include "oly/ecs/detail/test_access.hpp"
#include "oly/ecs/tick.hpp"
#include "oly/ecs/world.hpp"

static_assert(std::is_same_v<oly::ecs::Tick, uint64_t>);

TEST_CASE("spawn/add/remove/destroy sequence keeps invariants") {
  oly::ecs::World world;

  CHECK_INVARIANTS(world);

  std::vector<oly::ecs::Entity> entities;

  for (uint64_t i = 0; i < 100; ++i) {
    entities.push_back(world.spawn());

    CHECK_INVARIANTS(world);
  }

  for (uint64_t i = 0; i < 100; i += 2) {
    world.add(entities[i], A{i});

    CHECK_INVARIANTS(world);
  }

  for (uint64_t i = 0; i < 100; i += 3) {
    world.add(entities[i], Tag{});

    CHECK_INVARIANTS(world);
  }

  for (uint64_t i = 0; i < 100; i += 4) {
    world.remove<A>(entities[i]);

    CHECK_INVARIANTS(world);
  }

  for (uint64_t i = 0; i < 100; i += 5) {
    world.destroy(entities[i]);

    CHECK_INVARIANTS(world);
  }

  for (int i = 0; i < 20; ++i) {
    world.spawn(A{1}, LifeCounter{}); // reuses freeList slots

    CHECK_INVARIANTS(world);
  }
}

TEST_CASE("I-2: LifeCounter matches live rows") {
  LifeCounter::alive = 0;

  {
    oly::ecs::World world;
    constexpr int kEntityCount = 60;
    std::vector<oly::ecs::Entity> entities;
    std::vector<bool> hasLifeCounter(kEntityCount, false), dead(kEntityCount, false);

    const auto expected = [&] {
      int64_t count = 0;

      for (int i = 0; i < kEntityCount; ++i) {
        count += (hasLifeCounter[i] && !dead[i]);
      }

      return count;
    };

    for (int i = 0; i < kEntityCount; ++i) {
      entities.push_back(world.spawn(A{uint64_t(i)}));
    }

    for (int i = 0; i < kEntityCount; i += 2) {
      world.add(entities[i], LifeCounter{uint64_t(i)});
      hasLifeCounter[i] = true;
    }

    CHECK(LifeCounter::alive == expected());

    for (int i = 0; i < kEntityCount; i += 4) {
      world.remove<LifeCounter>(entities[i]);
      hasLifeCounter[i] = false;
    }

    CHECK(LifeCounter::alive == expected());

    for (int i = 0; i < kEntityCount; i += 3) {
      world.destroy(entities[i]);
      dead[i] = true;
    }

    CHECK(LifeCounter::alive == expected());
    CHECK_INVARIANTS(world);
  }

  CHECK(LifeCounter::alive == 0);
}

TEST_CASE("checkInvariants reports a row tick above its column's largest tick") {
  oly::ecs::World world;
  const oly::ecs::Entity entity = world.spawn(A{1});

  world.advanceChangeTick(5);
  oly::ecs::detail::WorldTestAccess::setRowTick(world, entity, oly::ecs::componentId<A>(), 3);

  const auto invariants = oly::ecs::checkInvariants(world);

  CHECK_FALSE(invariants.has_value());
  CHECK(invariants.error_or("").contains("I-15"));
}

TEST_CASE("checkInvariants reports a column's largest tick above the change tick") {
  oly::ecs::World world;
  const oly::ecs::Entity entity = world.spawn(A{1});

  oly::ecs::detail::WorldTestAccess::setLargestTick(world, entity, oly::ecs::componentId<A>(), world.changeTick() + 1);

  const auto invariants = oly::ecs::checkInvariants(world);

  CHECK_FALSE(invariants.has_value());
  CHECK(invariants.error_or("").contains("I-15"));
}
