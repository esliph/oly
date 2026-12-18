#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "oly/app/detail/save_format.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/app/save.hpp"
#include "oly/assets/handle.hpp"
#include "oly/assets/loader.hpp"
#include "oly/assets/memory_source.hpp"
#include "oly/assets/server.hpp"
#include "oly/core/stable_id.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "schema.generated.hpp"

namespace game {
  struct Text {
    std::string value;
  };
}

namespace {
  using game::Text;
  using oly::app::LoadReport;
  using oly::assets::Handle;
  using oly::assets::LoadState;
  using oly::ecs::Entity;

  std::vector<std::byte> bytesOf(std::string_view text) {
    std::vector<std::byte> bytes;

    for (const char character : text) {
      bytes.push_back(static_cast<std::byte>(character));
    }

    return bytes;
  }

  // A text that starts with '@' names the path of a dependency.
  std::expected<void, std::string> loadText(oly::assets::LoadContext& context, Text& asset) {
    const auto bytes = context.readAll();

    if (!bytes) {
      return std::unexpected(bytes.error());
    }

    for (const std::byte byte : *bytes) {
      asset.value.push_back(static_cast<char>(byte));
    }

    if (!asset.value.empty() && asset.value.front() == '@') {
      context.dependOn<Text>(std::string_view(asset.value).substr(1));
    }

    return {};
  }

  struct SavedAssetsFixture {
    oly::ecs::World world;
    oly::app::Engine engine;
    oly::assets::MemorySource* source = nullptr;

    explicit SavedAssetsFixture(bool withFiles = true)
      : engine(world, oly::app::EngineConfig{.deterministicAssets = true}) {
      oly::app::setUpGame(engine);
      auto memory = std::make_unique<oly::assets::MemorySource>();
      source = memory.get();
      engine.provideService<oly::assets::AssetSource>("memory", std::move(memory));
      engine.chooseService<oly::assets::AssetSource>("memory");
      engine.assets().registerLoader<Text>(".txt", loadText);

      if (withFiles) {
        source->write("a.txt", bytesOf("alpha"));
        source->write("b.txt", bytesOf("beta"));
        source->write("parent.txt", bytesOf("@a.txt"));
      }
    }

    oly::assets::AssetServer& server() {
      return engine.assets();
    }

    Handle<Text> loadReady(std::string_view path) {
      const Handle<Text> handle = server().load<Text>(path);
      server().waitForLoads();

      return handle;
    }

    Entity spawnHolder(Handle<Text> handle) {
      return world.spawn(game::Holder{handle});
    }
  };

  void checkWorld(oly::ecs::World& world) {
    const auto invariants = oly::ecs::checkInvariants(world);
    CHECK_MESSAGE(invariants.has_value(), invariants.error_or(""));
  }

  bool startsWithAny(const std::vector<std::string>& list, const std::string& prefix) {
    return std::any_of(list.begin(), list.end(), [&prefix](const std::string& item) { return item.rfind(prefix, 0) == 0; });
  }

  // Every u64 equal to `from`, anywhere in the save, becomes `to`.
  void replaceStableId(std::vector<std::byte>& bytes, oly::core::StableId from, oly::core::StableId to) {
    for (size_t position = 0; position + sizeof from <= bytes.size(); ++position) {
      if (std::memcmp(bytes.data() + position, &from, sizeof from) == 0) {
        std::memcpy(bytes.data() + position, &to, sizeof to);
      }
    }
  }

  // Where the asset type of the saved entry of `path` sits: just before its path, a u32 length and the characters.
  size_t assetTypeOffset(const std::vector<std::byte>& bytes, std::string_view path) {
    std::vector<std::byte> entry(sizeof(uint32_t));
    const uint32_t length = static_cast<uint32_t>(path.size());
    std::memcpy(entry.data(), &length, sizeof length);
    const std::vector<std::byte> characters = bytesOf(path);
    entry.insert(entry.end(), characters.begin(), characters.end());
    const auto found = std::search(bytes.begin(), bytes.end(), entry.begin(), entry.end());
    REQUIRE(found != bytes.end());

    return static_cast<size_t>(found - bytes.begin()) - sizeof(oly::core::StableId);
  }

