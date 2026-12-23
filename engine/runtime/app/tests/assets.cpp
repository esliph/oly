#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/assets/handle.hpp"
#include "oly/assets/loader.hpp"
#include "oly/assets/memory_source.hpp"
#include "oly/assets/server.hpp"
#include "oly/assets/source.hpp"
#include "oly/assets/store.hpp"

namespace {

  struct Text {
    // Loader threads construct a Text.
    static inline std::atomic<int> alive = 0;

    std::string value;

    Text() {
      ++alive;
    }

    Text(const Text& other)
      : value(other.value) {
      ++alive;
    }

    ~Text() {
      --alive;
    }
  };

}

template <>
struct oly::core::Identity<Text> {
  static constexpr std::string_view qualifiedName = "app_assets_test::Text";
};

namespace {

  using oly::app::Commands;
  using oly::app::Engine;
  using oly::app::EngineConfig;
  using oly::app::Lookup;
  using oly::app::Query;
  using oly::app::Res;
  using oly::app::StepInfo;
  using oly::app::Update;
  using oly::app::UpdateAfter;
  using oly::app::UpdateBefore;
  using oly::assets::AssetServer;
  using oly::assets::Handle;
  using oly::assets::LoadState;

  std::vector<std::byte> bytesOf(const std::string& text) {
    std::vector<std::byte> bytes;

    for (const char character : text) {
      bytes.push_back(static_cast<std::byte>(character));
    }

    return bytes;
  }

  std::expected<void, std::string> loadText(oly::assets::LoadContext& context, Text& asset) {
    const auto bytes = context.readAll();

    if (!bytes) {
      return std::unexpected(bytes.error());
    }

    for (const std::byte byte : *bytes) {
      asset.value.push_back(static_cast<char>(byte));
    }

    return {};
  }

  struct Probe {
    Handle<Text> handle;
    Handle<Text> second;
    std::vector<LoadState> states;
    uint32_t steps = 0;
  };

  struct Sprite {
    Handle<Text> text;
    uint32_t frame = 0;
  };

  struct Moved {
    uint32_t step = 0;
  };

#if defined(__EMSCRIPTEN__)
  // The web build has one thread.
  constexpr uint32_t ManyThreads = 1;
#else
  constexpr uint32_t ManyThreads = 8;
#endif

  EngineConfig deterministicConfig(uint32_t threadCount = 1) {
    return EngineConfig{.threadCount = threadCount, .deterministicAssets = true};
  }

  struct AssetEngineFixture {
    oly::ecs::World world;
    Engine engine;
    oly::assets::MemorySource* source = nullptr;
    double now = 0.0;
    bool started = false;

    explicit AssetEngineFixture(EngineConfig config = deterministicConfig())
      : engine(world, config) {
      auto memory = std::make_unique<oly::assets::MemorySource>();

      source = memory.get();
      engine.provideService<oly::assets::AssetSource>("memory", std::move(memory));
      engine.chooseService<oly::assets::AssetSource>("memory");

      engine.assets().registerLoader<Text>(".txt", loadText);
      world.insertResource(Probe{});
    }

    template <auto Function, class P>
    oly::app::SystemBuilder addSystem(P phase, std::string_view name) {
      return engine.addSystem<Function>(phase, name);
    }

    void runSteps(uint32_t count) {
      if (!started) {
        engine.frame(now);
        started = true;
      }

      for (uint32_t index = 0; index < count; ++index) {
        now += 1.0 / 60;
        engine.frame(now);
      }
    }

    Probe& probe() {
      return world.resource<Probe>();
    }

    std::vector<LoadState> recordedStates() {
      return probe().states;
    }
  };

  void loadOnFirstStep(Res<AssetServer> server, Res<Probe> probe) {
    if (probe->steps == 0) {
      probe->handle = server->load<Text>("a.txt");
    }

    ++probe->steps;
  }

  void recordState(Res<const AssetServer> server, Res<Probe> probe) {
    probe->states.push_back(server->state(probe->handle.untyped));
  }

  void releaseOnFirstStep(Commands commands, Res<Probe> probe) {
    if (probe->steps == 0) {
      commands.release(probe->handle);
    }
  }

  void acquireOnFirstStep(Commands commands, Res<Probe> probe) {
    if (probe->steps == 0) {
      commands.acquire(probe->handle);
    }
  }

  void countStep(Res<Probe> probe) {
    ++probe->steps;
  }

  void loadFirst(Res<AssetServer> server, Res<Probe> probe) {
    if (probe->handle.isNull()) {
      probe->handle = server->load<Text>("a.txt");
    }
  }

  void loadSecond(Res<AssetServer> server, Res<Probe> probe) {
    if (probe->second.isNull()) {
      probe->second = server->load<Text>("b.txt");
    }
  }

