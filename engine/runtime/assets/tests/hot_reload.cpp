#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "oly/assets/handle.hpp"
#include "oly/assets/loader.hpp"
#include "oly/assets/memory_source.hpp"
#include "oly/assets/server.hpp"
#include "oly/assets/source.hpp"
#include "oly/assets/store.hpp"
#include "oly/ecs/world.hpp"

namespace hot_reload_test {

  struct Text {
    std::string value;
  };

  // A chain file holds the path of its one Text dependency.
  struct Chain {
    std::string next;
  };

}

template <>
struct oly::core::Identity<hot_reload_test::Text> {
  static constexpr std::string_view qualifiedName = "hot_reload_test::Text";
};

template <>
struct oly::core::Identity<hot_reload_test::Chain> {
  static constexpr std::string_view qualifiedName = "hot_reload_test::Chain";
};

namespace {

  using hot_reload_test::Chain;
  using hot_reload_test::Text;

  // Without loader threads a load runs inside update on this thread, and the poll interval is off: see docs/reference/limits.md.
  constexpr bool NoLoaderThreads = OLY_HAS_THREADS == 0;

  // Holds a ".gate" loader on its loader thread, after it read its bytes, while closed, so a load stays in flight.
  std::atomic<bool> gateOpen = true;
  std::atomic<bool> gateReached = false;

  std::vector<std::byte> bytesOf(std::string_view text) {
    std::vector<std::byte> bytes;

    for (const char character : text) {
      bytes.push_back(static_cast<std::byte>(character));
    }

    return bytes;
  }

  std::expected<void, std::string> readText(oly::assets::LoadContext& context, std::string& text) {
    const auto bytes = context.readAll();

    if (!bytes) {
      return std::unexpected(bytes.error());
    }

    for (const std::byte byte : *bytes) {
      text.push_back(static_cast<char>(byte));
    }

    return {};
  }

  std::expected<void, std::string> loadText(oly::assets::LoadContext& context, Text& asset) {
    const auto read = readText(context, asset.value);

    if (!read) {
      return read;
    }

    if (asset.value == "bad") {
      return std::unexpected("bad bytes in " + std::string(context.path()));
    }

    return {};
  }

  std::expected<void, std::string> loadGatedText(oly::assets::LoadContext& context, Text& asset) {
    const auto read = readText(context, asset.value);

    gateReached = true;

    while (!gateOpen.load()) {
      std::this_thread::yield();
    }

    return read;
  }

  std::expected<void, std::string> loadChain(oly::assets::LoadContext& context, Chain& asset) {
    const auto read = readText(context, asset.next);

    if (!read) {
      return read;
    }

    context.dependOn<Text>(asset.next);

    return {};
  }

  struct CountingSource final : oly::assets::AssetSource {
    oly::assets::MemorySource memory;
    std::atomic<uint32_t> stampQueries = 0;

    void write(std::string path, std::vector<std::byte> bytes) {
      memory.write(std::move(path), std::move(bytes));
    }

    std::expected<std::vector<std::byte>, std::string> read(std::string_view path, uint64_t offset, uint64_t size) override {
      return memory.read(path, offset, size);
    }

    std::optional<uint64_t> modificationStamp(std::string_view path) override {
      ++stampQueries;
      return memory.modificationStamp(path);
    }
  };

  struct ServerFixture {
    oly::ecs::World world;
    CountingSource source;
    oly::assets::AssetServer server;
    std::vector<oly::assets::AssetEvent> seenEvents;

    explicit ServerFixture(oly::assets::AssetServerConfig config = {.loaderThreads = 1, .deterministic = true, .pollMilliseconds = 0})
      : server(world, config, [this] { return &source; }) {
      server.registerLoader<Text>(".txt", loadText);
      server.registerLoader<Text>(".gate", loadGatedText);
      server.registerLoader<Chain>(".chain", loadChain);
    }

    void write(std::string path, std::string_view text) {
      source.write(std::move(path), bytesOf(text));
    }

    void step() {
      server.applyLeases({});
      server.update();
      seenEvents.insert(seenEvents.end(), server.events().begin(), server.events().end());
    }

    void stepUntilIdle() {
      do {
        step();
      } while (server.loadsInFlight() > 0);
    }

    template <class T = Text>
    oly::assets::Handle<T> loadReady(std::string_view path) {
      const oly::assets::Handle<T> handle = server.load<T>(path);

      stepUntilIdle();
      seenEvents.clear();

      return handle;
    }

