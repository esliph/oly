#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include "clock_table.hpp"
#include "components.hpp"
#include "oly/app/detail/save_format.hpp"
#include "oly/app/engine.hpp"

namespace {

  using oly::app::Engine;
  using oly::app::LoadReport;
  using oly::app::detail::ByteWriter;
  using oly::app::detail::SaveReader;

  constexpr std::string_view JournalName = "saved_resources::Journal";
  constexpr std::string_view InventoryName = "saved_resources::Inventory";

  struct Journal {
    std::vector<uint32_t> lines;
  };

  struct Inventory {
    std::string items;
  };

  void writeJournal(const Journal& journal, std::vector<std::byte>& bytes) {
    const std::span<const std::byte> lines = std::as_bytes(std::span(journal.lines));

    bytes.insert(bytes.end(), lines.begin(), lines.end());
  }

  std::expected<Journal, std::string> readJournal(std::span<const std::byte> bytes) {
    if (bytes.size() % sizeof(uint32_t) != 0) {
      return std::unexpected("half a line");
    }

    Journal journal{std::vector<uint32_t>(bytes.size() / sizeof(uint32_t))};

    if (!bytes.empty()) {
      std::memcpy(journal.lines.data(), bytes.data(), bytes.size());
    }

    return journal;
  }

  void writeInventory(const Inventory& inventory, std::vector<std::byte>& bytes) {
    for (const char item : inventory.items) {
      bytes.push_back(static_cast<std::byte>(item));
    }
  }

  std::expected<Inventory, std::string> readInventory(std::span<const std::byte> bytes) {
    Inventory inventory;

    for (const std::byte item : bytes) {
      inventory.items.push_back(static_cast<char>(item));
    }

    return inventory;
  }

  std::expected<Inventory, std::string> refuseInventory(std::span<const std::byte>) {
    return std::unexpected("the bag is torn");
  }

  struct Rig {
    oly::ecs::World world;
    Engine engine{world};

    Rig() {
      engine.declareReflection(clockTable);
    }
  };

  struct JournalRig : Rig {
    explicit JournalRig(std::vector<uint32_t> lines) {
      world.insertResource(Journal{std::move(lines)});
      engine.saveResource<Journal>(JournalName, writeJournal, readJournal);
    }

    const std::vector<uint32_t>& lines() {
      return world.resource<Journal>().lines;
    }
  };

  void addInventory(Rig& rig, std::string items, std::expected<Inventory, std::string> (*read)(std::span<const std::byte> bytes) = readInventory) {
    rig.world.insertResource(Inventory{std::move(items)});
    rig.engine.saveResource<Inventory>(InventoryName, writeInventory, read);
  }

  std::vector<std::byte> saveOf(std::vector<uint32_t> lines) {
    JournalRig rig(std::move(lines));

    rig.world.spawn();

    return rig.engine.save();
  }

  // A save with no type, no entity and nothing in its other sections, in the layout of an older version.
  std::vector<std::byte> emptySaveOfVersion(uint32_t version) {
    ByteWriter writer;

    writer.raw(oly::app::detail::SaveMagic, sizeof oly::app::detail::SaveMagic);
    writer.u32(version);
    writer.u32(0); // types
    writer.u32(0); // entity slots
    writer.u32(0); // free slots

    const std::vector<std::byte> clock(sizeof(oly::app::Clock), std::byte{0});

    writer.raw(clock.data(), clock.size());
    writer.u32(0); // machines

    if (version >= 3) {
      writer.u32(0); // assets
    }

    writer.u32(0); // resources

    if (version >= 2) {
      writer.u64(0); // collections
      writer.u32(0); // free archetype ids
    }

    writer.u32(1); // archetypes: the empty one

    if (version >= 2) {
      writer.u32(0); // id
      writer.u64(0); // empty since
    }

    writer.u32(0); // components
    writer.u32(0); // rows

    return writer.take();
  }

  // Where each number of the first C++ resource of a save sits.
  struct EntryOffsets {
    size_t entryCount;
    size_t nameSize;
    size_t byteCount;
    size_t end;
  };

  EntryOffsets offsetsOfFirstEntry(const std::vector<std::byte>& save) {
    const SaveReader reader(save);

    REQUIRE_MESSAGE(reader.ok(), reader.refusal());
    REQUIRE_FALSE(reader.cppResources().empty());

    const oly::app::detail::SavedCppResource& entry = reader.cppResources().front();
    const size_t byteCount = static_cast<size_t>(entry.bytes.data() - save.data()) - sizeof(uint32_t);
    const size_t nameSize = byteCount - entry.qualifiedName.size() - sizeof(uint32_t);

    return EntryOffsets{nameSize - sizeof(uint64_t) - sizeof(uint32_t), nameSize, byteCount, byteCount + sizeof(uint32_t) + entry.bytes.size()};
  }

  std::vector<std::byte> withNumberAt(std::vector<std::byte> save, size_t offset, uint32_t number) {
    std::memcpy(save.data() + offset, &number, sizeof number);

    return save;
  }

  void checkRefused(std::span<const std::byte> save, std::string_view cause) {
    JournalRig rig({42});

    const LoadReport report = rig.engine.restore(save);

    CHECK_FALSE(report.loaded());
    CHECK_MESSAGE(report.refusal.contains(cause), report.refusal);
    CHECK(rig.world.slotCount() == 0);
    CHECK(rig.lines() == std::vector<uint32_t>{42});

    CHECK_INVARIANTS(rig.world);
  }

}

