#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/assets/handle.hpp"
#include "oly/assets/loader.hpp"
#include "oly/assets/memory_source.hpp"
#include "oly/assets/server.hpp"
#include "oly/assets/source.hpp"
#include "oly/core/identity.hpp"
#include "oly/core/reflection.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/ecs/entity.hpp"
#include "oly/inspector/plugin.hpp"

#define CHECK_INVARIANTS(world)                                       \
  do {                                                                \
    const auto invariants_ = oly::ecs::checkInvariants(world);        \
    CHECK_MESSAGE(invariants_.has_value(), invariants_.error_or("")); \
  } while (0)

// The types and the reflection table that oly-schema would generate from this schema, written by hand because a plugin test
// cannot be a game:
//   enum Mood { calm, angry, bored }
//   struct Slot { item: u16, count: u8 }
//   component Inventory { slots: [Slot; 4], mood: Mood, serial: u64, owner: entity, weight: f32, depth: i8 }
//   component Marker { value: i32 }
//   tag Sealed
//   resource Ledger { total: u64, last: Slot }
namespace tests {

  enum class Mood : uint8_t { calm,
                              angry,
                              bored };

  struct Slot {
    uint16_t item;
    uint8_t count;
  };

  struct Inventory {
    Slot slots[4];
    Mood mood;
    uint64_t serial;
    oly::ecs::Entity owner;
    float weight;
    int8_t depth;
  };

  struct Marker {
    int32_t value;
  };

  struct Sealed {};

  struct Ledger {
    uint64_t total;
    Slot last;
  };

  struct Damaged {
    uint8_t lost;
    uint8_t ghost[2];
    uint8_t ghosts[4];
    uint64_t wide[2];
    int32_t kept;
  };

  struct Text {
    std::string value;
  };

  struct Sprite {
    oly::assets::Handle<Text> image;
    oly::assets::Handle<Text> frames[2];
  };

}

namespace oly::core {

  template <>
  struct Identity<tests::Inventory> {
    static constexpr std::string_view qualifiedName = "tests::Inventory";
  };

  template <>
  struct Identity<tests::Marker> {
    static constexpr std::string_view qualifiedName = "tests::Marker";
  };

  template <>
  struct Identity<tests::Sealed> {
    static constexpr std::string_view qualifiedName = "tests::Sealed";
  };

  template <>
  struct Identity<tests::Ledger> {
    static constexpr std::string_view qualifiedName = "tests::Ledger";
  };

  template <>
  struct Identity<tests::Damaged> {
    static constexpr std::string_view qualifiedName = "tests::Damaged";
  };

  template <>
  struct Identity<tests::Text> {
    static constexpr std::string_view qualifiedName = "tests::Text";
  };

  template <>
  struct Identity<tests::Sprite> {
    static constexpr std::string_view qualifiedName = "tests::Sprite";
  };

}

namespace {

  using oly::core::DescriptorKind;
  using oly::core::FieldDescriptor;
  using oly::core::NoStableId;
  using oly::core::stableIdOf;
  using oly::core::TypeDescriptor;

  constexpr std::string_view moodValues[] = {"calm", "angry", "bored"};

  constexpr FieldDescriptor slotFields[] = {
    {"item", oly::core::FieldType::U16, offsetof(tests::Slot, item), 0, NoStableId},
    {"count", oly::core::FieldType::U8, offsetof(tests::Slot, count), 0, NoStableId},
  };

  constexpr FieldDescriptor inventoryFields[] = {
    {"slots", oly::core::FieldType::Struct, offsetof(tests::Inventory, slots), 4, stableIdOf("tests::Slot")},
    {"mood", oly::core::FieldType::Enum, offsetof(tests::Inventory, mood), 0, stableIdOf("tests::Mood")},
    {"serial", oly::core::FieldType::U64, offsetof(tests::Inventory, serial), 0, NoStableId},
    {"owner", oly::core::FieldType::Entity, offsetof(tests::Inventory, owner), 0, NoStableId},
    {"weight", oly::core::FieldType::F32, offsetof(tests::Inventory, weight), 0, NoStableId},
    {"depth", oly::core::FieldType::I8, offsetof(tests::Inventory, depth), 0, NoStableId},
  };