  void spawnSprites(Commands commands, Res<AssetServer> server, Res<Probe> probe) {
    if (probe->steps == 0) {
      probe->handle = server->load<Text>("sprite.txt");

      for (uint32_t index = 0; index < 16; ++index) {
        commands.spawn(Sprite{probe->handle, index});
      }
    }
  }

  void advanceSprites(Query<Sprite> sprites) {
    sprites.each([](Sprite& sprite) { ++sprite.frame; });
  }

  // Moves the sprites between the archetypes with and without Moved.
  void moveSprites(Commands commands, Query<const Sprite> sprites, Lookup<const Moved> moved, Res<Probe> probe) {
    const uint32_t step = probe->steps;

    sprites.each([&](oly::ecs::Entity entity, const Sprite& sprite) {
      if ((sprite.frame + entity.index) % 3 != 0) {
        return;
      }

      if (moved.has(entity)) {
        commands.remove<Moved>(entity);
      } else {
        commands.add(entity, Moved{step});
      }
    });

    ++probe->steps;
  }

  uint64_t foldHash(uint64_t hash, uint64_t part) {
    return (hash ^ part) * 1099511628211ull;
  }

  uint64_t spriteHash(oly::ecs::World& world) {
    struct Row {
      oly::ecs::Entity entity;
      Sprite sprite;
      uint32_t movedStep;
      bool moved;
    };

    std::vector<Row> rows;

    world.query<const Sprite>().each([&](oly::ecs::Entity entity, const Sprite& sprite) {
      const Moved* moved = world.tryGet<Moved>(entity);
      const uint32_t movedStep = moved != nullptr ? moved->step : 0;

      rows.push_back(Row{entity, sprite, movedStep, moved != nullptr});
    });

    std::sort(rows.begin(), rows.end(), [](const Row& left, const Row& right) static { return left.entity.index < right.entity.index; });

    uint64_t hash = 14695981039346656037ull;

    for (const Row& row : rows) {
      const uint32_t movedMark = row.moved ? row.movedStep + 1 : 0;

      hash = foldHash(hash, row.entity.index);
      hash = foldHash(hash, row.entity.generation);
      hash = foldHash(hash, row.sprite.text.untyped.slot);
      hash = foldHash(hash, row.sprite.text.untyped.generation);
      hash = foldHash(hash, row.sprite.frame);
      hash = foldHash(hash, movedMark);
    }

    return hash;
  }

  struct SpriteRun {
    uint64_t hash;
    LoadState state;
  };

  SpriteRun runSprites(uint32_t threadCount, bool filePresent) {
    AssetEngineFixture fixture(deterministicConfig(threadCount));

    if (filePresent) {
      fixture.source->write("sprite.txt", bytesOf("sprite"));
    }

    fixture.addSystem<&spawnSprites>(UpdateBefore{}, "spawnSprites");
    fixture.addSystem<&advanceSprites>(Update{}, "advanceSprites");
    fixture.addSystem<&moveSprites>(UpdateAfter{}, "moveSprites");

    fixture.runSteps(10);

    CHECK_INVARIANTS(fixture.world);

    const uint64_t hash = spriteHash(fixture.world);
    const LoadState state = fixture.engine.assets().state(fixture.probe().handle.untyped);

    return SpriteRun{hash, state};
  }

}

TEST_CASE("a handle loaded in step N is loaded for the systems of step N + 1") {
  AssetEngineFixture fixture;

  fixture.source->write("a.txt", bytesOf("alpha"));
  fixture.addSystem<&loadOnFirstStep>(Update{}, "loadOnFirstStep");
  fixture.addSystem<&recordState>(UpdateAfter{}, "recordState");

  fixture.runSteps(3);

  CHECK(fixture.recordedStates() == std::vector{LoadState::Loading, LoadState::Loaded, LoadState::Loaded});

  CHECK(fixture.world.resource<oly::assets::Assets<Text>>().get(fixture.probe().handle)->value == "alpha");
}

TEST_CASE("a release through Commands frees the asset at the next apply point") {
  AssetEngineFixture fixture;

  fixture.source->write("a.txt", bytesOf("alpha"));
  fixture.probe().handle = fixture.engine.assets().load<Text>("a.txt");
  fixture.addSystem<&releaseOnFirstStep>(Update{}, "releaseOnFirstStep");
  fixture.addSystem<&countStep>(UpdateAfter{}, "countStep");

  fixture.runSteps(1);

  const uint32_t leasesAfterRelease = fixture.engine.assets().leaseCount(fixture.probe().handle.untyped);
  const uint32_t liveAfterRelease = fixture.engine.assets().liveAssetCount();

  fixture.runSteps(1);

  CHECK(leasesAfterRelease == 0);
  CHECK(liveAfterRelease == 1);

  CHECK(fixture.engine.assets().liveAssetCount() == 0);
  CHECK(fixture.engine.assets().state(fixture.probe().handle.untyped) == LoadState::NotLoaded);
  CHECK(fixture.world.resource<oly::assets::Assets<Text>>().get(fixture.probe().handle) == nullptr);
}

