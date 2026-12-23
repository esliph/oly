#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "oly/app/detail/save_format.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/app/save.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/counting/plugin.hpp"
#include "oly/counting/schema.generated.hpp"
#include "oly/doubling/plugin.hpp"
#include "oly/doubling/schema.generated.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/kinematics/plugin.hpp"
#include "oly/kinematics/schema.generated.hpp"
#include "oly/lights/plugin.hpp"
#include "oly/lights/schema.generated.hpp"
#include "schema.generated.hpp"

namespace {

  using oly::app::Engine;
  using oly::app::LoadReport;
  using oly::ecs::Entity;
  using oly::ecs::World;

  constexpr double Step = 1.0 / 60;

  struct ConfigurationValue {
    int value;
  };

  int g_enterCount = 0;

  void countEnter(oly::app::StateContext&) {
    ++g_enterCount;
  }

  void advance(oly::app::Query<game::Crate> crates, oly::app::Query<oly::kinematics::Body> bodies) {
    crates.each([](game::Crate& crate) { crate.weight += 3; });
    bodies.each([](oly::kinematics::Body& body) { body.speed += 0.5f; });
  }

  struct Rig {
    World world;
    Engine engine;

    explicit Rig(oly::app::EngineConfig config = {})
      : engine(world, config) {
      oly::app::setUpGame(engine);
      engine.addSystem<&advance>(oly::app::Update{}, "advance");
    }
  };

  void runFrames(Engine& engine, uint32_t first, uint32_t last) {
    for (uint32_t frame = first; frame <= last; ++frame) {
      engine.frame(static_cast<double>(frame) * Step);
    }
  }

  void checkWorld(World& world) {
    const auto invariants = oly::ecs::checkInvariants(world);

    CHECK_MESSAGE(invariants.has_value(), invariants.error_or(""));
  }

  std::vector<Entity> populate(World& world) {
    std::vector<Entity> entities;
    const Entity anchor = world.spawn(oly::counting::Counter{100});

    entities.push_back(anchor);

    for (uint32_t index = 0; index < 8; ++index) {
      const game::Mood mood = index % 2 == 0 ? game::Mood::calm : game::Mood::angry;
      const game::Crate crate{index, mood, game::Pair{static_cast<uint8_t>(index), 1000 + index}, anchor};
      const Entity entity = world.spawn(crate, oly::counting::Counter{index}, oly::kinematics::Body{static_cast<float>(index)});

      entities.push_back(entity);

      if (index % 3 == 0) {
        world.add(entity, game::Sealed{});
      }
    }

    oly::doubling::Ledger ledger{};
    ledger.tallies[0] = oly::counting::Tally{4, anchor};
    ledger.tallies[1] = oly::counting::Tally{5, oly::ecs::NullEntity};

    entities.push_back(world.spawn(ledger));

    world.destroy(entities[2]);
    entities.erase(entities.begin() + 2);

    return entities;
  }

  void checkSameEntities(World& expected, World& actual, const std::vector<Entity>& entities) {
    for (const Entity entity : entities) {
      REQUIRE(expected.isAlive(entity) == actual.isAlive(entity));

      const auto* expectedCrate = expected.tryGet<game::Crate>(entity);
      const auto* actualCrate = actual.tryGet<game::Crate>(entity);

      REQUIRE((expectedCrate == nullptr) == (actualCrate == nullptr));

      if (expectedCrate != nullptr) {
        CHECK(expectedCrate->weight == actualCrate->weight);
        CHECK(expectedCrate->mood == actualCrate->mood);
        CHECK(expectedCrate->pair.small == actualCrate->pair.small);
        CHECK(expectedCrate->pair.large == actualCrate->pair.large);
        CHECK(expectedCrate->owner == actualCrate->owner);
      }

      const auto* expectedCounter = expected.tryGet<oly::counting::Counter>(entity);
      const auto* actualCounter = actual.tryGet<oly::counting::Counter>(entity);

      REQUIRE((expectedCounter == nullptr) == (actualCounter == nullptr));

      if (expectedCounter != nullptr) {
        CHECK(expectedCounter->value == actualCounter->value);
      }

      const auto* expectedBody = expected.tryGet<oly::kinematics::Body>(entity);
      const auto* actualBody = actual.tryGet<oly::kinematics::Body>(entity);

      REQUIRE((expectedBody == nullptr) == (actualBody == nullptr));

      if (expectedBody != nullptr) {
        CHECK(expectedBody->speed == actualBody->speed);
      }

      CHECK(expected.has<game::Sealed>(entity) == actual.has<game::Sealed>(entity));
    }
  }

}

