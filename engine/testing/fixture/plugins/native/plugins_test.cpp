#include <doctest/doctest.h>

#include <cstddef>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/app/plugin_configs.hpp"
#include "oly/app/schema.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/assets/handle.hpp"
#include "oly/core/identity.hpp"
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

    const auto invariants = oly::ecs::checkInvariants(world);

    CHECK_MESSAGE(invariants.has_value(), invariants.error_or(""));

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

TEST_CASE("setUpGame with an empty PluginConfigs installs the same plugins") {
  oly::ecs::World world;
  Engine engine(world);

  oly::app::setUpGame(engine, oly::app::PluginConfigs{});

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

  CHECK(countingFirst == std::vector<std::string>{"count", "writeDoubles", "counting.extractTotal"});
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

  REQUIRE(timings.size() == 3);
  CHECK(timings[0].name == "count");
  CHECK(timings[0].ran);
  CHECK(timings[1].name == "writeDoubles");
  CHECK(timings[1].ran);
  CHECK(timings[2].name == "counting.extractTotal");
  CHECK(timings[2].ran);
}

TEST_CASE("a plugin's component holds an array of a dependency's struct, laid out as in oly-schema") {
  static_assert(sizeof(oly::doubling::Ledger) == 24 && alignof(oly::doubling::Ledger) == 4);

  oly::ecs::World world;

  const oly::ecs::Entity holder = world.spawn(oly::doubling::Ledger{{oly::counting::Tally{3, oly::ecs::NullEntity}, oly::counting::Tally{4, oly::ecs::NullEntity}}});

  const oly::doubling::Ledger& ledger = world.get<oly::doubling::Ledger>(holder);

  CHECK(ledger.tallies[1].hits == 4);

  const auto invariants = oly::ecs::checkInvariants(world);

  CHECK_MESSAGE(invariants.has_value(), invariants.error_or(""));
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

TEST_CASE("the game's reflection table describes a plugin's asset and the handle fields that name it") {
  static_assert(sizeof(oly::doubling::Cookbook) == 24 && alignof(oly::doubling::Cookbook) == 4);
  static_assert(std::is_same_v<decltype(game::Shelf::book), oly::assets::Handle<oly::doubling::Recipe>>);

  const std::span<const oly::core::TypeDescriptor> table = oly::app::reflectionTable();

  const oly::core::TypeDescriptor* recipe = oly::core::findTypeDescriptor(table, oly::core::stableIdOf("doubling::Recipe"));
  const oly::core::TypeDescriptor* cookbook = oly::core::findTypeDescriptor(table, oly::core::stableIdOf("doubling::Cookbook"));
  const oly::core::TypeDescriptor* shelf = oly::core::findTypeDescriptor(table, oly::core::stableIdOf("game::Shelf"));

  REQUIRE(recipe != nullptr);
  REQUIRE(cookbook != nullptr);
  REQUIRE(shelf != nullptr);

  CHECK(recipe->kind == oly::core::DescriptorKind::Asset);
  CHECK(recipe->size == 0);
  CHECK(recipe->fields.empty());
  CHECK(oly::core::Identity<oly::doubling::Recipe>::qualifiedName == "doubling::Recipe");

  REQUIRE(cookbook->fields.size() == 2);
  CHECK(cookbook->fields[0].type == oly::core::FieldType::Handle);
  CHECK(cookbook->fields[0].typeId == recipe->stableId);
  CHECK(cookbook->fields[1].type == oly::core::FieldType::Handle);
  CHECK(cookbook->fields[1].offset == offsetof(oly::doubling::Cookbook, pages));
  CHECK(cookbook->fields[1].arrayLength == 2);

  REQUIRE(shelf->fields.size() == 1);
  CHECK(shelf->fields[0].type == oly::core::FieldType::Handle);
  CHECK(shelf->fields[0].typeId == recipe->stableId);
}