TEST_CASE("a C++ resource of variable length comes back through its own bytes") {
  for (const std::vector<uint32_t>& lines : {std::vector<uint32_t>{}, std::vector<uint32_t>{7}, std::vector<uint32_t>{3, 1, 4, 1, 5, 9}}) {
    const std::vector<std::byte> save = saveOf(lines);
    JournalRig restored({42, 43});

    const LoadReport report = restored.engine.restore(save);

    REQUIRE_MESSAGE(report.loaded(), report.refusal);
    CHECK(report.droppedTypes.empty());
    CHECK(restored.lines() == lines);
    CHECK(restored.world.slotCount() == 1);
    CHECK(restored.engine.save() == save);

    CHECK_INVARIANTS(restored.world);
  }
}

TEST_CASE("the C++ resources of a save are listed in registration order") {
  JournalRig rig({1});

  addInventory(rig, "rope");

  const std::vector<std::byte> save = rig.engine.save();

  const SaveReader reader(save);

  REQUIRE_MESSAGE(reader.ok(), reader.refusal());
  REQUIRE(reader.cppResources().size() == 2);
  CHECK(reader.cppResources()[0].qualifiedName == JournalName);
  CHECK(reader.cppResources()[1].qualifiedName == InventoryName);
}

TEST_CASE("a save of an older version leaves a C++ resource as the game inserted it") {
  for (const uint32_t version : {1u, 2u, 3u}) {
    CAPTURE(version);

    JournalRig rig({42});

    const LoadReport report = rig.engine.restore(emptySaveOfVersion(version));

    REQUIRE_MESSAGE(report.loaded(), report.refusal);
    CHECK(report.droppedTypes.empty());
    CHECK(rig.lines() == std::vector<uint32_t>{42});

    CHECK_INVARIANTS(rig.world);
  }
}

TEST_CASE("a C++ resource the save lacks keeps the value the game inserted") {
  Rig source;
  JournalRig rig({42});

  const LoadReport report = rig.engine.restore(source.engine.save());

  REQUIRE_MESSAGE(report.loaded(), report.refusal);
  CHECK(rig.lines() == std::vector<uint32_t>{42});
}

TEST_CASE("a C++ resource this build does not register is dropped and reported") {
  JournalRig source({1, 2});

  addInventory(source, "rope");
  source.world.spawn();

  Rig restored;

  addInventory(restored, "");

  const LoadReport report = restored.engine.restore(source.engine.save());

  REQUIRE_MESSAGE(report.loaded(), report.refusal);
  CHECK(report.droppedTypes == std::vector<std::string>{std::string(JournalName)});
  CHECK(restored.world.resource<Inventory>().items == "rope");
  CHECK(restored.world.slotCount() == 1);

  CHECK_INVARIANTS(restored.world);
}

TEST_CASE("a C++ resource that cannot be read refuses the save and changes nothing") {
  JournalRig source({1, 2});

  addInventory(source, "rope");
  source.world.spawn();
  source.engine.pause();

  JournalRig rig({42});

  addInventory(rig, "lamp", refuseInventory);

  const LoadReport report = rig.engine.restore(source.engine.save());

  CHECK_MESSAGE(report.refusal.contains(InventoryName), report.refusal);
  CHECK_MESSAGE(report.refusal.contains("the bag is torn"), report.refusal);
  CHECK(report.droppedTypes.empty());
  CHECK(rig.lines() == std::vector<uint32_t>{42});
  CHECK(rig.world.resource<Inventory>().items == "lamp");
  CHECK(rig.world.slotCount() == 0);
  CHECK_FALSE(rig.engine.paused());

  CHECK_INVARIANTS(rig.world);
}

TEST_CASE("a save cut at any byte is refused and changes nothing") {
  const std::vector<std::byte> save = saveOf({1, 2, 3});
  const EntryOffsets offsets = offsetsOfFirstEntry(save);

  for (size_t size = 0; size < save.size(); ++size) {
    CAPTURE(size);

    const bool insideCppResources = size >= offsets.entryCount && size < offsets.end;

    checkRefused(std::span(save).first(size), insideCppResources ? "ends inside the C++ resources" : "truncated");
  }
}

TEST_CASE("a count or a size of the C++ resources past the end of the save is refused") {
  const std::vector<std::byte> save = saveOf({1, 2, 3});
  const EntryOffsets offsets = offsetsOfFirstEntry(save);

  for (const size_t offset : {offsets.entryCount, offsets.nameSize, offsets.byteCount}) {
    for (const uint32_t number : {static_cast<uint32_t>(save.size()), UINT32_MAX}) {
      CAPTURE(offset);
      CAPTURE(number);

      checkRefused(withNumberAt(save, offset, number), "ends inside the C++ resources");
    }
  }
}

TEST_CASE("a C++ resource listed twice refuses the save") {
  const std::vector<std::byte> save = saveOf({1, 2, 3});
  const EntryOffsets offsets = offsetsOfFirstEntry(save);
  const auto entryBegin = save.begin() + static_cast<std::ptrdiff_t>(offsets.entryCount + sizeof(uint32_t));
  const auto entryEnd = save.begin() + static_cast<std::ptrdiff_t>(offsets.end);
  std::vector<std::byte> twice = withNumberAt(save, offsets.entryCount, 2);

  twice.insert(twice.begin() + static_cast<std::ptrdiff_t>(offsets.end), entryBegin, entryEnd);

  checkRefused(twice, "saved_resources::Journal twice");
}