  void setAssetType(std::vector<std::byte>& bytes, std::string_view path, oly::core::StableId type) {
    std::memcpy(bytes.data() + assetTypeOffset(bytes, path), &type, sizeof type);
  }

  void renameAsset(std::vector<std::byte>& bytes, std::string_view path, std::string_view renamed) {
    REQUIRE(path.size() == renamed.size());
    std::memcpy(bytes.data() + assetTypeOffset(bytes, path) + sizeof(oly::core::StableId) + sizeof(uint32_t), renamed.data(), renamed.size());
  }

  // The smallest save a build reads: no type, no entity, the empty archetype only.
  std::vector<std::byte> emptySave(uint32_t version) {
    oly::app::detail::ByteWriter writer;
    writer.raw(oly::app::detail::SaveMagic, sizeof oly::app::detail::SaveMagic);
    writer.u32(version);
    writer.u32(0);
    writer.u32(0);
    writer.u32(0);
    const std::vector<std::byte> clock(sizeof(oly::app::Clock), std::byte{0});
    writer.raw(clock.data(), clock.size());
    writer.u32(0);

    if (version >= 3) {
      writer.u32(0);
    }

    writer.u32(0);
    writer.u64(0);
    writer.u32(0);
    writer.u32(1);
    writer.u32(0);
    writer.u64(0);
    writer.u32(0);
    writer.u32(0);

    return writer.take();
  }
}

TEST_CASE("a handle field survives save and restore with its lease count") {
  SavedAssetsFixture original;
  const Entity holder = original.spawnHolder(original.loadReady("a.txt"));
  original.loadReady("a.txt");
  const std::vector<std::byte> bytes = original.engine.save();

  SavedAssetsFixture restored;
  const LoadReport report = restored.engine.restore(bytes);

  const Handle<Text> handle = restored.world.get<game::Holder>(holder).text;
  REQUIRE(report.loaded());
  CHECK(report.failedAssets.empty());
  CHECK(restored.server().state(handle.untyped) == LoadState::Loaded);
  CHECK(restored.server().leaseCount(handle.untyped) == 2);
  CHECK(restored.server().path(handle.untyped) == "a.txt");
  CHECK(restored.world.resource<oly::assets::Assets<Text>>().get(handle)->value == "alpha");
  checkWorld(restored.world);
}

TEST_CASE("a null handle stays null and a stale one is restored null") {
  SavedAssetsFixture original;
  const Entity empty = original.spawnHolder(Handle<Text>{});
  const Handle<Text> released = original.loadReady("b.txt");
  const Entity stale = original.spawnHolder(released);
  original.server().release(released.untyped);
  original.server().waitForLoads();
  const std::vector<std::byte> bytes = original.engine.save();

  SavedAssetsFixture restored;
  const LoadReport report = restored.engine.restore(bytes);

  REQUIRE(report.loaded());
  CHECK(restored.world.get<game::Holder>(empty).text.isNull());
  CHECK(restored.world.get<game::Holder>(stale).text.isNull());
  CHECK(restored.server().liveAssetCount() == 0);
  checkWorld(restored.world);
}

TEST_CASE("a handle inside a nested struct, an array element and a resource is rewritten") {
  SavedAssetsFixture original;
  const Handle<Text> alpha = original.loadReady("a.txt");
  const Handle<Text> beta = original.loadReady("b.txt");
  game::Shelf shelf{};
  shelf.slots[0].text = alpha;
  shelf.slots[1].text = beta;
  const Entity entity = original.world.spawn(shelf);
  original.world.insertResource(game::Library{beta});
  const std::vector<std::byte> bytes = original.engine.save();

  SavedAssetsFixture restored;
  const LoadReport report = restored.engine.restore(bytes);

  REQUIRE(report.loaded());
  const game::Shelf& restoredShelf = restored.world.get<game::Shelf>(entity);
  const Handle<Text> library = restored.world.resource<game::Library>().text;
  CHECK(restored.server().path(restoredShelf.slots[0].text.untyped) == "a.txt");
  CHECK(restored.server().path(restoredShelf.slots[1].text.untyped) == "b.txt");
  CHECK(library == restoredShelf.slots[1].text);
  CHECK(restored.server().state(library.untyped) == LoadState::Loaded);
  checkWorld(restored.world);
}