  constexpr FieldDescriptor markerFields[] = {
    {"value", oly::core::FieldType::I32, offsetof(tests::Marker, value), 0, NoStableId},
  };

  constexpr FieldDescriptor ledgerFields[] = {
    {"total", oly::core::FieldType::U64, offsetof(tests::Ledger, total), 0, NoStableId},
    {"last", oly::core::FieldType::Struct, offsetof(tests::Ledger, last), 0, stableIdOf("tests::Slot")},
  };

  constexpr TypeDescriptor reflectionTable[] = {
    {"tests::Mood", stableIdOf("tests::Mood"), DescriptorKind::Enum, sizeof(tests::Mood), alignof(tests::Mood), false, {}, moodValues},
    {"tests::Slot", stableIdOf("tests::Slot"), DescriptorKind::Struct, sizeof(tests::Slot), alignof(tests::Slot), true, slotFields, {}},
    {"tests::Inventory", stableIdOf("tests::Inventory"), DescriptorKind::Component, sizeof(tests::Inventory), alignof(tests::Inventory), true, inventoryFields, {}},
    {"tests::Marker", stableIdOf("tests::Marker"), DescriptorKind::Component, sizeof(tests::Marker), alignof(tests::Marker), false, markerFields, {}},
    {"tests::Sealed", stableIdOf("tests::Sealed"), DescriptorKind::Tag, 0, 1, false, {}, {}},
    {"tests::Ledger", stableIdOf("tests::Ledger"), DescriptorKind::Resource, sizeof(tests::Ledger), alignof(tests::Ledger), true, ledgerFields, {}},
  };

  // A table oly-schema never generates, which only a hand-written declareReflection can pass: tests::Lost and tests::Ghost
  // are missing from it, and tests::Huge is an enum wider than 8 bytes.
  constexpr std::string_view hugeValues[] = {"small", "large"};

  constexpr FieldDescriptor damagedFields[] = {
    {"lost", oly::core::FieldType::Enum, offsetof(tests::Damaged, lost), 0, stableIdOf("tests::Lost")},
    {"ghost", oly::core::FieldType::Struct, offsetof(tests::Damaged, ghost), 0, stableIdOf("tests::Ghost")},
    {"ghosts", oly::core::FieldType::Struct, offsetof(tests::Damaged, ghosts), 2, stableIdOf("tests::Ghost")},
    {"wide", oly::core::FieldType::Enum, offsetof(tests::Damaged, wide), 0, stableIdOf("tests::Huge")},
    {"kept", oly::core::FieldType::I32, offsetof(tests::Damaged, kept), 0, NoStableId},
  };

  constexpr TypeDescriptor damagedTable[] = {
    {"tests::Huge", stableIdOf("tests::Huge"), DescriptorKind::Enum, sizeof(uint64_t[2]), alignof(uint64_t), false, {}, hugeValues},
    {"tests::Damaged", stableIdOf("tests::Damaged"), DescriptorKind::Component, sizeof(tests::Damaged), alignof(tests::Damaged), true, damagedFields, {}},
  };

  // asset Text
  // component Sprite { image: handle<Text>, frames: [handle<Text>; 2] }
  constexpr FieldDescriptor spriteFields[] = {
    {"image", oly::core::FieldType::Handle, offsetof(tests::Sprite, image), 0, stableIdOf("tests::Text")},
    {"frames", oly::core::FieldType::Handle, offsetof(tests::Sprite, frames), 2, stableIdOf("tests::Text")},
  };

  constexpr TypeDescriptor spriteTable[] = {
    {"tests::Text", stableIdOf("tests::Text"), DescriptorKind::Asset, 0, 1, false, {}, {}},
    {"tests::Sprite", stableIdOf("tests::Sprite"), DescriptorKind::Component, sizeof(tests::Sprite), alignof(tests::Sprite), false, spriteFields, {}},
  };

