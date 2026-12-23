#include <doctest/doctest.h>

#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

#include "components.hpp"
#include "oly/ecs/observer.hpp"
#include "oly/ecs/world.hpp"

namespace {

  using Log = std::vector<std::string>;

  struct Health {
    static constexpr const char* label = "Health";
    uint64_t value;
  };

  struct Armor {
    static constexpr const char* label = "Armor";
    uint64_t value;
  };

  struct Frozen {
    static constexpr const char* label = "Frozen";
  };

  struct Link {
    oly::ecs::Entity next;
  };

  struct Owner {
    oly::ecs::Entity owned;
  };

  std::string line(const char* kind, const char* label, oly::ecs::Entity entity, const std::string& value) {
    return std::string(kind) + ":" + label + ":" + std::to_string(entity.index) + ":" + value;
  }

  template <class T>
  void record(const char* kind, oly::ecs::ObserverContext& context) {
    std::string value = "-";

    if constexpr (!std::is_empty_v<T>) {
      value = std::to_string(context.world().get<T>(context.entity()).value);
    }

    static_cast<Log*>(context.userData())->push_back(line(kind, T::label, context.entity(), value));
  }

  template <class T>
  void recordOnAdd(oly::ecs::ObserverContext& context) {
    record<T>("add", context);
  }

  template <class T>
  void recordOnRemove(oly::ecs::ObserverContext& context) {
    record<T>("remove", context);
  }

  void destroyNext(oly::ecs::ObserverContext& context) {
    const oly::ecs::Entity next = context.world().get<Link>(context.entity()).next;

    context.commands().destroy(next);
  }

  void destroyOwned(oly::ecs::ObserverContext& context) {
    const oly::ecs::Entity owned = context.world().get<Owner>(context.entity()).owned;

    context.commands().destroy(owned);
  }

#if !defined(__EMSCRIPTEN__)
  struct ObserverFailure {};

  void throwOnFirstCall(oly::ecs::ObserverContext& context) {
    int& calls = *static_cast<int*>(context.userData());

    ++calls;

    if (calls == 1) {
      throw ObserverFailure{};
    }
  }

  void throwAlways(oly::ecs::ObserverContext&) {
    throw ObserverFailure{};
  }

  void destroyOwnedThenThrow(oly::ecs::ObserverContext& context) {
    destroyOwned(context);
    throw ObserverFailure{};
  }
#endif

  void freezeNext(oly::ecs::ObserverContext& context) {
    const oly::ecs::Entity next = context.world().get<Link>(context.entity()).next;

    context.commands().add(next, Frozen{});
  }

  void logAlpha(oly::ecs::ObserverContext& context) {
    static_cast<Log*>(context.userData())->push_back("alpha");
  }

  void logBravo(oly::ecs::ObserverContext& context) {
    static_cast<Log*>(context.userData())->push_back("bravo");
  }

  void logArmorOfEntity(oly::ecs::ObserverContext& context) {
    const uint64_t armor = context.world().get<Armor>(context.entity()).value;

    static_cast<Log*>(context.userData())->push_back("armor=" + std::to_string(armor));
  }

  void logArmorOfNext(oly::ecs::ObserverContext& context) {
    const oly::ecs::Entity next = context.world().get<Link>(context.entity()).next;
    const uint64_t armor = context.world().get<Armor>(next).value;

    static_cast<Log*>(context.userData())->push_back("armor=" + std::to_string(armor));
  }

}

TEST_CASE("R-OB-1: on add reads the new value") {
  oly::ecs::World world;
  Log log;

  world.onAdd<Health>(&recordOnAdd<Health>, &log);

  const auto entity = world.spawn();

  world.add(entity, Health{7});

  CHECK_INVARIANTS(world);

  CHECK(log == Log{line("add", "Health", entity, "7")});
}

TEST_CASE("R-OB-2: on remove reads the old value") {
  oly::ecs::World world;
  Log log;

  world.onRemove<Health>(&recordOnRemove<Health>, &log);

  const auto entity = world.spawn(Health{7});

  world.remove<Health>(entity);

  CHECK_INVARIANTS(world);

  CHECK(log == Log{line("remove", "Health", entity, "7")});
  CHECK_FALSE(world.has<Health>(entity));
}