TEST_CASE("a save whose file is missing on restore loads and reports the path") {
  SavedAssetsFixture original;
  const Entity holder = original.spawnHolder(original.loadReady("a.txt"));
  const std::vector<std::byte> bytes = original.engine.save();

  SavedAssetsFixture restored(false);
  const LoadReport report = restored.engine.restore(bytes);

  const Handle<Text> handle = restored.world.get<game::Holder>(holder).text;
  REQUIRE(report.loaded());
  REQUIRE(report.failedAssets.size() == 1);
  CHECK(startsWithAny(report.failedAssets, "a.txt: "));
  CHECK(restored.server().state(handle.untyped) == LoadState::Failed);
  checkWorld(restored.world);
}

TEST_CASE("a version 2 save still restores, and a version 3 one reads its assets") {
  SavedAssetsFixture versionTwo;
  SavedAssetsFixture versionThree;

  const LoadReport fromVersionTwo = versionTwo.engine.restore(emptySave(2));
  const LoadReport fromVersionThree = versionThree.engine.restore(emptySave(3));

  CHECK_MESSAGE(fromVersionTwo.loaded(), fromVersionTwo.refusal);
  CHECK_MESSAGE(fromVersionThree.loaded(), fromVersionThree.refusal);
  CHECK(versionTwo.server().liveAssetCount() == 0);
  checkWorld(versionTwo.world);
}

TEST_CASE("a field whose asset type changed refuses the load before any asset loads") {
  SavedAssetsFixture original;
  original.spawnHolder(original.loadReady("a.txt"));
  std::vector<std::byte> bytes = original.engine.save();
  replaceStableId(bytes, oly::core::stableIdOf("game::Text"), oly::core::stableIdOf("game::Note"));

  SavedAssetsFixture restored;
  const LoadReport report = restored.engine.restore(bytes);

  CHECK_FALSE(report.loaded());
  CHECK_MESSAGE(report.refusal.find("changed its type") != std::string::npos, report.refusal);
  CHECK(restored.server().liveAssetCount() == 0);
  CHECK(restored.world.slotCount() == 0);
}

TEST_CASE("a saved handle that names no asset of the save refuses the load") {
  SavedAssetsFixture original;
  original.world.spawn(game::Holder{Handle<Text>{oly::assets::UntypedHandle{7, 7}}});
  std::vector<std::byte> bytes = original.engine.save();
  const uint32_t missingIndex = 5;
  const std::vector<std::byte> tail(bytes.end() - static_cast<std::ptrdiff_t>(sizeof(oly::assets::UntypedHandle)), bytes.end());
  std::memcpy(bytes.data() + bytes.size() - sizeof(oly::assets::UntypedHandle), &missingIndex, sizeof missingIndex);
  REQUIRE(tail == std::vector<std::byte>(sizeof(oly::assets::UntypedHandle), std::byte{0}));

  SavedAssetsFixture restored;
  const LoadReport report = restored.engine.restore(bytes);

  CHECK_FALSE(report.loaded());
  CHECK_MESSAGE(report.refusal.find("handle") != std::string::npos, report.refusal);
  CHECK(restored.world.slotCount() == 0);
}

TEST_CASE("a restored parent shares the restored handle of its dependency with the same counts") {
  SavedAssetsFixture original;
  const Handle<Text> parent = original.loadReady("parent.txt");
  const Handle<Text> dependency = original.server().dependency<Text>(parent, 0);
  const Entity parentHolder = original.spawnHolder(parent);
  const Entity dependencyHolder = original.spawnHolder(dependency);
  const std::vector<std::byte> bytes = original.engine.save();

  SavedAssetsFixture restored;
  const LoadReport report = restored.engine.restore(bytes);

  REQUIRE(report.loaded());
  const Handle<Text> restoredParent = restored.world.get<game::Holder>(parentHolder).text;
  const Handle<Text> restoredDependency = restored.world.get<game::Holder>(dependencyHolder).text;
  CHECK(restored.server().dependency<Text>(restoredParent, 0) == restoredDependency);
  CHECK(restored.server().stateWithDependencies(restoredParent.untyped) == LoadState::Loaded);
  CHECK(restored.server().leaseCount(restoredParent.untyped) == original.server().leaseCount(parent.untyped));
  CHECK(restored.server().leaseCount(restoredDependency.untyped) == original.server().leaseCount(dependency.untyped));
  CHECK(restored.server().liveAssetCount() == original.server().liveAssetCount());
  checkWorld(restored.world);
}

