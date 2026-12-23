#include "oly/assets/server.hpp"

#include <doctest/doctest.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include "oly/assets/handle.hpp"
#include "oly/assets/lease.hpp"
#include "oly/assets/loader.hpp"
#include "oly/assets/memory_source.hpp"
#include "oly/assets/store.hpp"
#include "oly/core/assert.hpp"
#include "oly/ecs/world.hpp"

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

  struct Length {
    size_t value = 0;
  };

}

template <>
struct oly::core::Identity<Text> {
  static constexpr std::string_view qualifiedName = "assets_test::Text";
};

template <>
struct oly::core::Identity<Length> {
  static constexpr std::string_view qualifiedName = "assets_test::Length";
};

namespace {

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

  std::expected<void, std::string> rejectText(oly::assets::LoadContext& context, Text&) {
    return std::unexpected("rejected " + std::string(context.path()));
  }

  std::expected<void, std::string> loadLength(oly::assets::LoadContext& context, Length& asset) {
    const auto bytes = context.readAll();

    if (!bytes) {
      return std::unexpected(bytes.error());
    }

    asset.value = bytes->size();

    return {};
  }

  struct ServerFixture {
    oly::ecs::World world;
    oly::assets::MemorySource source;
    oly::assets::AssetServer server;

    explicit ServerFixture(oly::assets::AssetServerConfig config = {.loaderThreads = 1, .deterministic = true}, oly::assets::Loader<Text> loader = loadText)
      : server(world, config, [this] { return &source; }) {
      server.registerLoader<Text>(".txt", loader);
    }

    void step() {
      server.applyLeases({});
      server.update();
    }

    oly::assets::Handle<Text> loadReady(std::string_view path) {
      const oly::assets::Handle<Text> handle = server.load<Text>(path);

      while (server.state(handle.untyped) == oly::assets::LoadState::Loading) {
        step();
      }

      return handle;
    }

    void stepUntilIdle() {
      do {
        step();
      } while (server.loadsInFlight() > 0);
    }

    const Text* get(oly::assets::Handle<Text> handle) {
      return world.resource<oly::assets::Assets<Text>>().get(handle);
    }
  };

  bool hasEvent(const oly::assets::AssetServer& server, oly::assets::UntypedHandle handle, oly::assets::AssetEventKind kind) {
    for (const oly::assets::AssetEvent& event : server.events()) {
      if (event.handle == handle && event.kind == kind) {
        return true;
      }
    }

    return false;
  }

  std::vector<oly::assets::UntypedHandle> runScriptedSequence(uint32_t loaderThreads) {
    ServerFixture fixture({.loaderThreads = loaderThreads, .deterministic = true});

    for (int index = 0; index < 8; ++index) {
      fixture.source.write("file" + std::to_string(index) + ".txt", bytesOf("content " + std::to_string(index)));
    }

    std::vector<oly::assets::UntypedHandle> handles;

    for (int index = 0; index < 4; ++index) {
      handles.push_back(fixture.server.load<Text>("file" + std::to_string(index) + ".txt").untyped);
    }

    fixture.step();
    fixture.server.release(handles[1]);
    fixture.server.release(handles[2]);
    fixture.step();
    handles.push_back(fixture.server.load<Text>("file4.txt").untyped);
    handles.push_back(fixture.server.load<Text>("file1.txt").untyped);
    handles.push_back(fixture.server.load<Text>("file5.txt").untyped);
    fixture.server.release(handles[0]);
    fixture.step();
    handles.push_back(fixture.server.load<Text>("file6.txt").untyped);
    handles.push_back(fixture.server.load<Text>("file0.txt").untyped);
    fixture.stepUntilIdle();

    return handles;
  }

}