TEST_CASE("a restored world hashes like the saved one and continues like it") {
  Rig original;

  const std::vector<Entity> entities = populate(original.world);

  runFrames(original.engine, 0, 30);

  const std::vector<std::byte> bytes = original.engine.save();

  Rig restored;

  const LoadReport report = restored.engine.restore(bytes);

  REQUIRE_MESSAGE(report.loaded(), report.refusal);

  checkWorld(restored.world);
  checkSameEntities(original.world, restored.world, entities);

  restored.engine.frame(30 * Step);
  runFrames(original.engine, 31, 60);
  runFrames(restored.engine, 31, 60);

  checkSameEntities(original.world, restored.world, entities);

  CHECK(restored.engine.time() == original.engine.time());
  CHECK(restored.world.slotCount() == original.world.slotCount());
  CHECK(restored.world.spawn() == original.world.spawn());

  checkWorld(restored.world);
  checkWorld(original.world);
}

TEST_CASE("a restored world continues like the original across a removal and an id reuse") {
  Rig original;

  std::vector<Entity> entities = populate(original.world);

  const Entity sealedOnly = original.world.spawn(game::Sealed{});
  const Entity bodyOnly = original.world.spawn(oly::kinematics::Body{1.0f});

  original.world.destroy(sealedOnly);

  for (int call = 0; call < 3; ++call) {
    original.world.collectArchetypes(3);
  }

  original.world.destroy(bodyOnly);
  original.world.collectArchetypes(3);

  checkWorld(original.world);

  const std::vector<std::byte> bytes = original.engine.save();

  Rig restored;

  const LoadReport report = restored.engine.restore(bytes);

  REQUIRE_MESSAGE(report.loaded(), report.refusal);
  checkWorld(restored.world);

  for (Rig* rig : {&original, &restored}) {
    rig->world.collectArchetypes(3);
    rig->world.collectArchetypes(3);
    rig->world.spawn(game::Sealed{}, oly::kinematics::Body{2.0f});
    checkWorld(rig->world);
  }

  const Entity reusing = original.world.spawn(game::Sealed{}, oly::kinematics::Body{3.0f});

  CHECK(restored.world.spawn(game::Sealed{}, oly::kinematics::Body{3.0f}) == reusing);

  entities.push_back(reusing);

  const oly::ecs::WorldStats originalStats = oly::ecs::stats(original.world);
  const oly::ecs::WorldStats restoredStats = oly::ecs::stats(restored.world);

  REQUIRE(originalStats.archetypes.size() == restoredStats.archetypes.size());

  for (size_t index = 0; index < originalStats.archetypes.size(); ++index) {
    CHECK(originalStats.archetypes[index].id == restoredStats.archetypes[index].id);
    CHECK(originalStats.archetypes[index].signature == restoredStats.archetypes[index].signature);
  }

  std::vector<Entity> originalOrder, restoredOrder;

  original.world.query<const oly::kinematics::Body>().each([&](Entity entity, const oly::kinematics::Body&) { originalOrder.push_back(entity); });
  restored.world.query<const oly::kinematics::Body>().each([&](Entity entity, const oly::kinematics::Body&) { restoredOrder.push_back(entity); });

  CHECK(originalOrder.size() > 8);
  CHECK(originalOrder == restoredOrder);

  checkSameEntities(original.world, restored.world, entities);

  checkWorld(original.world);
  checkWorld(restored.world);
}