  using oly::app::Engine;
  using oly::assets::Handle;
  using oly::core::FieldType;
  using oly::ecs::Entity;
  using oly::ecs::World;
  using oly::inspector::FieldRow;
  using oly::inspector::Listing;
  using oly::inspector::RowKind;
  using oly::inspector::WriteError;

  struct Plain {
    int x;
  };

  struct Settings {
    int a;
  };

  struct Rig {
    World world;
    Engine engine{world};

    explicit Rig(std::span<const TypeDescriptor> table = reflectionTable) {
      engine.declareReflection(table);
      engine.installPlugin<oly::inspector::Plugin>();
    }

    oly::inspector::Plugin& inspector() {
      return engine.plugin<oly::inspector::Plugin>();
    }
  };

  const FieldRow* rowAt(const std::vector<FieldRow>& rows, std::string_view path) {
    const auto found = std::ranges::find_if(rows, [path](const FieldRow& row) { return row.path == path; });

    return found == rows.end() ? nullptr : &*found;
  }

  std::string entityText(Entity entity) {
    return std::to_string(entity.index) + ":" + std::to_string(entity.generation);
  }

  const oly::inspector::ArchetypeSummary* archetypeOf(const Listing& listing, std::vector<std::string_view> components) {
    std::ranges::sort(components);

    for (const oly::inspector::ArchetypeSummary& archetype : listing.archetypes) {
      std::vector<std::string_view> names = archetype.components;
      std::ranges::sort(names);

      if (names == components) {
        return &archetype;
      }
    }

    return nullptr;
  }

  std::expected<void, std::string> loadText(oly::assets::LoadContext& context, tests::Text& asset) {
    const auto bytes = context.readAll();

    if (!bytes) {
      return std::unexpected(bytes.error());
    }

    for (const std::byte byte : *bytes) {
      asset.value.push_back(static_cast<char>(byte));
    }

    return {};
  }

  // Serves "a.txt" and "b.txt" from memory and loads them as tests::Text.
  void serveTexts(Engine& engine) {
    auto source = std::make_unique<oly::assets::MemorySource>();
    source->write("a.txt", {std::byte{'a'}});
    source->write("b.txt", {std::byte{'b'}});
    engine.provideService<oly::assets::AssetSource>("memory", std::move(source));
    engine.chooseService<oly::assets::AssetSource>("memory");
    engine.assets().registerLoader<tests::Text>(".txt", loadText);
  }

  template <class Component>
  std::vector<std::byte> bytesOf(const Component& component) {
    std::vector<std::byte> bytes(sizeof(Component));
    std::memcpy(bytes.data(), &component, sizeof(Component));

    return bytes;
  }

}

TEST_CASE("a write changes a nested struct field, an array element, an enum and a u64 through the reflection table") {
  Rig rig;
  const Entity entity = rig.world.spawn(tests::Inventory{}, tests::Marker{7});

  CHECK_INVARIANTS(rig.world);

  oly::inspector::Plugin& inspector = rig.engine.plugin<oly::inspector::Plugin>();

  const WriteError count = inspector.write(entity, "tests::Inventory.slots[3].count", "9");
  const WriteError item = inspector.write(entity, "tests::Inventory.slots[0].item", "65535");
  const WriteError mood = inspector.write(entity, "tests::Inventory.mood", "bored");
  const WriteError serial = inspector.write(entity, "tests::Inventory.serial", "18446744073709551615");

  CHECK(count == WriteError::None);
  CHECK(item == WriteError::None);
  CHECK(mood == WriteError::None);
  CHECK(serial == WriteError::None);

  const tests::Inventory& inventory = rig.world.get<tests::Inventory>(entity);

  CHECK(inventory.slots[3].count == 9);
  CHECK(inventory.slots[0].item == 65535);
  CHECK(inventory.mood == tests::Mood::bored);
  CHECK(inventory.serial == UINT64_MAX);

  CHECK(rig.world.get<tests::Marker>(entity).value == 7);
}