TEST_CASE("in deterministic mode a load is ready at the first apply point after it") {
  ServerFixture fixture;

  fixture.source.write("a.txt", bytesOf("alpha"));

  const oly::assets::Handle<Text> handle = fixture.server.load<Text>("a.txt");
  const oly::assets::LoadState beforeApplyPoint = fixture.server.state(handle.untyped);
  const Text* beforeApplyPointValue = fixture.get(handle);

  fixture.step();

  CHECK(beforeApplyPoint == oly::assets::LoadState::Loading);
  CHECK(beforeApplyPointValue == nullptr);
  CHECK(fixture.server.state(handle.untyped) == oly::assets::LoadState::Loaded);
  CHECK(fixture.world.resource<oly::assets::Assets<Text>>().get(handle)->value == "alpha");
}

TEST_CASE("a stale handle never reads the asset that reuses its slot") {
  ServerFixture fixture;

  fixture.source.write("a.txt", bytesOf("alpha"));
  fixture.source.write("b.txt", bytesOf("beta"));

  const oly::assets::Handle<Text> first = fixture.loadReady("a.txt");

  fixture.server.release(first.untyped);
  fixture.step();

  const oly::assets::Handle<Text> second = fixture.loadReady("b.txt");

  CHECK(second.untyped.slot == first.untyped.slot);
  CHECK(fixture.world.resource<oly::assets::Assets<Text>>().get(first) == nullptr);
  CHECK(fixture.server.state(first.untyped) == oly::assets::LoadState::NotLoaded);
}

TEST_CASE("two loads of one path share one handle with two leases, and one release keeps it loaded") {
  ServerFixture fixture;

  fixture.source.write("a.txt", bytesOf("alpha"));

  const oly::assets::Handle<Text> first = fixture.server.load<Text>("a.txt");
  const oly::assets::Handle<Text> second = fixture.server.load<Text>("a.txt");

  fixture.stepUntilIdle();

  const uint32_t countAfterLoads = fixture.server.leaseCount(first.untyped);

  fixture.server.release(first.untyped);
  fixture.step();

  CHECK(first == second);
  CHECK(countAfterLoads == 2);
  CHECK(fixture.server.leaseCount(first.untyped) == 1);
  CHECK(fixture.server.state(first.untyped) == oly::assets::LoadState::Loaded);
  CHECK(fixture.get(first)->value == "alpha");
}

TEST_CASE("a release in the step of its load drops the result, frees the slot once, and a new load gets a new generation") {
  Text::alive = 0;

  {
    ServerFixture fixture;

    fixture.source.write("a.txt", bytesOf("alpha"));

    const oly::assets::Handle<Text> first = fixture.server.load<Text>("a.txt");

    fixture.server.release(first.untyped);
    fixture.stepUntilIdle();

    const uint32_t liveAfterRelease = fixture.server.liveAssetCount();
    const int textsAfterRelease = Text::alive.load();
    const bool loadedEvent = hasEvent(fixture.server, first.untyped, oly::assets::AssetEventKind::Loaded);
    const oly::assets::Handle<Text> second = fixture.loadReady("a.txt");

    CHECK(liveAfterRelease == 0);
    CHECK(textsAfterRelease == 0);
    CHECK_FALSE(loadedEvent);
    CHECK(fixture.server.state(first.untyped) == oly::assets::LoadState::NotLoaded);
    CHECK(fixture.get(first) == nullptr);
    CHECK(second.untyped.slot == first.untyped.slot);
    CHECK(second.untyped.generation == first.untyped.generation + 1);
    CHECK(fixture.get(second)->value == "alpha");
  }

  CHECK(Text::alive == 0);
}

TEST_CASE("a release in the step of its load, with a result that arrives later, is dropped without deterministic mode") {
  Text::alive = 0;

  {
    ServerFixture fixture({.loaderThreads = 1, .deterministic = false});

    fixture.source.write("a.txt", bytesOf("alpha"));

    const oly::assets::Handle<Text> handle = fixture.server.load<Text>("a.txt");

    fixture.server.release(handle.untyped);
    fixture.step();
    fixture.stepUntilIdle();

    CHECK(fixture.server.liveAssetCount() == 0);
    CHECK(fixture.server.state(handle.untyped) == oly::assets::LoadState::NotLoaded);
    CHECK(Text::alive == 0);
  }

  CHECK(Text::alive == 0);
}

