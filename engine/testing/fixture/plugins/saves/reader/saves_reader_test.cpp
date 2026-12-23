#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "oly/app/detail/save_format.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/app/save.hpp"
#include "oly/bells/schema.generated.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "schema.generated.hpp"
#include "thruster/schema.generated.hpp"

namespace {

  using oly::app::Engine;
  using oly::app::LoadReport;
  using oly::ecs::Entity;
  using oly::ecs::World;

  struct Rig {
    World world;
    Engine engine{world};

    Rig() {
      oly::app::setUpGame(engine);
    }
  };

  // Written by fixture.saves.write, the other build's test, in the working directory.
  std::vector<std::byte> readSave() {
    std::ifstream file("saves.bin", std::ios::binary);

    REQUIRE_MESSAGE(file.good(), "saves.bin is written by fixture.saves.write");

    const std::vector<char> text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

    return std::vector<std::byte>(reinterpret_cast<const std::byte*>(text.data()), reinterpret_cast<const std::byte*>(text.data()) + text.size());
  }

  // A save of `tagCount` distinct tags, each alone in its own archetype after the empty one: the shape that makes a linear
  // lookup by stable id quadratic.
  std::vector<std::byte> manyTagsSave(uint32_t tagCount, bool repeatLast, uint32_t version = 1, uint32_t freeIdCount = 0, uint32_t freeIdsWritten = 0, uint32_t firstFreeId = 4, uint64_t collections = 0) {
    using oly::app::detail::ByteWriter;

    const uint32_t writtenTagCount = tagCount + (repeatLast ? 1 : 0);

    ByteWriter writer;

    writer.raw(oly::app::detail::SaveMagic, sizeof oly::app::detail::SaveMagic);
    writer.u32(version);
    writer.u32(writtenTagCount);

    for (uint32_t index = 0; index < writtenTagCount; ++index) {
      const uint32_t distinct = index < tagCount ? index : tagCount - 1;

      writer.u64(distinct + 1);
      writer.string("tag" + std::to_string(distinct));
      writer.u8(std::to_underlying(oly::core::DescriptorKind::Tag));
      writer.u32(0);
      writer.u32(1);
      writer.u8(0);
      writer.u32(0);
      writer.u32(0);
    }

    writer.u32(0);
    writer.u32(0);

    const std::vector<std::byte> clock(sizeof(oly::app::Clock), std::byte{0});

    writer.raw(clock.data(), clock.size());
    writer.u32(0);
    writer.u32(0);

    if (version >= 2) {
      writer.u64(collections);
      writer.u32(freeIdCount);

      for (uint32_t index = 0; index < freeIdsWritten; ++index) {
        writer.u32(firstFreeId + index);
      }
    }

    writer.u32(tagCount + 1);

    if (version >= 2) {
      writer.u32(0);
      writer.u64(0);
    }

    writer.u32(0);
    writer.u32(0);

    for (uint32_t index = 0; index < tagCount; ++index) {
      if (version >= 2) {
        writer.u32(index + 1);
        writer.u64(0);
      }

      writer.u32(1);
      writer.u64(index + 1);
      writer.u32(0);
    }

    return writer.take();
  }

  bool contains(const std::vector<std::string>& list, const std::string& item) {
    return std::find(list.begin(), list.end(), item) != list.end();
  }

  void checkWorld(World& world) {
    const auto invariants = oly::ecs::checkInvariants(world);

    CHECK_MESSAGE(invariants.has_value(), invariants.error_or(""));
  }

  void checkRefused(const std::vector<std::byte>& bytes, const std::string& cause) {
    Rig rig;

    const LoadReport report = rig.engine.restore(bytes);

    CHECK_FALSE(report.loaded());
    CHECK_MESSAGE(report.refusal.contains(cause), report.refusal);

    CHECK(report.droppedTypes.empty());
    CHECK(report.droppedFields.empty());
    CHECK(report.zeroedFields.empty());
    CHECK(report.droppedMachines.empty());
    CHECK(report.startedMachines.empty());

    CHECK(rig.world.slotCount() == 0);

    checkWorld(rig.world);
  }

}