TEST_CASE("a write through the inspector marks the component, and listing the rows does not") {
  Rig rig;
  const Entity entity = rig.world.spawn(tests::Inventory{}, tests::Marker{7});

  rig.world.advanceChangeTick(1);

  const std::vector<FieldRow> rows = rig.inspector().componentRows(entity);

  CHECK_FALSE(rows.empty());

  CHECK(rig.world.changeTickOf<tests::Marker>(entity) == 1);
  CHECK(rig.world.changeTickOf<tests::Inventory>(entity) == 1);

  const WriteError result = rig.inspector().write(entity, "tests::Marker.value", "9");

  CHECK(result == WriteError::None);

  CHECK(rig.world.changeTickOf<tests::Marker>(entity) == 2);
  CHECK(rig.world.changeTickOf<tests::Inventory>(entity) == 1);

  CHECK_INVARIANTS(rig.world);
}

TEST_CASE("list names every archetype with its row count in creation order") {
  Rig rig;
  std::vector<Entity> inventories;

  for (int index = 0; index < 3; ++index) {
    inventories.push_back(rig.world.spawn(tests::Inventory{}));
  }

  for (int index = 0; index < 2; ++index) {
    rig.world.add(rig.world.spawn(tests::Inventory{}), tests::Sealed{});
  }

  rig.world.spawn(tests::Marker{1});
  rig.world.destroy(inventories[0]);

  CHECK_INVARIANTS(rig.world);

  const Listing listing = rig.inspector().list();

  const auto* plain = archetypeOf(listing, {"tests::Inventory"});
  const auto* sealed = archetypeOf(listing, {"tests::Inventory", "tests::Sealed"});
  const auto* marker = archetypeOf(listing, {"tests::Marker"});

  REQUIRE(plain != nullptr);
  REQUIRE(sealed != nullptr);
  REQUIRE(marker != nullptr);

  CHECK(plain->rowCount == 2);
  CHECK(sealed->rowCount == 2);
  CHECK(marker->rowCount == 1);

  uint32_t rows = 0;

  for (const oly::inspector::ArchetypeSummary& archetype : listing.archetypes) {
    rows += archetype.rowCount;
  }

  CHECK(rows == 5);

  CHECK(listing.archetypes[0].components.empty());
  CHECK(listing.archetypes[0].rowCount == 0);
}

TEST_CASE("list names only the inserted reflected resources") {
  Rig rig;
  rig.world.insertResource(Settings{1});

  CHECK(rig.inspector().list().resources.empty());

  rig.world.insertResource(tests::Ledger{});

  const Listing listing = rig.inspector().list();

  REQUIRE(listing.resources.size() == 1);
  CHECK(listing.resources[0]->qualifiedName == "tests::Ledger");
}

TEST_CASE("page returns the entities of an archetype in row order, clipped") {
  Rig rig;
  std::vector<Entity> spawned;

  for (int index = 0; index < 3; ++index) {
    spawned.push_back(rig.world.spawn(tests::Marker{index}));
  }

  CHECK_INVARIANTS(rig.world);

  const Listing listing = rig.inspector().list();
  const auto* archetype = archetypeOf(listing, {"tests::Marker"});

  REQUIRE(archetype != nullptr);

  const oly::inspector::Page tail = rig.inspector().page(*archetype, 1, 10);

  CHECK_FALSE(tail.stale);
  REQUIRE(tail.entities.size() == 2);
  CHECK(tail.entities[0] == spawned[1]);
  CHECK(tail.entities[1] == spawned[2]);

  CHECK(rig.inspector().page(*archetype, 3, 10).entities.empty());
  CHECK_FALSE(rig.inspector().page(*archetype, 3, 10).stale);

  CHECK(rig.inspector().page({9999, {"tests::Marker"}, 3}, 0, 10).stale);
}

TEST_CASE("a page after a removal is stale") {
  Rig rig;
  const Entity entity = rig.world.spawn(tests::Marker{1});
  const Listing listing = rig.inspector().list();
  const auto* archetype = archetypeOf(listing, {"tests::Marker"});

  REQUIRE(archetype != nullptr);

  rig.world.destroy(entity);
  rig.world.collectArchetypes(1);

  CHECK_INVARIANTS(rig.world);

  const oly::inspector::Page page = rig.inspector().page(*archetype, 0, 10);

  CHECK(page.stale);
  CHECK(page.entities.empty());
}