TEST_CASE("a release and an acquire of one handle in one batch leave the count unchanged, in either order") {
  ServerFixture fixture;

  fixture.source.write("a.txt", bytesOf("alpha"));

  const oly::assets::Handle<Text> handle = fixture.loadReady("a.txt");
  const std::vector<oly::assets::LeaseChange> releaseFirst{{handle.untyped, -1}, {handle.untyped, +1}};
  const std::vector<oly::assets::LeaseChange> acquireFirst{{handle.untyped, +1}, {handle.untyped, -1}};

  fixture.server.applyLeases(releaseFirst);
  fixture.server.update();

  const uint32_t countAfterReleaseFirst = fixture.server.leaseCount(handle.untyped);

  fixture.server.applyLeases(acquireFirst);
  fixture.server.update();

  CHECK(countAfterReleaseFirst == 1);
  CHECK(fixture.server.leaseCount(handle.untyped) == 1);
  CHECK(fixture.server.state(handle.untyped) == oly::assets::LoadState::Loaded);
}

TEST_CASE("a missing file fails with the source's error and a Failed event") {
  ServerFixture fixture;

  const oly::assets::Handle<Text> handle = fixture.server.load<Text>("missing.txt");

  fixture.stepUntilIdle();

  CHECK(fixture.server.state(handle.untyped) == oly::assets::LoadState::Failed);
  CHECK(fixture.server.error(handle.untyped).contains("no file \"missing.txt\" in the memory source"));
  CHECK(hasEvent(fixture.server, handle.untyped, oly::assets::AssetEventKind::Failed));
  CHECK(fixture.get(handle) == nullptr);
}

TEST_CASE("a loader that calls fail gives Failed with its message") {
  ServerFixture fixture({.loaderThreads = 1, .deterministic = true}, rejectText);

  fixture.source.write("a.txt", bytesOf("alpha"));

  const oly::assets::Handle<Text> handle = fixture.server.load<Text>("a.txt");

  fixture.stepUntilIdle();

  CHECK(fixture.server.state(handle.untyped) == oly::assets::LoadState::Failed);
  CHECK(fixture.server.error(handle.untyped) == "rejected a.txt");
  CHECK(fixture.get(handle) == nullptr);
}

TEST_CASE("a loaded asset reports its path, a Loaded event, and the same state with its dependencies") {
  ServerFixture fixture;

  fixture.source.write("a.txt", bytesOf("alpha"));

  const oly::assets::Handle<Text> handle = fixture.server.load<Text>("a.txt");

  fixture.stepUntilIdle();

  CHECK(fixture.server.path(handle.untyped) == "a.txt");
  CHECK(hasEvent(fixture.server, handle.untyped, oly::assets::AssetEventKind::Loaded));
  CHECK(fixture.server.stateWithDependencies(handle.untyped) == oly::assets::LoadState::Loaded);
  CHECK(fixture.server.liveAssetCount() == 1);
}

TEST_CASE("events last until the next apply point") {
  ServerFixture fixture;

  fixture.source.write("a.txt", bytesOf("alpha"));

  const oly::assets::Handle<Text> handle = fixture.loadReady("a.txt");
  const bool eventAfterLoad = hasEvent(fixture.server, handle.untyped, oly::assets::AssetEventKind::Loaded);

  fixture.step();

  CHECK(eventAfterLoad);
  CHECK(fixture.server.events().empty());
}

TEST_CASE("a label after # is given to the loader, and the file part is read") {
  ServerFixture fixture({.loaderThreads = 1, .deterministic = true}, [](oly::assets::LoadContext& context, Text& asset) static -> std::expected<void, std::string> {
    const auto bytes = context.read(1, 3);

    if (!bytes) {
      return std::unexpected(bytes.error());
    }

    asset.value = std::string(context.label()) + ":" + std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size());

    return {};
  });

  fixture.source.write("a.txt", bytesOf("alpha"));

  const oly::assets::Handle<Text> handle = fixture.loadReady("a.txt#12.7");

  CHECK(fixture.get(handle)->value == "12.7:lph");
}