TEST_CASE("a save from a build with one plugin less loads") {
  const std::vector<std::byte> bytes = readSave();

  Rig rig;

  const LoadReport report = rig.engine.restore(bytes);

  REQUIRE_MESSAGE(report.loaded(), report.refusal);
  CHECK(oly::app::detail::lastConvertedColumnCount() > 0);

  const oly::ecs::ComponentId thrusterBody = oly::ecs::componentId<thruster::Body>();

  for (const oly::ecs::ArchetypeStats& archetype : oly::ecs::stats(rig.world).archetypes) {
    CHECK(std::find(archetype.signature.begin(), archetype.signature.end(), thrusterBody) == archetype.signature.end());
  }

  CHECK(contains(report.startedMachines, "bells::bell"));

  rig.engine.frame(0.0);

  CHECK(rig.engine.state(oly::bells::bell) == oly::bells::silent);
  CHECK(rig.engine.state(game::game) == game::playing);

  checkWorld(rig.world);
}

TEST_CASE("a type the loading build does not know is dropped and reported") {
  const std::vector<std::byte> bytes = readSave();

  Rig rig;

  const LoadReport report = rig.engine.restore(bytes);

  REQUIRE_MESSAGE(report.loaded(), report.refusal);
  CHECK(contains(report.droppedTypes, "kinematics::Body"));
  CHECK(contains(report.droppedMachines, "lights::light"));

  const Entity first{0, 0};
  const Entity second{1, 0};

  REQUIRE(rig.world.isAlive(first));
  REQUIRE(rig.world.isAlive(second));

  CHECK(rig.world.has<game::Crate>(second));
  CHECK(rig.world.has<game::Sealed>(second));

  checkWorld(rig.world);
}

TEST_CASE("archetypes that differ only by a dropped type merge in saved order") {
  const std::vector<std::byte> bytes = readSave();

  Rig rig;

  REQUIRE(rig.engine.restore(bytes).loaded());

  const oly::ecs::ComponentId crate = oly::ecs::componentId<game::Crate>();
  const oly::ecs::ComponentId sealed = oly::ecs::componentId<game::Sealed>();

  uint32_t holding = 0;
  uint32_t rows = 0;

  for (const oly::ecs::ArchetypeStats& archetype : oly::ecs::stats(rig.world).archetypes) {
    const bool hasCrate = std::find(archetype.signature.begin(), archetype.signature.end(), crate) != archetype.signature.end();
    const bool hasSealed = std::find(archetype.signature.begin(), archetype.signature.end(), sealed) != archetype.signature.end();

    if (hasCrate && hasSealed) {
      ++holding;
      rows = archetype.count;
    }
  }

  CHECK(holding == 1);
  CHECK(rows == 2);

  const oly::ecs::WorldStats stats = oly::ecs::stats(rig.world);

  for (uint32_t index = 0; index < stats.archetypes.size(); ++index) {
    CHECK(stats.archetypes[index].id == index);
  }

  std::vector<uint8_t> smalls;

  rig.world.query<const game::Crate>().each([&smalls](const game::Crate& value) { smalls.push_back(value.pair.small); });

  CHECK(smalls == std::vector<uint8_t>{1, 3});

  checkWorld(rig.world);
}

TEST_CASE("a version 1 save still restores, with ids in listed order") {
  Rig rig;

  REQUIRE(rig.engine.restore(manyTagsSave(3, false)).loaded());

  const oly::ecs::WorldStats stats = oly::ecs::stats(rig.world);

  CHECK(oly::ecs::archetypeCount(rig.world) == stats.archetypes.size());

  for (uint32_t index = 0; index < stats.archetypes.size(); ++index) {
    CHECK(stats.archetypes[index].id == index);
  }

  checkWorld(rig.world);
}