TEST_CASE("a page after an id reuse is stale") {
  Rig rig;
  const Entity entity = rig.world.spawn(tests::Marker{1});
  const Listing listing = rig.inspector().list();
  const auto* archetype = archetypeOf(listing, {"tests::Marker"});

  REQUIRE(archetype != nullptr);

  rig.world.destroy(entity);
  rig.world.collectArchetypes(1);
  rig.world.spawn(tests::Sealed{});

  const Listing relisted = rig.inspector().list();
  const auto* reused = archetypeOf(relisted, {"tests::Sealed"});

  REQUIRE(reused != nullptr);
  CHECK(reused->id == archetype->id);

  CHECK_INVARIANTS(rig.world);

  const oly::inspector::Page page = rig.inspector().page(*archetype, 0, 10);

  CHECK(page.stale);
  CHECK(page.entities.empty());
}

TEST_CASE("componentRows flattens a component into rows") {
  Rig rig;
  const Entity other = rig.world.spawn(tests::Marker{1});

  tests::Inventory inventory{};
  inventory.slots[2].count = 7;
  inventory.mood = tests::Mood::angry;
  inventory.owner = other;
  inventory.weight = 1.5f;

  const Entity entity = rig.world.spawn(inventory);

  rig.world.add(entity, tests::Sealed{});
  rig.world.add(entity, Plain{3});

  CHECK_INVARIANTS(rig.world);

  const std::vector<FieldRow> rows = rig.inspector().componentRows(entity);

  const FieldRow* type = rowAt(rows, "tests::Inventory");
  const FieldRow* slots = rowAt(rows, "tests::Inventory.slots");
  const FieldRow* slot = rowAt(rows, "tests::Inventory.slots[2]");
  const FieldRow* count = rowAt(rows, "tests::Inventory.slots[2].count");
  const FieldRow* mood = rowAt(rows, "tests::Inventory.mood");
  const FieldRow* owner = rowAt(rows, "tests::Inventory.owner");
  const FieldRow* weight = rowAt(rows, "tests::Inventory.weight");
  const FieldRow* sealed = rowAt(rows, "tests::Sealed");

  REQUIRE(type != nullptr);
  REQUIRE(slots != nullptr);
  REQUIRE(slot != nullptr);
  REQUIRE(count != nullptr);
  REQUIRE(mood != nullptr);
  REQUIRE(owner != nullptr);
  REQUIRE(weight != nullptr);
  REQUIRE(sealed != nullptr);

  CHECK((type->depth == 0 && type->kind == RowKind::Type));
  CHECK((slots->depth == 1 && slots->kind == RowKind::Array));
  CHECK((slot->depth == 2 && slot->kind == RowKind::Struct));
  CHECK((count->depth == 3 && count->kind == RowKind::Value && count->text == "7" && count->writable));

  CHECK((mood->depth == 1 && mood->kind == RowKind::Value && mood->text == "angry"));
  REQUIRE(mood->valueType != nullptr);
  CHECK(mood->valueType->qualifiedName == "tests::Mood");

  CHECK(owner->text == entityText(other));
  CHECK_FALSE(owner->writable);

  CHECK(weight->text == "1.5");

  CHECK((sealed->depth == 0 && sealed->kind == RowKind::Type));

  const size_t sealedIndex = static_cast<size_t>(sealed - rows.data());

  CHECK((sealedIndex + 1 == rows.size() || rows[sealedIndex + 1].depth == 0));

  for (const FieldRow& row : rows) {
    CHECK_FALSE(row.path.starts_with("Plain"));
  }

  rig.world.destroy(entity);

  CHECK(rig.inspector().componentRows(entity).empty());
}