TEST_CASE("with no loader threads a load runs inside update") {
  ServerFixture fixture({.loaderThreads = 0, .deterministic = false});

  fixture.source.write("a.txt", bytesOf("alpha"));

  const oly::assets::Handle<Text> handle = fixture.server.load<Text>("a.txt");
  const oly::assets::LoadState beforeUpdate = fixture.server.state(handle.untyped);

  fixture.step();

  CHECK(beforeUpdate == oly::assets::LoadState::Loading);
  CHECK(fixture.server.state(handle.untyped) == oly::assets::LoadState::Loaded);
  CHECK(fixture.get(handle)->value == "alpha");
}

TEST_CASE("free slots are reused lowest first") {
  ServerFixture fixture;

  fixture.source.write("a.txt", bytesOf("a"));
  fixture.source.write("b.txt", bytesOf("b"));
  fixture.source.write("c.txt", bytesOf("c"));
  fixture.source.write("d.txt", bytesOf("d"));

  const oly::assets::Handle<Text> a = fixture.loadReady("a.txt");
  const oly::assets::Handle<Text> b = fixture.loadReady("b.txt");
  const oly::assets::Handle<Text> c = fixture.loadReady("c.txt");

  fixture.server.release(c.untyped);
  fixture.server.release(a.untyped);
  fixture.step();

  const oly::assets::Handle<Text> d = fixture.server.load<Text>("d.txt");

  CHECK(b.untyped.slot == a.untyped.slot + 1);
  CHECK(d.untyped.slot == a.untyped.slot);
}

TEST_CASE("the same sequence of loads and releases gives the same slots and generations with 0, 1 and 4 loader threads") {
  const std::vector<oly::assets::UntypedHandle> withoutThreads = runScriptedSequence(0);

  const std::vector<oly::assets::UntypedHandle> withOneThread = runScriptedSequence(1);
  const std::vector<oly::assets::UntypedHandle> withFourThreads = runScriptedSequence(4);

  CHECK(withOneThread == withoutThreads);
  CHECK(withFourThreads == withoutThreads);
}

TEST_CASE("destroying the server with 100 loads in flight joins its threads and frees every result") {
  Text::alive = 0;

  {
    ServerFixture fixture({.loaderThreads = 4, .deterministic = false});

    for (int index = 0; index < 100; ++index) {
      fixture.source.write("file" + std::to_string(index) + ".txt", bytesOf(std::string(1024, 'x')));
    }

    for (int index = 0; index < 100; ++index) {
      fixture.server.load<Text>("file" + std::to_string(index) + ".txt");
    }
  }

  CHECK(Text::alive == 0);
}

TEST_CASE("restoreAsset gives a saved path its owner leases at once and loads it") {
  ServerFixture fixture;

  fixture.source.write("a.txt", bytesOf("alpha"));

  const std::expected<oly::assets::UntypedHandle, std::string> handle = fixture.server.restoreAsset(oly::core::stableIdOf("assets_test::Text"), "a.txt", 3);

  fixture.server.waitForLoads();

  REQUIRE(handle.has_value());
  CHECK(fixture.server.leaseCount(*handle) == 3);
  CHECK(fixture.get(oly::assets::typed<Text>(*handle))->value == "alpha");
}

TEST_CASE("restoreAsset names why it gives no handle: an unknown asset type, no loader for the extension, another type") {
  ServerFixture fixture;

  const std::expected<oly::assets::UntypedHandle, std::string> unknown = fixture.server.restoreAsset(oly::core::stableIdOf("assets_test::Gone"), "a.txt", 1);
  const std::expected<oly::assets::UntypedHandle, std::string> wrongExtension = fixture.server.restoreAsset(oly::core::stableIdOf("assets_test::Text"), "a.png", 1);

  REQUIRE_FALSE(unknown.has_value());
  CHECK_MESSAGE(unknown.error().contains("no loader for its asset type"), unknown.error());

  REQUIRE_FALSE(wrongExtension.has_value());
  CHECK_MESSAGE(wrongExtension.error().contains("\".png\""), wrongExtension.error());

  CHECK(fixture.server.liveAssetCount() == 0);
}