TEST_CASE("saving a restored world with handles gives the same bytes") {
  SavedAssetsFixture original;
  original.loadReady("b.txt");
  const Handle<Text> parent = original.loadReady("parent.txt");
  original.spawnHolder(parent);
  original.spawnHolder(original.server().dependency<Text>(parent, 0));
  original.world.insertResource(game::Library{parent});
  const std::vector<std::byte> bytes = original.engine.save();

  SavedAssetsFixture restored;
  REQUIRE(restored.engine.restore(bytes).loaded());

  CHECK(restored.engine.save() == bytes);
  checkWorld(restored.world);
}

TEST_CASE("a saved handle that names an asset of another type refuses the load before any asset loads") {
  SavedAssetsFixture original;
  original.spawnHolder(original.loadReady("a.txt"));
  std::vector<std::byte> bytes = original.engine.save();
  setAssetType(bytes, "a.txt", oly::core::stableIdOf("game::Note"));

  SavedAssetsFixture restored;
  const LoadReport report = restored.engine.restore(bytes);

  CHECK_FALSE(report.loaded());
  CHECK_MESSAGE(report.refusal.find("game::Holder.text") != std::string::npos, report.refusal);
  CHECK_MESSAGE(report.refusal.find("another asset type") != std::string::npos, report.refusal);
  CHECK(restored.server().liveAssetCount() == 0);
  CHECK(restored.world.slotCount() == 0);
}

TEST_CASE("a saved asset path that leaves the asset root refuses the load, absolute or through ..") {
  SavedAssetsFixture original;
  original.loadReady("a.txt");
  const std::vector<std::byte> bytes = original.engine.save();
  std::vector<std::byte> absolute = bytes;
  std::vector<std::byte> climbing = bytes;
  renameAsset(absolute, "a.txt", "/a.tx");
  renameAsset(climbing, "a.txt", "../ab");

  SavedAssetsFixture fromAbsolute;
  SavedAssetsFixture fromClimbing;
  const LoadReport absoluteReport = fromAbsolute.engine.restore(absolute);
  const LoadReport climbingReport = fromClimbing.engine.restore(climbing);

  CHECK_FALSE(absoluteReport.loaded());
  CHECK_MESSAGE(absoluteReport.refusal.find("the save names the asset path /a.tx, which leaves the asset root") != std::string::npos, absoluteReport.refusal);
  CHECK_FALSE(climbingReport.loaded());
  CHECK_MESSAGE(climbingReport.refusal.find("../ab") != std::string::npos, climbingReport.refusal);
  CHECK(fromAbsolute.server().liveAssetCount() == 0);
  CHECK(fromClimbing.server().liveAssetCount() == 0);
}

TEST_CASE("a saved asset this build cannot load is reported by cause: its asset type, or its extension") {
  SavedAssetsFixture original;
  original.loadReady("a.txt");
  original.loadReady("b.txt");
  std::vector<std::byte> bytes = original.engine.save();
  setAssetType(bytes, "a.txt", oly::core::stableIdOf("game::Note"));
  renameAsset(bytes, "b.txt", "b.png");

  SavedAssetsFixture restored;
  const LoadReport report = restored.engine.restore(bytes);

  REQUIRE(report.loaded());
  REQUIRE(report.failedAssets.size() == 2);
  CHECK(report.failedAssets[0] == "a.txt: this build has no loader for its asset type");
  CHECK_MESSAGE(report.failedAssets[1].rfind("b.png: this build has no loader for the extension \".png\"", 0) == 0, report.failedAssets[1]);
  CHECK(restored.server().liveAssetCount() == 0);
  checkWorld(restored.world);
}