TEST_CASE("a version 2 save whose archetypes merge restores with ids in listed order and a fresh counter") {
  Rig rig;

  const std::vector<std::byte> bytes = manyTagsSave(3, false, 2, 2, 2, 4, 9);

  REQUIRE_MESSAGE(rig.engine.restore(bytes).loaded(), "free ids 4 and 5, collections 9; the unknown tags merge, so the ids fall back to listed order");

  const oly::ecs::WorldStats stats = oly::ecs::stats(rig.world);

  REQUIRE(stats.archetypes.size() == 1);
  CHECK(stats.archetypes[0].id == 0);

  rig.world.collectArchetypes(1);
  rig.world.spawn(game::Sealed{});

  CHECK(oly::ecs::stats(rig.world).archetypes.back().id == 1);

  checkWorld(rig.world);
}

TEST_CASE("a version 2 save whose free count the file cannot hold refuses without allocating") {
  checkRefused(manyTagsSave(3, false, 2, 0xFFFFFFFFu, 0), "truncated");
}

TEST_CASE("a version 2 save that lists a live archetype id as free refuses the load") {
  checkRefused(manyTagsSave(3, false, 2, 1, 1, 1), "free archetype ids");
}

TEST_CASE("a changed type is copied field by field by name") {
  const std::vector<std::byte> bytes = readSave();

  Rig rig;

  const LoadReport report = rig.engine.restore(bytes);

  REQUIRE_MESSAGE(report.loaded(), report.refusal);
  CHECK(contains(report.droppedFields, "game::Crate.weight"));
  CHECK(contains(report.zeroedFields, "game::Crate.label"));
  CHECK(contains(report.zeroedFields, "game::Crate.buddy"));

  const Entity first{0, 0};
  const Entity second{1, 0};
  const game::Crate& firstCrate = rig.world.get<game::Crate>(first);
  const game::Crate& secondCrate = rig.world.get<game::Crate>(second);

  CHECK(firstCrate.pair.small == 1);
  CHECK(firstCrate.pair.large == 2);
  CHECK(firstCrate.owner == second);
  CHECK(firstCrate.mood == game::Mood::calm);
  CHECK(firstCrate.label == 0);
  CHECK(firstCrate.buddy == oly::ecs::NullEntity);

  CHECK(secondCrate.pair.small == 3);
  CHECK(secondCrate.pair.large == 4);
  CHECK(secondCrate.owner == oly::ecs::NullEntity);
  CHECK(secondCrate.buddy == oly::ecs::NullEntity);

  CHECK(rig.world.resource<game::Seed>().value == 42);

  checkWorld(rig.world);
}

TEST_CASE("a field whose type changed refuses the load") {
  std::vector<std::byte> bytes = readSave();

  const oly::app::detail::SaveReader reader(bytes);
  const oly::app::detail::SavedType* pair = reader.findType(oly::core::stableIdOf("game::Pair"));

  REQUIRE(pair != nullptr);

  const auto large = std::find_if(pair->fields.begin(), pair->fields.end(), [](const oly::app::detail::SavedField& field) static { return field.name == "large"; });

  REQUIRE(large != pair->fields.end());

  bytes[large->typeOffset] = std::byte{std::to_underlying(oly::core::FieldType::F32)};

  checkRefused(bytes, "changed its type");
}

TEST_CASE("a saved enum value with no name now refuses the load") {
  std::vector<std::byte> bytes = readSave();

  const oly::app::detail::SaveReader reader(bytes);
  const oly::app::detail::SavedType* mood = reader.findType(oly::core::stableIdOf("game::Mood"));

  REQUIRE(mood != nullptr);
  REQUIRE(mood->enumValues.size() == 2);
  REQUIRE(mood->enumValues[0] == "calm");

  const char renamed[] = {'c', 'o', 'o', 'l'};

  std::memcpy(bytes.data() + mood->enumValueOffsets[0], renamed, sizeof renamed);

  checkRefused(bytes, "has no name in this build");
}

TEST_CASE("a struct field the save lacks holds the null entity in every entity inside it") {
  const std::vector<std::byte> bytes = readSave();

  Rig rig;

  const LoadReport report = rig.engine.restore(bytes);

  REQUIRE_MESSAGE(report.loaded(), report.refusal);
  CHECK(contains(report.zeroedFields, "game::Crate.link"));

  const Entity first{0, 0};

  REQUIRE(rig.world.isAlive(first));
  CHECK(rig.world.get<game::Crate>(first).link.target == oly::ecs::NullEntity);

  checkWorld(rig.world);
}