TEST_CASE("an acquire in the phase of a release keeps the asset") {
  AssetEngineFixture fixture;

  fixture.source->write("a.txt", bytesOf("alpha"));
  fixture.probe().handle = fixture.engine.assets().load<Text>("a.txt");
  fixture.addSystem<&releaseOnFirstStep>(Update{}, "releaseOnFirstStep").before("acquireOnFirstStep");
  fixture.addSystem<&acquireOnFirstStep>(Update{}, "acquireOnFirstStep");
  fixture.addSystem<&countStep>(UpdateAfter{}, "countStep");

  fixture.runSteps(3);

  CHECK(fixture.engine.assets().leaseCount(fixture.probe().handle.untyped) == 1);
  CHECK(fixture.engine.assets().state(fixture.probe().handle.untyped) == LoadState::Loaded);
}

TEST_CASE("the apply point runs on a paused step") {
  AssetEngineFixture fixture;

  fixture.source->write("a.txt", bytesOf("alpha"));
  fixture.engine.pause();

  const Handle<Text> handle = fixture.engine.assets().load<Text>("a.txt");

  fixture.runSteps(1);

  CHECK(fixture.engine.assets().state(handle.untyped) == LoadState::Loaded);

  CHECK(fixture.engine.time() == 0.0);
}

TEST_CASE("a first load outside a frame resolves the asset source") {
  AssetEngineFixture fixture;

  fixture.source->write("a.txt", bytesOf("alpha"));

  fixture.engine.assets().load<Text>("a.txt");

  REQUIRE(fixture.world.tryResource<oly::app::Service<oly::assets::AssetSource>>() != nullptr);
  CHECK(fixture.world.resource<oly::app::Service<oly::assets::AssetSource>>().provider() == "memory");
}

#if OLY_ASSETS_FILE_SOURCE
TEST_CASE("an Engine with no other provider loads from the file source under assetRoot") {
  const std::filesystem::path root = std::filesystem::temp_directory_path() / "oly_app_assets_file_source";

  std::filesystem::create_directories(root);
  std::ofstream(root / "a.txt", std::ios::binary) << "from disk";

  oly::ecs::World world;
  EngineConfig config = deterministicConfig();
  config.assetRoot = root.string();

  Engine engine(world, config);

  engine.assets().registerLoader<Text>(".txt", loadText);

  const Handle<Text> handle = engine.assets().load<Text>("a.txt");

  engine.frame(0.0);
  engine.frame(1.0 / 60);

  CHECK(world.resource<oly::app::Service<oly::assets::AssetSource>>().provider() == "file");

  REQUIRE(engine.assets().state(handle.untyped) == LoadState::Loaded);
  CHECK(world.resource<oly::assets::Assets<Text>>().get(handle)->value == "from disk");

  std::filesystem::remove_all(root);
}
#endif

TEST_CASE("an asset becoming ready does not change the World, on 1 and 8 system threads") {
  const SpriteRun single = runSprites(1, true);
  const SpriteRun eight = runSprites(ManyThreads, true);
  const SpriteRun missing = runSprites(1, false);

  CHECK(single.state == LoadState::Loaded);
  CHECK(missing.state == LoadState::Failed);

  CHECK(single.hash == eight.hash);
  CHECK(single.hash == missing.hash);
}

TEST_CASE("an Engine destroyed with loads in flight joins its loader threads and destroys every asset") {
  Text::alive = 0;

  {
    AssetEngineFixture fixture(EngineConfig{.assetLoaderThreads = 4});

    for (int index = 0; index < 128; ++index) {
      fixture.source->write("file" + std::to_string(index) + ".txt", bytesOf("content " + std::to_string(index)));
    }

    for (int index = 0; index < 64; ++index) {
      fixture.engine.assets().load<Text>("file" + std::to_string(index) + ".txt");
    }

    fixture.runSteps(1);

    for (int index = 64; index < 128; ++index) {
      fixture.engine.assets().load<Text>("file" + std::to_string(index) + ".txt");
    }
  }

  CHECK(Text::alive == 0);
}

TEST_CASE("two systems that take Res<AssetServer> in one phase run in their order, on 8 system threads") {
  AssetEngineFixture fixture(deterministicConfig(ManyThreads));

  fixture.source->write("a.txt", bytesOf("alpha"));
  fixture.source->write("b.txt", bytesOf("beta"));
  fixture.addSystem<&loadSecond>(Update{}, "loadSecond").after("loadFirst");
  fixture.addSystem<&loadFirst>(Update{}, "loadFirst");

  fixture.runSteps(2);

  CHECK(fixture.probe().handle.untyped.slot == 0);
  CHECK(fixture.probe().second.untyped.slot == 1);

  CHECK(fixture.engine.assets().state(fixture.probe().second.untyped) == LoadState::Loaded);
}