TEST_CASE("writeResource changes a field of an inserted resource") {
  Rig rig;

  CHECK(rig.inspector().writeResource("tests::Ledger.total", "1") == WriteError::UnknownPath);

  rig.world.insertResource(tests::Ledger{});

  CHECK(rig.inspector().writeResource("tests::Ledger.last.count", "200") == WriteError::None);
  CHECK(rig.world.resource<tests::Ledger>().last.count == 200);

  CHECK(!rig.inspector().resourceRows().empty());
}

TEST_CASE("a refused write names its reason and changes nothing") {
  struct Case {
    std::string path;
    std::string text;
    WriteError expected;
  };

  const Case cases[] = {
    {"tests::Nothing.x", "1", WriteError::UnknownPath},
    {"tests::Inventory.nothing", "1", WriteError::UnknownPath},
    {"tests::Inventory.slots[4].count", "1", WriteError::UnknownPath},
    {"tests::Inventory.slots[4294967296].count", "1", WriteError::UnknownPath},
    {"tests::Inventory.slots[].count", "1", WriteError::UnknownPath},
    {"tests::Inventory.slots[-0].count", "1", WriteError::UnknownPath},
    {"tests::Inventory.slots[2]", "1", WriteError::UnknownPath},
    {"tests::Marker.value", "1", WriteError::UnknownPath},
    {"tests::Sealed", "1", WriteError::UnknownPath},
    {"Plain.x", "1", WriteError::UnknownPath},
    {"tests::Inventory.slots[0].count", "256", WriteError::DoesNotFit},
    {"tests::Inventory.slots[0].item", "-1", WriteError::DoesNotFit},
    {"tests::Inventory.slots[0].count", "5 ", WriteError::DoesNotFit},
    {"tests::Inventory.slots[0].count", "", WriteError::DoesNotFit},
    {"tests::Inventory.serial", "18446744073709551616", WriteError::DoesNotFit},
    {"tests::Inventory.depth", "1.5", WriteError::DoesNotFit},
    {"tests::Inventory.depth", "-129", WriteError::DoesNotFit},
    {"tests::Inventory.weight", "nan", WriteError::DoesNotFit},
    {"tests::Inventory.weight", "inf", WriteError::DoesNotFit},
    {"tests::Inventory.weight", "1e39", WriteError::DoesNotFit},
    {"tests::Inventory.mood", "sleepy", WriteError::UnknownEnumValue},
    {"tests::Inventory.owner", "0:0", WriteError::EntityFieldIsReadOnly},
  };

  Rig rig;

  tests::Inventory inventory{};
  inventory.slots[0].count = 4;
  inventory.mood = tests::Mood::angry;

  const Entity entity = rig.world.spawn(inventory);

  rig.world.add(entity, Plain{1});

  CHECK_INVARIANTS(rig.world);

  for (const Case& refused : cases) {
    CAPTURE(refused.path);
    CAPTURE(refused.text);

    const std::vector<std::byte> before = bytesOf(rig.world.get<tests::Inventory>(entity));

    const WriteError result = rig.inspector().write(entity, refused.path, refused.text);

    CHECK(result == refused.expected);
    CHECK(bytesOf(rig.world.get<tests::Inventory>(entity)) == before);
  }

  rig.world.destroy(entity);

  CHECK(rig.inspector().write(entity, "tests::Inventory.serial", "1") == WriteError::DeadEntity);
}

TEST_CASE("a field whose type is missing from the table or is an enum wider than 8 bytes has no row") {
  Rig rig(damagedTable);
  const Entity entity = rig.world.spawn(tests::Damaged{1, {2, 3}, {4, 5, 6, 7}, {1, 0}, 42});

  CHECK_INVARIANTS(rig.world);

  const std::vector<FieldRow> rows = rig.inspector().componentRows(entity);

  REQUIRE(rows.size() == 2);
  CHECK((rows[0].path == "tests::Damaged" && rows[0].kind == RowKind::Type));
  CHECK((rows[1].path == "tests::Damaged.kept" && rows[1].text == "42"));
}