TEST_CASE("a field placed outside its type refuses the load") {
  std::vector<std::byte> bytes = readSave();

  const oly::app::detail::SaveReader reader(bytes);
  const oly::app::detail::SavedType* crate = reader.findType(oly::core::stableIdOf("game::Crate"));

  REQUIRE(crate != nullptr);
  REQUIRE_FALSE(crate->fields.empty());

  const uint32_t outside = 100000;

  std::memcpy(bytes.data() + crate->fields.front().typeOffset + 1, &outside, sizeof outside);

  checkRefused(bytes, "outside");
}

TEST_CASE("an enum saved with a size that no integer has refuses the load") {
  std::vector<std::byte> bytes = readSave();

  const oly::app::detail::SaveReader reader(bytes);
  const oly::app::detail::SavedType* mood = reader.findType(oly::core::stableIdOf("game::Mood"));

  REQUIRE(mood != nullptr);

  const uint32_t size = 1000;

  std::memcpy(bytes.data() + mood->sizeOffset, &size, sizeof size);

  checkRefused(bytes, "size");
}

TEST_CASE("a saved resource that names a component refuses the load") {
  std::vector<std::byte> bytes = readSave();

  const oly::app::detail::SaveReader reader(bytes);

  REQUIRE_FALSE(reader.resources().empty());

  const uint64_t crate = oly::core::stableIdOf("game::Crate");
  const size_t idOffset = static_cast<size_t>(reader.resources().front().bytes.data() - bytes.data()) - sizeof(uint32_t) - sizeof(uint64_t);

  std::memcpy(bytes.data() + idOffset, &crate, sizeof crate);

  checkRefused(bytes, "is not a resource");
}

TEST_CASE("a saved resource whose bytes are not the size of its type refuses the load") {
  std::vector<std::byte> bytes = readSave();

  const oly::app::detail::SaveReader reader(bytes);
  const oly::app::detail::SavedType* seed = reader.findType(oly::core::stableIdOf("game::Seed"));

  REQUIRE(seed != nullptr);

  const uint32_t size = seed->size + 8;

  std::memcpy(bytes.data() + seed->sizeOffset, &size, sizeof size);

  checkRefused(bytes, "bytes");
}

TEST_CASE("a saved state that no longer exists refuses the load") {
  std::vector<std::byte> bytes = readSave();

  const oly::app::detail::SaveReader reader(bytes);
  const auto machine = std::find_if(reader.machines().begin(), reader.machines().end(), [](const oly::app::detail::SavedMachine& saved) static { return saved.machineName == "game::game"; });

  REQUIRE(machine != reader.machines().end());

  const uint64_t unknown = 0x0123456789abcdefULL;

  std::memcpy(bytes.data() + machine->stateOffset, &unknown, sizeof unknown);

  checkRefused(bytes, "no longer exists");
}

TEST_CASE("a save of many tiny types and archetypes is read in linear time") {
  constexpr uint32_t tagCount = 40000;
  const std::vector<std::byte> bytes = manyTagsSave(tagCount, false);

  const auto start = std::chrono::steady_clock::now();
  const oly::app::detail::SaveReader reader(bytes);
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);

  CHECK_MESSAGE(reader.ok(), reader.refusal());
  CHECK(reader.types().size() == tagCount);
  CHECK(reader.archetypes().size() == tagCount + 1);

  CHECK_MESSAGE(elapsed.count() < 2000, "reading took " << elapsed.count() << " ms");
}

TEST_CASE("a type named twice among many refuses the load") {
  const std::vector<std::byte> bytes = manyTagsSave(1000, true);

  const oly::app::detail::SaveReader reader(bytes);

  CHECK_FALSE(reader.ok());
  CHECK_MESSAGE(reader.refusal().contains("names the type tag999 twice"), reader.refusal());
}