TEST_CASE("R-OB-3: destroy runs on remove for every observed component in ComponentId order") {
  oly::ecs::World world;
  Log log;

  world.onRemove<Health>(&recordOnRemove<Health>, &log);
  world.onRemove<Armor>(&recordOnRemove<Armor>, &log);

  const auto entity = world.spawn(Health{1}, Armor{2}, A{3});

  world.destroy(entity);

  CHECK_INVARIANTS(world);

  const std::string health = line("remove", "Health", entity, "1"), armor = line("remove", "Armor", entity, "2");
  const bool healthFirst = oly::ecs::componentId<Health>() < oly::ecs::componentId<Armor>();
  const Log expected = healthFirst ? Log{health, armor} : Log{armor, health};

  CHECK(log == expected);
  CHECK_FALSE(world.isAlive(entity));
}

TEST_CASE("R-OB-4: add of an existing component runs on remove with the old value, then on add with the new one") {
  oly::ecs::World world;
  Log log;

  world.onAdd<Health>(&recordOnAdd<Health>, &log);
  world.onRemove<Health>(&recordOnRemove<Health>, &log);

  const auto entity = world.spawn();

  world.add(entity, Health{1});

  world.add(entity, Health{2});

  CHECK_INVARIANTS(world);

  CHECK(log == Log{line("add", "Health", entity, "1"), line("remove", "Health", entity, "1"), line("add", "Health", entity, "2")});
}

TEST_CASE("R-OB-4: add of an existing tag runs nothing") {
  oly::ecs::World world;
  Log log;

  world.onAdd<Frozen>(&recordOnAdd<Frozen>, &log);
  world.onRemove<Frozen>(&recordOnRemove<Frozen>, &log);

  const auto entity = world.spawn(Frozen{});

  log.clear();

  world.add(entity, Frozen{});

  CHECK_INVARIANTS(world);

  CHECK(log.empty());
}

TEST_CASE("R-OB-5: a write through get is not observed") {
  oly::ecs::World world;
  Log log;

  world.onAdd<Health>(&recordOnAdd<Health>, &log);
  world.onRemove<Health>(&recordOnRemove<Health>, &log);

  const auto entity = world.spawn(Health{1});

  log.clear();

  world.get<Health>(entity).value = 5;

  CHECK(log.empty());
}

TEST_CASE("spawn<Ts...> runs on add for each observed component after every value is in place") {
  oly::ecs::World world;
  Log log;

  world.onAdd<Health>(&logArmorOfEntity, &log);

  world.spawn(Health{1}, Armor{9});

  CHECK_INVARIANTS(world);

  CHECK(log == Log{"armor=9"});
}

TEST_CASE("R-OB-6: commands recorded by an observer are applied before the operation returns") {
  oly::ecs::World world;

  world.onRemove<Link>(&destroyNext);

  const auto second = world.spawn(Health{1});
  const auto first = world.spawn(Link{second});

  world.destroy(first);

  CHECK_INVARIANTS(world);

  CHECK_FALSE(world.isAlive(first));
  CHECK_FALSE(world.isAlive(second));
}

TEST_CASE("R-OB-6: a chain of recorded destroys runs until nothing is pending") {
  oly::ecs::World world;

  world.onRemove<Link>(&destroyNext);

  const auto third = world.spawn(Health{3});
  const auto second = world.spawn(Link{third});
  const auto first = world.spawn(Link{second});

  world.destroy(first);

  CHECK_INVARIANTS(world);

  CHECK_FALSE(world.isAlive(first));
  CHECK_FALSE(world.isAlive(second));
  CHECK_FALSE(world.isAlive(third));
}

TEST_CASE("R-OB-6: a recorded command for an entity that died meanwhile is ignored") {
  oly::ecs::World world;

  world.onRemove<Link>(&destroyNext);

  const auto target = world.spawn(Health{1});
  const auto first = world.spawn(Link{target});
  auto commandBuffer = world.commands();

  commandBuffer.destroy(first);
  commandBuffer.destroy(target);

  world.flush(commandBuffer);

  CHECK_INVARIANTS(world);

  CHECK_FALSE(world.isAlive(first));
  CHECK_FALSE(world.isAlive(target));
}