TEST_CASE("a write to a field whose type is missing from the table or is an enum wider than 8 bytes is an unknown path") {
  const std::string paths[] = {
    "tests::Damaged.lost",
    "tests::Damaged.ghost",
    "tests::Damaged.ghosts[1]",
    "tests::Damaged.wide",
  };

  Rig rig(damagedTable);
  const Entity entity = rig.world.spawn(tests::Damaged{1, {2, 3}, {4, 5, 6, 7}, {1, 0}, 42});

  CHECK_INVARIANTS(rig.world);

  for (const std::string& path : paths) {
    CAPTURE(path);

    const std::vector<std::byte> before = bytesOf(rig.world.get<tests::Damaged>(entity));

    const WriteError result = rig.inspector().write(entity, path, "large");

    CHECK(result == WriteError::UnknownPath);
    CHECK(bytesOf(rig.world.get<tests::Damaged>(entity)) == before);
  }
}

TEST_CASE("a handle field shows its asset's path and state, read only") {
  Rig rig(spriteTable);

  serveTexts(rig.engine);

  const Handle<tests::Text> image = rig.engine.assets().load<tests::Text>("a.txt");

  rig.engine.assets().waitForLoads();

  const Entity entity = rig.world.spawn(tests::Sprite{image, {}});

  CHECK_INVARIANTS(rig.world);

  const std::vector<FieldRow> rows = rig.inspector().componentRows(entity);

  const FieldRow* row = rowAt(rows, "tests::Sprite.image");

  REQUIRE(row != nullptr);

  CHECK((row->depth == 1 && row->kind == RowKind::Value && row->type == FieldType::Handle));
  CHECK(row->text == "a.txt (Loaded)");
  CHECK_FALSE(row->writable);

  REQUIRE(row->valueType != nullptr);
  CHECK(row->valueType->qualifiedName == "tests::Text");
}

TEST_CASE("a null handle shows null and a handle whose asset was freed shows stale") {
  Rig rig(spriteTable);

  serveTexts(rig.engine);

  const Handle<tests::Text> freed = rig.engine.assets().load<tests::Text>("b.txt");

  rig.engine.assets().waitForLoads();
  rig.engine.assets().release(freed.untyped);
  rig.engine.assets().update();

  REQUIRE(rig.engine.assets().path(freed.untyped).empty());

  const Entity entity = rig.world.spawn(tests::Sprite{{}, {{}, freed}});

  CHECK_INVARIANTS(rig.world);

  const std::vector<FieldRow> rows = rig.inspector().componentRows(entity);

  const FieldRow* image = rowAt(rows, "tests::Sprite.image");
  const FieldRow* frames = rowAt(rows, "tests::Sprite.frames");
  const FieldRow* nullFrame = rowAt(rows, "tests::Sprite.frames[0]");
  const FieldRow* staleFrame = rowAt(rows, "tests::Sprite.frames[1]");

  REQUIRE(image != nullptr);
  REQUIRE(frames != nullptr);
  REQUIRE(nullFrame != nullptr);
  REQUIRE(staleFrame != nullptr);

  CHECK(image->text == "null");

  CHECK(frames->kind == RowKind::Array);
  CHECK((nullFrame->depth == 2 && nullFrame->kind == RowKind::Value && nullFrame->text == "null"));
  CHECK((staleFrame->kind == RowKind::Value && staleFrame->text == "stale" && !staleFrame->writable));
}

TEST_CASE("a write to a handle field is an unknown path and changes nothing") {
  Rig rig(spriteTable);

  serveTexts(rig.engine);

  const Handle<tests::Text> image = rig.engine.assets().load<tests::Text>("a.txt");

  rig.engine.assets().waitForLoads();

  const Entity entity = rig.world.spawn(tests::Sprite{image, {image, {}}});

  CHECK_INVARIANTS(rig.world);

  const std::vector<std::byte> before = bytesOf(rig.world.get<tests::Sprite>(entity));

  const WriteError whole = rig.inspector().write(entity, "tests::Sprite.image", "b.txt");
  const WriteError element = rig.inspector().write(entity, "tests::Sprite.frames[1]", "0");

  CHECK(whole == WriteError::UnknownPath);
  CHECK(element == WriteError::UnknownPath);

  CHECK(bytesOf(rig.world.get<tests::Sprite>(entity)) == before);
}