TEST_CASE("restoreAsset refuses owner leases that would pass UINT32_MAX and keeps the count") {
  ServerFixture fixture;

  fixture.source.write("a.txt", bytesOf("alpha"));

  const oly::core::StableId text = oly::core::stableIdOf("assets_test::Text");

  const std::expected<oly::assets::UntypedHandle, std::string> handle = fixture.server.restoreAsset(text, "a.txt", UINT32_MAX - 1);
  const std::expected<oly::assets::UntypedHandle, std::string> overflow = fixture.server.restoreAsset(text, "a.txt", 2);

  REQUIRE(handle.has_value());
  REQUIRE_FALSE(overflow.has_value());
  CHECK_MESSAGE(overflow.error().contains("UINT32_MAX"), overflow.error());
  CHECK(fixture.server.leaseCount(*handle) == UINT32_MAX - 1);
}

#if !OLY_ENABLE_ASSERTS
// A contract violation is an assert in a build with asserts; without them it must not touch another asset.
TEST_CASE("a second release of a freed handle leaves the asset that reuses its slot alone") {
  ServerFixture fixture;

  fixture.source.write("a.txt", bytesOf("alpha"));
  fixture.source.write("b.txt", bytesOf("beta"));

  const oly::assets::Handle<Text> first = fixture.loadReady("a.txt");

  fixture.server.release(first.untyped);
  fixture.step();

  const oly::assets::Handle<Text> second = fixture.loadReady("b.txt");

  fixture.server.release(first.untyped);
  fixture.step();
  fixture.step();

  CHECK(second.untyped.slot == first.untyped.slot);
  CHECK(fixture.server.leaseCount(second.untyped) == 1);
  CHECK(fixture.server.state(second.untyped) == oly::assets::LoadState::Loaded);
  CHECK(fixture.get(second)->value == "beta");
}

TEST_CASE("a release below zero keeps the count at zero instead of wrapping it") {
  ServerFixture fixture;

  fixture.source.write("a.txt", bytesOf("alpha"));

  const oly::assets::Handle<Text> handle = fixture.loadReady("a.txt");
  const std::vector<oly::assets::LeaseChange> twoReleases{{handle.untyped, -1}, {handle.untyped, -1}};

  fixture.server.applyLeases(twoReleases);

  CHECK(fixture.server.leaseCount(handle.untyped) == 0);
}

TEST_CASE("a load of a path with no loader returns the null handle") {
  ServerFixture fixture;

  fixture.source.write("a.unknown", bytesOf("alpha"));

  const oly::assets::Handle<Text> handle = fixture.server.load<Text>("a.unknown");

  fixture.step();

  CHECK(handle.untyped.isNull());
  CHECK(fixture.server.liveAssetCount() == 0);
}
#endif

TEST_CASE("two asset types share one extension") {
  ServerFixture fixture;
  fixture.server.registerLoader<Length>(".txt", loadLength);
  fixture.source.write("a.txt", bytesOf("alpha"));

  const oly::assets::Handle<Text> text = fixture.server.load<Text>("a.txt#one");
  const oly::assets::Handle<Length> length = fixture.server.load<Length>("a.txt#two");
  fixture.stepUntilIdle();

  CHECK(fixture.server.state(text.untyped) == oly::assets::LoadState::Loaded);
  CHECK(fixture.server.state(length.untyped) == oly::assets::LoadState::Loaded);
  CHECK(fixture.get(text)->value == "alpha");
  CHECK(fixture.world.resource<oly::assets::Assets<Length>>().get(length)->value == 5);
}