TEST_CASE("R-OB-6: two observers that record the destroy of the same entity destroy it once") {
  oly::ecs::World world;

  world.onRemove<Link>(&destroyNext);
  world.onRemove<Owner>(&destroyOwned);

  const auto child = world.spawn(Health{1});
  const auto parent = world.spawn(Link{child}, Owner{child});

  world.destroy(parent);

  CHECK_INVARIANTS(world);

  CHECK_FALSE(world.isAlive(parent));
  CHECK_FALSE(world.isAlive(child));
}

TEST_CASE("R-OB-6: two flushed destroys whose observers both destroy the same entity destroy it once") {
  oly::ecs::World world;

  world.onRemove<Link>(&destroyNext);

  const auto follower = world.spawn(Health{1});
  const auto first = world.spawn(Link{follower});
  const auto second = world.spawn(Link{follower});
  auto commandBuffer = world.commands();

  commandBuffer.destroy(first);
  commandBuffer.destroy(second);

  world.flush(commandBuffer);

  CHECK_INVARIANTS(world);

  CHECK_FALSE(world.isAlive(first));
  CHECK_FALSE(world.isAlive(second));
  CHECK_FALSE(world.isAlive(follower));
}

TEST_CASE("R-OB-6: a command an observer records after another observer's destroy of the same entity is ignored") {
  oly::ecs::World world;

  world.onRemove<Link>(&destroyNext);
  world.onRemove<Link>(&freezeNext);

  const auto child = world.spawn(Health{1});
  const auto parent = world.spawn(Link{child});

  world.destroy(parent);

  CHECK_INVARIANTS(world);

  CHECK_FALSE(world.isAlive(child));
}

TEST_CASE("R-OB-8: observers of the same component and kind run in registration order") {
  oly::ecs::World world;
  Log log;

  world.onAdd<Health>(&logBravo, &log);
  world.onAdd<Health>(&logAlpha, &log);

  world.spawn(Health{1});

  CHECK_INVARIANTS(world);

  CHECK(log == Log{"bravo", "alpha"});
}

TEST_CASE("removeObserver stops the observer and the flags follow") {
  oly::ecs::World world;
  Log log;
  const oly::ecs::ObserverId observer = world.onAdd<Health>(&recordOnAdd<Health>, &log);
  const auto entity = world.spawn();

  world.add(entity, Health{1});
  world.remove<Health>(entity);

  world.removeObserver(observer);

  CHECK_INVARIANTS(world);

  world.add(entity, Health{2});

  CHECK_INVARIANTS(world);

  CHECK(log == Log{line("add", "Health", entity, "1")});
}

TEST_CASE("an observer registered after the edge was cached still runs") {
  oly::ecs::World world;
  Log log;
  const auto entity = world.spawn();

  world.add(entity, Health{1});
  world.remove<Health>(entity);

  world.onAdd<Health>(&recordOnAdd<Health>, &log);

  CHECK_INVARIANTS(world);

  world.add(entity, Health{2});

  CHECK_INVARIANTS(world);

  CHECK(log == Log{line("add", "Health", entity, "2")});
}

TEST_CASE("R-OB-7: an add followed by a remove in one buffer runs no observer") {
  oly::ecs::World world;
  Log log;

  world.onAdd<Health>(&recordOnAdd<Health>, &log);
  world.onRemove<Health>(&recordOnRemove<Health>, &log);

  const auto entity = world.spawn(A{1});
  auto commandBuffer = world.commands();

  commandBuffer.add(entity, Health{1});
  commandBuffer.remove<Health>(entity);

  world.flush(commandBuffer);

  CHECK_INVARIANTS(world);

  CHECK(log.empty());
}

TEST_CASE("R-OB-7: repeated adds in one buffer run one on add with the last value") {
  oly::ecs::World world;
  Log log;

  world.onAdd<Health>(&recordOnAdd<Health>, &log);
  world.onRemove<Health>(&recordOnRemove<Health>, &log);

  const auto entity = world.spawn(A{1});
  auto commandBuffer = world.commands();

  commandBuffer.add(entity, Health{1});
  commandBuffer.add(entity, Health{2});
  commandBuffer.add(entity, Health{3});

  world.flush(commandBuffer);

  CHECK_INVARIANTS(world);

  CHECK(log == Log{line("add", "Health", entity, "3")});
}