    bool sawEvent(oly::assets::UntypedHandle handle, oly::assets::AssetEventKind kind) const {
      for (const oly::assets::AssetEvent& event : seenEvents) {
        if (event.handle == handle && event.kind == kind) {
          return true;
        }
      }

      return false;
    }

    const Text* get(oly::assets::Handle<Text> handle) {
      return world.resource<oly::assets::Assets<Text>>().get(handle);
    }
  };

  std::vector<oly::assets::UntypedHandle> runParentReloadSequence(uint32_t loaderThreads) {
    ServerFixture fixture({.loaderThreads = loaderThreads, .deterministic = true, .pollMilliseconds = 0});

    fixture.write("p.chain", "a.txt");
    fixture.write("q.chain", "b.txt");
    fixture.write("a.txt", "alpha");
    fixture.write("b.txt", "beta");
    fixture.write("c.txt", "gamma");
    fixture.write("d.txt", "delta");

    const oly::assets::Handle<Chain> first = fixture.loadReady<Chain>("p.chain");
    const oly::assets::Handle<Chain> second = fixture.loadReady<Chain>("q.chain");

    fixture.write("q.chain", "d.txt");
    fixture.write("p.chain", "c.txt");
    fixture.server.pollNow();
    fixture.stepUntilIdle();

    return {first.untyped, second.untyped, fixture.server.dependency<Text>(first, 0).untyped, fixture.server.dependency<Text>(second, 0).untyped};
  }

}

TEST_CASE("a changed file reloads behind the same handle") {
  ServerFixture fixture;

  fixture.source.write("a.txt", bytesOf("alpha"));

  const oly::assets::Handle<Text> handle = fixture.loadReady("a.txt");

  fixture.source.write("a.txt", bytesOf("omega"));
  fixture.server.pollNow();
  fixture.stepUntilIdle();

  CHECK(fixture.world.resource<oly::assets::Assets<Text>>().get(handle)->value == "omega");
  CHECK(fixture.sawEvent(handle.untyped, oly::assets::AssetEventKind::Modified));
  CHECK(fixture.server.state(handle.untyped) == oly::assets::LoadState::Loaded);
  CHECK(fixture.server.liveAssetCount() == 1);
}

TEST_CASE("Review Focus 4: a reload whose loader fails keeps the old data and reports the error, and a later good write reloads") {
  ServerFixture fixture;

  fixture.write("a.txt", "alpha");

  const oly::assets::Handle<Text> handle = fixture.loadReady("a.txt");

  fixture.write("a.txt", "bad");
  fixture.server.pollNow();
  fixture.stepUntilIdle();

  const std::string valueAfterBadWrite = fixture.get(handle)->value;
  const oly::assets::LoadState stateAfterBadWrite = fixture.server.state(handle.untyped);
  const std::string errorAfterBadWrite(fixture.server.error(handle.untyped));
  const bool failedEvent = fixture.sawEvent(handle.untyped, oly::assets::AssetEventKind::Failed);
  const bool modifiedEventAfterBadWrite = fixture.sawEvent(handle.untyped, oly::assets::AssetEventKind::Modified);

  fixture.seenEvents.clear();
  fixture.write("a.txt", "omega");
  fixture.server.pollNow();
  fixture.stepUntilIdle();

  CHECK(valueAfterBadWrite == "alpha");
  CHECK(stateAfterBadWrite == oly::assets::LoadState::Loaded);
  CHECK(errorAfterBadWrite == "bad bytes in a.txt");
  CHECK(failedEvent);
  CHECK_FALSE(modifiedEventAfterBadWrite);
  CHECK(fixture.get(handle)->value == "omega");
  CHECK(fixture.sawEvent(handle.untyped, oly::assets::AssetEventKind::Modified));
  CHECK(fixture.server.error(handle.untyped).empty());
}

TEST_CASE("a parent gets DependencyModified when its dependency reloads") {
  ServerFixture fixture;

  fixture.write("p.chain", "a.txt");
  fixture.write("a.txt", "alpha");

  const oly::assets::Handle<Chain> parent = fixture.loadReady<Chain>("p.chain");
  const oly::assets::Handle<Text> dependency = fixture.server.dependency<Text>(parent, 0);

  fixture.write("a.txt", "omega");
  fixture.server.pollNow();
  fixture.stepUntilIdle();

  CHECK(fixture.get(dependency)->value == "omega");
  CHECK(fixture.sawEvent(dependency.untyped, oly::assets::AssetEventKind::Modified));
  CHECK(fixture.sawEvent(parent.untyped, oly::assets::AssetEventKind::DependencyModified));
  CHECK_FALSE(fixture.sawEvent(parent.untyped, oly::assets::AssetEventKind::Modified));
}