TEST_CASE("an engine-driven restored world continues like the original across a removal and an id reuse") {
  oly::app::EngineConfig config;
  config.archetypeIdleCollections = 3;

  Rig original(config);

  std::vector<Entity> entities = populate(original.world);
  const Entity sealedOnly = original.world.spawn(game::Sealed{});
  const Entity bodyOnly = original.world.spawn(oly::kinematics::Body{1.0f});

  original.world.destroy(sealedOnly);

  uint32_t frame = 0;

  while (oly::ecs::archetypeRemovalCount(original.world) == 0) {
    REQUIRE(frame < 20);
    original.engine.frame(static_cast<double>(frame++) * Step);
  }

  original.world.destroy(bodyOnly);
  original.engine.frame(static_cast<double>(frame++) * Step);

  checkWorld(original.world);

  const std::vector<std::byte> bytes = original.engine.save();

  Rig restored(config);

  const LoadReport report = restored.engine.restore(bytes);

  REQUIRE_MESSAGE(report.loaded(), report.refusal);

  restored.engine.frame(static_cast<double>(frame - 1) * Step);

  const uint64_t removalsBefore = oly::ecs::archetypeRemovalCount(restored.world);

  for (uint32_t next = frame; next < frame + 20; ++next) {
    for (Rig* rig : {&original, &restored}) {
      if (next == frame + 6) {
        rig->world.spawn(game::Sealed{}, oly::kinematics::Body{2.0f});
      }

      rig->engine.frame(static_cast<double>(next) * Step);

      checkWorld(rig->world);
    }
  }

  CHECK(oly::ecs::archetypeRemovalCount(restored.world) > removalsBefore);

  const oly::ecs::WorldStats originalStats = oly::ecs::stats(original.world);
  const oly::ecs::WorldStats restoredStats = oly::ecs::stats(restored.world);

  REQUIRE(originalStats.archetypes.size() == restoredStats.archetypes.size());

  for (size_t index = 0; index < originalStats.archetypes.size(); ++index) {
    CHECK(originalStats.archetypes[index].id == restoredStats.archetypes[index].id);
    CHECK(originalStats.archetypes[index].signature == restoredStats.archetypes[index].signature);
  }

  std::vector<Entity> originalOrder, restoredOrder;

  original.world.query<const oly::kinematics::Body>().each([&](Entity entity, const oly::kinematics::Body&) { originalOrder.push_back(entity); });
  restored.world.query<const oly::kinematics::Body>().each([&](Entity entity, const oly::kinematics::Body&) { restoredOrder.push_back(entity); });

  CHECK(originalOrder == restoredOrder);

  checkSameEntities(original.world, restored.world, entities);
}

TEST_CASE("the clock and the pause come back") {
  Rig original;

  runFrames(original.engine, 0, 7);
  original.engine.pause();

  const std::vector<std::byte> bytes = original.engine.save();

  Rig restored;

  REQUIRE(restored.engine.restore(bytes).loaded());

  CHECK(restored.engine.time() == original.engine.time());
  CHECK(restored.engine.paused());

  restored.engine.frame(7 * Step);
  restored.engine.frame(8 * Step);

  CHECK(restored.engine.time() == original.engine.time());

  restored.engine.resume();
  restored.engine.frame(9 * Step);

  CHECK(restored.engine.time() == original.engine.time() + restored.engine.fixedDeltaTime());

  checkWorld(restored.world);
}