TEST_CASE("R-OB-7: an existing component added again in a buffer runs on remove (old) then on add (new)") {
  oly::ecs::World world;
  Log log;

  world.onAdd<Health>(&recordOnAdd<Health>, &log);
  world.onRemove<Health>(&recordOnRemove<Health>, &log);

  const auto entity = world.spawn(Health{1});

  log.clear();

  auto commandBuffer = world.commands();

  commandBuffer.add(entity, Health{2});

  world.flush(commandBuffer);

  CHECK_INVARIANTS(world);

  CHECK(log == Log{line("remove", "Health", entity, "1"), line("add", "Health", entity, "2")});
}

TEST_CASE("R-OB-7: destroy in a buffer runs on remove with the entity still complete") {
  oly::ecs::World world;
  Log log;

  world.onRemove<Armor>(&recordOnRemove<Armor>, &log);

  const auto entity = world.spawn(Health{1}, Armor{2});
  auto commandBuffer = world.commands();

  commandBuffer.remove<Armor>(entity);
  commandBuffer.destroy(entity);

  world.flush(commandBuffer);

  CHECK_INVARIANTS(world);

  CHECK(log == Log{line("remove", "Armor", entity, "2")});
  CHECK_FALSE(world.isAlive(entity));
}

TEST_CASE("R-OB-7: spawn and destroy in the same buffer run nothing") {
  oly::ecs::World world;
  Log log;

  world.onAdd<Health>(&recordOnAdd<Health>, &log);
  world.onRemove<Health>(&recordOnRemove<Health>, &log);

  auto commandBuffer = world.commands();
  const auto entity = commandBuffer.spawn();

  commandBuffer.add(entity, Health{1});
  commandBuffer.destroy(entity);

  world.flush(commandBuffer);

  CHECK_INVARIANTS(world);

  CHECK(log.empty());
  CHECK_FALSE(world.isAlive(entity));
}

TEST_CASE("R-OB-7: on remove runs before each transition, on add after the last one") {
  oly::ecs::World world;
  Log log;

  world.onAdd<Health>(&recordOnAdd<Health>, &log);
  world.onRemove<Health>(&recordOnRemove<Health>, &log);

  const auto first = world.spawn(Health{1});
  const auto second = world.spawn(Health{2});

  log.clear();

  auto commandBuffer = world.commands();

  commandBuffer.add(first, Health{10});
  commandBuffer.add(second, Health{20});

  world.flush(commandBuffer);

  CHECK_INVARIANTS(world);

  CHECK(log == Log{line("remove", "Health", first, "1"), line("remove", "Health", second, "2"), line("add", "Health", first, "10"), line("add", "Health", second, "20")});
}

TEST_CASE("R-OB-7: an on add observer sees the world after the whole buffer") {
  oly::ecs::World world;
  Log log;

  world.onAdd<Link>(&logArmorOfNext, &log);

  const auto first = world.spawn(Health{1});
  const auto second = world.spawn(Health{2});
  auto commandBuffer = world.commands();

  commandBuffer.add(first, Link{second});
  commandBuffer.add(second, Armor{4});

  world.flush(commandBuffer);

  CHECK_INVARIANTS(world);

  CHECK(log == Log{"armor=4"});
}

TEST_CASE("R-OB-7: an on add observer sees an entity the buffer spawns after it") {
  oly::ecs::World world;
  Log log;

  world.onAdd<Link>(&logArmorOfNext, &log);

  const auto first = world.spawn(Health{1});
  auto commandBuffer = world.commands();

  commandBuffer.add(first, A{0}); // first's commands come before second's spawn in the plan

  const auto second = commandBuffer.spawn();

  commandBuffer.add(first, Link{second});
  commandBuffer.add(second, Armor{4});

  world.flush(commandBuffer);

  CHECK_INVARIANTS(world);

  CHECK(log == Log{"armor=4"});
}