TEST_CASE("a reloaded parent replaces its dependencies: a new one loads and one no longer named is released") {
  ServerFixture fixture;

  fixture.write("p.chain", "a.txt");
  fixture.write("a.txt", "alpha");
  fixture.write("b.txt", "beta");

  const oly::assets::Handle<Chain> parent = fixture.loadReady<Chain>("p.chain");
  const oly::assets::Handle<Text> oldDependency = fixture.server.dependency<Text>(parent, 0);

  fixture.write("p.chain", "b.txt");
  fixture.server.pollNow();
  fixture.stepUntilIdle();

  const oly::assets::Handle<Text> newDependency = fixture.server.dependency<Text>(parent, 0);

  CHECK(fixture.sawEvent(parent.untyped, oly::assets::AssetEventKind::Modified));
  CHECK(fixture.server.state(parent.untyped) == oly::assets::LoadState::Loaded);
  CHECK(fixture.server.path(newDependency.untyped) == "b.txt");
  CHECK(fixture.get(newDependency)->value == "beta");
  CHECK(fixture.server.state(oldDependency.untyped) == oly::assets::LoadState::NotLoaded);
  CHECK(fixture.server.liveAssetCount() == 2);
  CHECK(fixture.server.stateWithDependencies(parent.untyped) == oly::assets::LoadState::Loaded);
}

TEST_CASE("a reloaded parent that names the same dependency keeps its handle and one lease") {
  ServerFixture fixture;

  fixture.write("p.chain", "a.txt");
  fixture.write("a.txt", "alpha");

  const oly::assets::Handle<Chain> parent = fixture.loadReady<Chain>("p.chain");
  const oly::assets::Handle<Text> dependencyBefore = fixture.server.dependency<Text>(parent, 0);

  fixture.write("p.chain", "a.txt");
  fixture.server.pollNow();
  fixture.stepUntilIdle();

  CHECK(fixture.sawEvent(parent.untyped, oly::assets::AssetEventKind::Modified));
  CHECK(fixture.server.dependency<Text>(parent, 0) == dependencyBefore);
  CHECK(fixture.server.leaseCount(dependencyBefore.untyped) == 1);
  CHECK(fixture.server.liveAssetCount() == 2);
}

TEST_CASE("dependency slots of reloaded parents are the same with 0, 1 and 4 loader threads") {
  const std::vector<oly::assets::UntypedHandle> withoutThreads = runParentReloadSequence(0);

  const std::vector<oly::assets::UntypedHandle> withOneThread = runParentReloadSequence(1);
  const std::vector<oly::assets::UntypedHandle> withFourThreads = runParentReloadSequence(4);

  CHECK(withOneThread == withoutThreads);
  CHECK(withFourThreads == withoutThreads);
}

TEST_CASE("a change of the file part reloads every label of that file") {
  ServerFixture fixture;

  fixture.write("a.txt", "alpha");

  const oly::assets::Handle<Text> first = fixture.loadReady("a.txt#1");
  const oly::assets::Handle<Text> second = fixture.loadReady("a.txt#2");

  fixture.write("a.txt", "omega");
  fixture.server.pollNow();
  fixture.stepUntilIdle();

  CHECK(fixture.get(first)->value == "omega");
  CHECK(fixture.get(second)->value == "omega");
  CHECK(fixture.sawEvent(first.untyped, oly::assets::AssetEventKind::Modified));
  CHECK(fixture.sawEvent(second.untyped, oly::assets::AssetEventKind::Modified));
}

TEST_CASE("a label whose load read the file before a change that reloaded the other labels reloads too" * doctest::skip(NoLoaderThreads)) {
  ServerFixture fixture({.loaderThreads = 1, .deterministic = false, .pollMilliseconds = 0});

  fixture.write("a.gate", "alpha");

  const oly::assets::Handle<Text> first = fixture.loadReady("a.gate#1");

  gateOpen = false;
  gateReached = false;

  const oly::assets::Handle<Text> second = fixture.server.load<Text>("a.gate#2");

  fixture.step();

  while (!gateReached.load()) {
    std::this_thread::yield();
  }

  fixture.write("a.gate", "omega");
  fixture.server.pollNow();
  fixture.step();
  gateOpen = true;
  fixture.stepUntilIdle();

  CHECK(fixture.get(first)->value == "omega");
  CHECK(fixture.get(second)->value == "omega");
  CHECK(fixture.server.state(second.untyped) == oly::assets::LoadState::Loaded);
}

