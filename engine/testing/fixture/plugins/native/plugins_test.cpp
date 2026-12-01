#include <doctest/doctest.h>

#include <cstddef>
#include <span>
#include <string>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/app/schema.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/core/reflection.hpp"
#include "oly/counting/plugin.hpp"
#include "oly/doubling/plugin.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "schema.generated.hpp"

using oly::app::Engine;
using oly::app::Query;
using oly::app::Update;

namespace {
  void addTenToCounters(Query<oly::counting::Counter> counters) {
    counters.each([](oly::counting::Counter& counter) { counter.value += 10; });
  }

  template <class First, class Second>
  std::vector<std::string> dispatchOrder() {
    oly::ecs::World world;
    Engine engine(world);
    engine.installPlugin<First>();
    engine.installPlugin<Second>();
    engine.setTimingEnabled(true);
    engine.frame(0.0);

    engine.frame(1.0 / 60);

    std::string why;
    CHECK_MESSAGE(oly::ecs::checkInvariants(world, &why), why);

    std::vector<std::string> names;

    for (const oly::app::SystemTiming& timing : engine.systemTimings()) {
      names.emplace_back(timing.name);
    }

    return names;
  }
}

TEST_CASE("setUpGame installs the dependency before the plugin that needs it") {
  oly::ecs::World world;
  Engine engine(world);

  oly::app::setUpGame(engine);

  CHECK(engine.plugin<oly::counting::Plugin>().system() < engine.plugin<oly::doubling::Plugin>().system());
}

TEST_CASE("plugin events are declared before the game's") {
  oly::ecs::World world;
  Engine engine(world);

  oly::app::setUpGame(engine);

  CHECK(engine.eventTypeOf(oly::app::eventKey<oly::counting::Counted>()) == 0);
  CHECK(engine.eventTypeOf(oly::app::eventKey<game::Hit>()) == 1);
}

TEST_CASE("the dispatch order does not depend on the install order") {
  const std::vector<std::string> countingFirst = dispatchOrder<oly::counting::Plugin, oly::doubling::Plugin>();

  const std::vector<std::string> doublingFirst = dispatchOrder<oly::doubling::Plugin, oly::counting::Plugin>();

  CHECK(countingFirst == std::vector<std::string>{"count", "writeDoubles"});
  CHECK(doublingFirst == countingFirst);
}

TEST_CASE("the doubling system sees the step's counts") {
  oly::ecs::World world;
  Engine engine(world);
  oly::app::setUpGame(engine);
  engine.addSystem<&addTenToCounters>(Update{}, "addTen").before<oly::counting::Counting>();
  const oly::ecs::Entity entity = world.spawn(oly::counting::Counter{0}, oly::doubling::Doubled{0});
  engine.frame(0.0);

  engine.frame(1.0 / 60);

  CHECK(world.get<oly::counting::Counter>(entity).value == 11);
  CHECK(world.get<oly::doubling::Doubled>(entity).value == 22);
}

TEST_CASE("the Engine times a plugin's systems like the game's") {
  oly::ecs::World world;
  Engine engine(world);
  oly::app::setUpGame(engine);
  engine.setTimingEnabled(true);
  engine.frame(0.0);

  engine.frame(1.0 / 60);

  const std::span<const oly::app::SystemTiming> timings = engine.systemTimings();
  REQUIRE(timings.size() == 2);
  CHECK(timings[0].name == "count");
  CHECK(timings[0].ran);
  CHECK(timings[1].name == "writeDoubles");
  CHECK(timings[1].ran);
}

TEST_CASE("a plugin's component holds an array of a dependency's struct, laid out as in oly-schema") {
  static_assert(sizeof(oly::doubling::Ledger) == 24 && alignof(oly::doubling::Ledger) == 4);

  oly::ecs::World world;
  const oly::ecs::Entity holder = world.spawn(oly::doubling::Ledger{{oly::counting::Tally{3, oly::ecs::NullEntity}, oly::counting::Tally{4, oly::ecs::NullEntity}}});

  const oly::doubling::Ledger& ledger = world.get<oly::doubling::Ledger>(holder);

  CHECK(ledger.tallies[1].hits == 4);
  std::string why;
  CHECK_MESSAGE(oly::ecs::checkInvariants(world, &why), why);
}

TEST_CASE("the game's reflection table describes a plugin type that holds a dependency's struct") {
  const std::span<const oly::core::TypeDescriptor> table = oly::app::reflectionTable();

  const oly::core::TypeDescriptor* ledger = oly::core::findTypeDescriptor(table, oly::core::stableIdOf("doubling::Ledger"));
  const oly::core::TypeDescriptor* tally = oly::core::findTypeDescriptor(table, oly::core::stableIdOf("counting::Tally"));

  REQUIRE(ledger != nullptr);
  REQUIRE(tally != nullptr);
  CHECK(ledger->kind == oly::core::DescriptorKind::Component);
  CHECK(ledger->size == sizeof(oly::doubling::Ledger));
  REQUIRE(ledger->fields.size() == 1);
  CHECK(ledger->fields[0].type == oly::core::FieldType::Struct);
  CHECK(ledger->fields[0].arrayLength == 2);
  CHECK(ledger->fields[0].typeId == tally->stableId);
  CHECK(tally->fields[1].type == oly::core::FieldType::Entity);
  CHECK(tally->fields[1].offset == offsetof(oly::counting::Tally, last));
}