TEST_CASE("machines come back without hooks") {
  Rig original;

  original.engine.frame(0.0);
  original.engine.requestState(game::playing);
  original.engine.requestState(oly::lights::on);
  original.engine.frame(Step);

  REQUIRE(original.engine.state(game::game) == game::playing);
  REQUIRE(original.engine.state(oly::lights::light) == oly::lights::on);

  const std::vector<std::byte> bytes = original.engine.save();

  Rig restored;

  restored.engine.onEnter(game::menu, "countMenu", &countEnter);
  restored.engine.onEnter(game::playing, "countPlaying", &countEnter);
  restored.engine.onEnter(oly::lights::off, "countOff", &countEnter);
  restored.engine.onEnter(oly::lights::on, "countOn", &countEnter);

  g_enterCount = 0;

  REQUIRE(restored.engine.restore(bytes).loaded());

  CHECK(restored.engine.state(game::game) == game::playing);
  CHECK(restored.engine.state(oly::lights::light) == oly::lights::on);

  restored.engine.frame(Step);

  CHECK(g_enterCount == 0);
  CHECK(restored.engine.state(game::game) == game::playing);
  CHECK(restored.engine.state(oly::lights::light) == oly::lights::on);

  checkWorld(restored.world);
}

TEST_CASE("a saved sub-machine under a state its parent is not in refuses the load") {
  Rig original;

  original.engine.frame(0.0);
  original.engine.requestState(game::playing);
  original.engine.requestState(oly::lights::on);
  original.engine.frame(Step);

  const std::vector<std::byte> bytes = original.engine.save();

  Rig restored;

  restored.engine.bindSubMachine(oly::lights::light, game::menu);

  const LoadReport report = restored.engine.restore(bytes);

  CHECK_FALSE(report.loaded());
  CHECK_MESSAGE(report.refusal.contains("bound under"), report.refusal);

  CHECK(report.startedMachines.empty());
  CHECK(restored.world.slotCount() == 0);

  checkWorld(restored.world);
}

TEST_CASE("a saved sub-machine whose parent machine the save lacks refuses the load") {
  Rig original;

  original.engine.bindSubMachine(game::game, oly::lights::on);
  original.engine.frame(0.0);

  REQUIRE(original.engine.state(game::game).index == oly::app::NoStateIndex);

  const std::vector<std::byte> bytes = original.engine.save();

  Rig restored;

  restored.engine.bindSubMachine(oly::lights::light, game::playing);

  const LoadReport report = restored.engine.restore(bytes);

  CHECK_FALSE(report.loaded());
  CHECK_MESSAGE(report.refusal.contains("bound under"), report.refusal);

  CHECK(report.startedMachines.empty());
  CHECK(restored.world.slotCount() == 0);

  checkWorld(restored.world);
}

TEST_CASE("a saved sub-machine under the state its parent is in loads with no hook") {
  Rig original;

  original.engine.frame(0.0);
  original.engine.requestState(game::playing);
  original.engine.requestState(oly::lights::on);
  original.engine.frame(Step);

  const std::vector<std::byte> bytes = original.engine.save();

  Rig restored;

  restored.engine.bindSubMachine(oly::lights::light, game::playing);
  restored.engine.onEnter(oly::lights::on, "countOn", &countEnter);
  restored.engine.onEnter(oly::lights::off, "countOff", &countEnter);

  g_enterCount = 0;

  REQUIRE(restored.engine.restore(bytes).loaded());

  restored.engine.frame(Step);

  CHECK(g_enterCount == 0);
  CHECK(restored.engine.state(oly::lights::light) == oly::lights::on);

  checkWorld(restored.world);
}

TEST_CASE("a .oly resource comes back and a configuration resource stays") {
  Rig original;

  original.world.insertResource(game::Seed{UINT64_MAX});
  original.world.insertResource(ConfigurationValue{1});

  const std::vector<std::byte> bytes = original.engine.save();

  Rig restored;

  restored.world.insertResource(ConfigurationValue{5});

  REQUIRE(restored.engine.restore(bytes).loaded());

  REQUIRE(restored.world.tryResource<game::Seed>() != nullptr);
  CHECK(restored.world.resource<game::Seed>().value == UINT64_MAX);

  CHECK(restored.world.resource<ConfigurationValue>().value == 5);

  checkWorld(restored.world);
}