TEST_CASE("a freed asset is no longer polled") {
  ServerFixture fixture;

  fixture.write("a.txt", "alpha");
  fixture.write("b.txt", "beta");

  const oly::assets::Handle<Text> freed = fixture.loadReady("a.txt");
  const oly::assets::Handle<Text> kept = fixture.loadReady("b.txt");

  fixture.server.release(freed.untyped);
  fixture.stepUntilIdle();
  fixture.source.stampQueries = 0;

  fixture.write("a.txt", "omega");
  fixture.server.pollNow();
  fixture.stepUntilIdle();

  CHECK(fixture.source.stampQueries == 1);
  CHECK(fixture.server.state(freed.untyped) == oly::assets::LoadState::NotLoaded);
  CHECK(fixture.server.liveAssetCount() == 1);
  CHECK(fixture.seenEvents.empty());
  CHECK(fixture.get(kept)->value == "beta");
}

TEST_CASE("a reload in flight when its asset is released is dropped and does not bring the asset back" * doctest::skip(NoLoaderThreads)) {
  ServerFixture fixture({.loaderThreads = 1, .deterministic = false, .pollMilliseconds = 0});

  fixture.write("a.gate", "alpha");

  const oly::assets::Handle<Text> handle = fixture.loadReady("a.gate");

  gateOpen = false;
  fixture.write("a.gate", "omega");
  fixture.server.pollNow();
  fixture.step();

  const uint64_t reloadsInFlight = fixture.server.loadsInFlight();

  fixture.server.release(handle.untyped);
  fixture.step();
  gateOpen = true;
  fixture.stepUntilIdle();

  const oly::assets::Handle<Text> reloaded = fixture.loadReady("a.gate");

  CHECK(reloadsInFlight == 1);
  CHECK_FALSE(fixture.sawEvent(handle.untyped, oly::assets::AssetEventKind::Modified));
  CHECK(fixture.server.state(handle.untyped) == oly::assets::LoadState::NotLoaded);
  CHECK(fixture.get(handle) == nullptr);
  CHECK(reloaded.untyped.slot == handle.untyped.slot);
  CHECK(reloaded.untyped.generation != handle.untyped.generation);
  CHECK(fixture.get(reloaded)->value == "omega");
  CHECK(fixture.server.liveAssetCount() == 1);
}

TEST_CASE("with pollMilliseconds = 1 and no pollNow a change arrives within 200 steps" * doctest::skip(NoLoaderThreads)) {
  for (const uint32_t loaderThreads : {0u, 1u}) {
    CAPTURE(loaderThreads);

    ServerFixture fixture({.loaderThreads = loaderThreads, .deterministic = true, .pollMilliseconds = 1});

    fixture.write("a.txt", "alpha");

    const oly::assets::Handle<Text> handle = fixture.loadReady("a.txt");

    fixture.write("a.txt", "omega");

    for (int step = 0; step < 200 && !fixture.sawEvent(handle.untyped, oly::assets::AssetEventKind::Modified); ++step) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      fixture.step();
    }

    fixture.stepUntilIdle();

    CHECK(fixture.sawEvent(handle.untyped, oly::assets::AssetEventKind::Modified));
    CHECK(fixture.get(handle)->value == "omega");
  }
}

TEST_CASE("with pollMilliseconds = 0 a change never reloads") {
  for (const uint32_t loaderThreads : {0u, 1u}) {
    CAPTURE(loaderThreads);

    ServerFixture fixture({.loaderThreads = loaderThreads, .deterministic = true, .pollMilliseconds = 0});

    fixture.write("a.txt", "alpha");

    const oly::assets::Handle<Text> handle = fixture.loadReady("a.txt");

    fixture.source.stampQueries = 0;

    fixture.write("a.txt", "omega");

    for (int step = 0; step < 20; ++step) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      fixture.step();
    }

    CHECK(fixture.source.stampQueries == 0);
    CHECK(fixture.seenEvents.empty());
    CHECK(fixture.get(handle)->value == "alpha");
  }
}