TEST_CASE("R-OB-7: on add runs in the order of each entity's first command, then in ComponentId order") {
  oly::ecs::World world;
  Log log;

  world.onAdd<Health>(&recordOnAdd<Health>, &log);
  world.onAdd<Armor>(&recordOnAdd<Armor>, &log);

  // second gets the lower index and first records its components against ComponentId order, so neither the entity
  // index nor the recording order gives the expected log.
  const auto second = world.spawn(A{2});
  const auto first = world.spawn(A{1});
  const bool healthFirst = oly::ecs::componentId<Health>() < oly::ecs::componentId<Armor>();
  auto commandBuffer = world.commands();

  if (healthFirst) {
    commandBuffer.add(first, Armor{3});
    commandBuffer.add(second, Health{2});
    commandBuffer.add(first, Health{1});
  } else {
    commandBuffer.add(first, Health{1});
    commandBuffer.add(second, Health{2});
    commandBuffer.add(first, Armor{3});
  }

  world.flush(commandBuffer);

  CHECK_INVARIANTS(world);

  const std::string firstHealth = line("add", "Health", first, "1"), firstArmor = line("add", "Armor", first, "3");
  const Log firstEntity = healthFirst ? Log{firstHealth, firstArmor} : Log{firstArmor, firstHealth};

  CHECK(log == Log{firstEntity[0], firstEntity[1], line("add", "Health", second, "2")});
}

TEST_CASE("R-OB-7: commands for a stale handle run nothing") {
  oly::ecs::World world;
  Log log;

  world.onAdd<Health>(&recordOnAdd<Health>, &log);

  const auto entity = world.spawn(A{1});
  auto commandBuffer = world.commands();

  commandBuffer.add(entity, Health{1});

  world.destroy(entity);

  world.flush(commandBuffer);

  CHECK_INVARIANTS(world);

  CHECK(log.empty());
}

TEST_CASE("R-OB-6: commands an observer records during a flush are applied before flush returns") {
  oly::ecs::World world;

  world.onAdd<Link>(&destroyNext);

  const auto target = world.spawn(Health{1});
  const auto entity = world.spawn(A{1});
  auto commandBuffer = world.commands();

  commandBuffer.add(entity, Link{target});

  world.flush(commandBuffer);

  CHECK_INVARIANTS(world);

  CHECK(world.isAlive(entity));
  CHECK_FALSE(world.isAlive(target));
}

// The exception crosses World, which oly_ecs compiles without -fwasm-exceptions: under Emscripten its frames unwind
// with no cleanup, so the World's guards stay set. Only the test targets get -fwasm-exceptions (oly_wasm_exceptions).
#if !defined(__EMSCRIPTEN__)
TEST_CASE("R-OB-6: an observer that throws in a flush leaves no on add pending") {
  oly::ecs::World world;
  int calls = 0;

  world.onAdd<Health>(&throwOnFirstCall, &calls);

  const auto entity = world.spawn();
  auto commandBuffer = world.commands();

  commandBuffer.add(entity, Health{1});

  CHECK_THROWS_AS(world.flush(commandBuffer), ObserverFailure);

  auto emptyBuffer = world.commands();

  world.flush(emptyBuffer);

  CHECK_INVARIANTS(world);

  CHECK(calls == 1);
}

TEST_CASE("R-OB-6: commands recorded by the observers of an operation that throws are discarded") {
  oly::ecs::World world;

  world.onAdd<Health>(&destroyOwnedThenThrow);

  const auto owned = world.spawn(A{1});
  const auto entity = world.spawn(Owner{owned});

  CHECK_THROWS_AS(world.add(entity, Health{1}), ObserverFailure);

  auto emptyBuffer = world.commands();

  world.flush(emptyBuffer);

  CHECK_INVARIANTS(world);

  CHECK(world.isAlive(owned));
}

TEST_CASE("R-OB-6: a cascade interrupted by a throwing observer is not resumed by a later operation") {
  oly::ecs::World world;

  world.onRemove<Owner>(&destroyOwned);

  const oly::ecs::ObserverId failing = world.onRemove<Health>(&throwAlways);

  const auto owned = world.spawn(Health{1});
  const auto entity = world.spawn(Owner{owned});

  CHECK_THROWS_AS(world.destroy(entity), ObserverFailure);

  world.removeObserver(failing);

  const auto otherOwned = world.spawn(A{1});

  world.destroy(world.spawn(Owner{otherOwned}));

  CHECK_INVARIANTS(world);

  CHECK(world.isAlive(owned));
  CHECK_FALSE(world.isAlive(otherOwned));
}
#endif