TEST_CASE("saving a restored world gives the same bytes") {
  game::Crate dirty;
  std::memset(&dirty, 0xAB, sizeof dirty);
  dirty.weight = 7;
  dirty.mood = game::Mood::angry;
  dirty.pair.small = 3;
  dirty.pair.large = 9;
  dirty.owner = oly::ecs::NullEntity;

  game::Crate clean;
  std::memset(&clean, 0x00, sizeof clean);
  clean.weight = dirty.weight;
  clean.mood = dirty.mood;
  clean.pair.small = dirty.pair.small;
  clean.pair.large = dirty.pair.large;
  clean.owner = dirty.owner;

  Rig withDirtyPadding;

  withDirtyPadding.world.spawn(dirty);

  Rig withCleanPadding;

  withCleanPadding.world.spawn(clean);

  const std::vector<std::byte> bytes = withDirtyPadding.engine.save();

  CHECK(bytes == withCleanPadding.engine.save());

  Rig restored;

  REQUIRE(restored.engine.restore(bytes).loaded());

  CHECK(restored.engine.save() == bytes);

  checkWorld(restored.world);
}

TEST_CASE("restore reports no change when the build is the same") {
  Rig original;

  populate(original.world);
  original.world.insertResource(game::Seed{9});

  original.engine.frame(0.0);

  const std::vector<std::byte> bytes = original.engine.save();

  Rig restored;

  const LoadReport report = restored.engine.restore(bytes);

  CHECK(report.loaded());
  CHECK(report.droppedTypes.empty());
  CHECK(report.droppedFields.empty());
  CHECK(report.zeroedFields.empty());
  CHECK(report.droppedMachines.empty());
  CHECK(report.startedMachines.empty());

  CHECK(oly::app::detail::lastConvertedColumnCount() == 0);

  checkWorld(restored.world);
}

TEST_CASE("a broken save is refused and changes nothing") {
  Rig original;

  populate(original.world);

  const std::vector<std::byte> good = original.engine.save();

  std::vector<std::byte> wrongMagic = good;
  wrongMagic[0] = std::byte{'X'};

  std::vector<std::byte> newerVersion = good;
  newerVersion[4] = std::byte{oly::app::detail::SaveVersion + 1};

  std::vector<std::byte> cut(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(good.size() / 2));

  const struct {
    const std::vector<std::byte>* bytes;
    const char* cause;
  } cases[] = {{&wrongMagic, "magic"}, {&newerVersion, "version"}, {&cut, "truncated"}};

  for (const auto& testCase : cases) {
    Rig restored;

    const LoadReport report = restored.engine.restore(*testCase.bytes);

    CHECK_FALSE(report.loaded());
    CHECK_MESSAGE(report.refusal.contains(testCase.cause), report.refusal);
    CHECK(restored.world.slotCount() == 0);

    checkWorld(restored.world);
  }
}

// Not a check: it writes the save that fixture.saves.read loads. Two archetypes differ only by kinematics::Body, and two
// machines are active, one of them (lights) absent from the reader's build.
TEST_CASE("write the cross-build save") {
  Rig rig;

  const Entity first = rig.world.spawn();
  const Entity second = rig.world.spawn();

  rig.world.add(first, game::Crate{7, game::Mood::calm, game::Pair{1, 2}, second});
  rig.world.add(first, game::Sealed{});
  rig.world.add(second, game::Crate{8, game::Mood::calm, game::Pair{3, 4}, oly::ecs::NullEntity});
  rig.world.add(second, game::Sealed{});
  rig.world.add(second, oly::kinematics::Body{1.5f});
  rig.world.insertResource(game::Seed{42});

  rig.engine.frame(0.0);
  rig.engine.requestState(game::playing);
  rig.engine.requestState(oly::lights::on);
  rig.engine.frame(Step);

  const std::vector<std::byte> bytes = rig.engine.save();

  std::ofstream file("saves.bin", std::ios::binary);

  file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));

  CHECK(file.good());
}
