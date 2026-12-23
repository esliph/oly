#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include "oly/assets/handle.hpp"
#include "oly/assets/loader.hpp"
#include "oly/assets/memory_source.hpp"
#include "oly/assets/server.hpp"
#include "oly/assets/store.hpp"
#include "oly/ecs/world.hpp"

namespace dependencies_test {

  struct Text {
    std::string value;
  };

  // A chain file holds the path of its one dependency: a ".chain" is another Chain, anything else a Text.
  struct Chain {
    std::string next;
    uint32_t dependencyIndex = UINT32_MAX;
  };

}

template <>
struct oly::core::Identity<dependencies_test::Text> {
  static constexpr std::string_view qualifiedName = "dependencies_test::Text";
};

template <>
struct oly::core::Identity<dependencies_test::Chain> {
  static constexpr std::string_view qualifiedName = "dependencies_test::Chain";
};

namespace {

  using dependencies_test::Chain;
  using dependencies_test::Text;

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
    return readText(context, asset.value);
  }

  std::expected<void, std::string> loadChain(oly::assets::LoadContext& context, Chain& asset) {
    const auto read = readText(context, asset.next);

    if (!read) {
      return read;
    }

    const bool nextIsChain = asset.next.ends_with(".chain");

    asset.dependencyIndex = nextIsChain ? context.dependOn<Chain>(asset.next) : context.dependOn<Text>(asset.next);

    return {};
  }

  // Names its file's content as a Chain whatever its extension, so a data file can name a path of another type.
  std::expected<void, std::string> loadChainOfAnyPath(oly::assets::LoadContext& context, Chain& asset) {
    const auto read = readText(context, asset.next);

    if (!read) {
      return read;
    }

    asset.dependencyIndex = context.dependOn<Chain>(asset.next);

    return {};
  }

  std::expected<void, std::string> loadBrokenChain(oly::assets::LoadContext& context, Chain&) {
    context.dependOn<Text>("a.txt");

    return std::unexpected("broken " + std::string(context.path()));
  }

  bool hasEvent(const oly::assets::AssetServer& server, oly::assets::UntypedHandle handle, oly::assets::AssetEventKind kind) {
    for (const oly::assets::AssetEvent& event : server.events()) {
      if (event.handle == handle && event.kind == kind) {
        return true;
      }
    }

    return false;
  }

  struct ServerFixture {
    oly::ecs::World world;
    oly::assets::MemorySource source;
    oly::assets::AssetServer server;

    explicit ServerFixture(uint32_t loaderThreads = 1)
      : server(world, {.loaderThreads = loaderThreads, .deterministic = true}, [this] { return &source; }) {
      server.registerLoader<Text>(".txt", loadText);
      server.registerLoader<Chain>(".chain", loadChain);
      server.registerLoader<Chain>(".any", loadChainOfAnyPath);
      server.registerLoader<Chain>(".broken", loadBrokenChain);
    }

    void write(std::string path, std::string_view text) {
      source.write(std::move(path), bytesOf(text));
    }

    void writeChain() {
      write("c.chain", "b.chain");
      write("b.chain", "a.txt");
      write("a.txt", "alpha");
    }

    void step() {
      server.applyLeases({});
      server.update();
    }

    void stepUntilIdle() {
      do {
        step();
      } while (server.loadsInFlight() > 0);
    }
  };

  std::vector<oly::assets::UntypedHandle> runChainSequence(uint32_t loaderThreads) {
    ServerFixture fixture(loaderThreads);

    fixture.writeChain();
    fixture.write("p.chain", "a.txt");
    fixture.write("q.chain", "b.chain");
    fixture.write("r.chain", "s.txt");
    fixture.write("s.txt", "sigma");

    std::vector<oly::assets::UntypedHandle> handles;

    handles.push_back(fixture.server.load<Chain>("r.chain").untyped);
    handles.push_back(fixture.server.load<Chain>("c.chain").untyped);
    handles.push_back(fixture.server.load<Chain>("p.chain").untyped);
    fixture.step();
    fixture.server.release(handles[0]);
    handles.push_back(fixture.server.load<Chain>("q.chain").untyped);
    fixture.stepUntilIdle();

    for (const oly::assets::UntypedHandle handle : {handles[1], handles[2], handles[3]}) {
      const oly::assets::Handle<Chain> parent = oly::assets::typed<Chain>(handle);
      const Chain* chain = fixture.world.resource<oly::assets::Assets<Chain>>().get(parent);
      const bool nextIsChain = chain->next.ends_with(".chain");

      handles.push_back(nextIsChain ? fixture.server.dependency<Chain>(parent, 0).untyped : fixture.server.dependency<Text>(parent, 0).untyped);
    }

    return handles;
  }

}

TEST_CASE("a parent is loaded with its dependencies only when the whole chain is") {
  ServerFixture fixture;

  fixture.writeChain();

  const oly::assets::Handle<Chain> head = fixture.server.load<Chain>("c.chain");

  fixture.step();
  fixture.step();

  const oly::assets::LoadState middle = fixture.server.stateWithDependencies(head.untyped);

  fixture.stepUntilIdle();

  CHECK(fixture.server.state(head.untyped) == oly::assets::LoadState::Loaded);
  CHECK(middle == oly::assets::LoadState::Loading);
  CHECK(fixture.server.stateWithDependencies(head.untyped) == oly::assets::LoadState::Loaded);
}

TEST_CASE("dependOn returns the index that dependency reads the handle at") {
  ServerFixture fixture;

  fixture.writeChain();

  const oly::assets::Handle<Chain> head = fixture.server.load<Chain>("c.chain");

  fixture.stepUntilIdle();

  const Chain* chain = fixture.world.resource<oly::assets::Assets<Chain>>().get(head);
  const oly::assets::Handle<Chain> middle = fixture.server.dependency<Chain>(head, chain->dependencyIndex);
  const oly::assets::Handle<Text> leaf = fixture.server.dependency<Text>(middle, 0);

  CHECK(chain->dependencyIndex == 0);
  CHECK(fixture.server.path(middle.untyped) == "b.chain");
  CHECK(fixture.server.path(leaf.untyped) == "a.txt");
  CHECK(fixture.world.resource<oly::assets::Assets<Text>>().get(leaf)->value == "alpha");
  CHECK(fixture.server.leaseCount(middle.untyped) == 1);
}

TEST_CASE("a failed leaf fails the head with its dependencies while the head itself stays loaded") {
  ServerFixture fixture;

  fixture.write("c.chain", "b.chain");
  fixture.write("b.chain", "missing.txt");

  const oly::assets::Handle<Chain> head = fixture.server.load<Chain>("c.chain");

  fixture.stepUntilIdle();

  CHECK(fixture.server.state(head.untyped) == oly::assets::LoadState::Loaded);
  CHECK(fixture.server.stateWithDependencies(head.untyped) == oly::assets::LoadState::Failed);
}

TEST_CASE("releasing the head frees the whole chain, and a dependency the game also loaded stays") {
  ServerFixture fixture;

  fixture.writeChain();

  const oly::assets::Handle<Chain> head = fixture.server.load<Chain>("c.chain");
  const oly::assets::Handle<Text> leafOfGame = fixture.server.load<Text>("a.txt");

  fixture.stepUntilIdle();

  const oly::assets::Handle<Chain> middle = fixture.server.dependency<Chain>(head, 0);
  const oly::assets::Handle<Text> leaf = fixture.server.dependency<Text>(middle, 0);
  const uint32_t leafLeasesBeforeRelease = fixture.server.leaseCount(leaf.untyped);

  fixture.server.release(head.untyped);
  fixture.stepUntilIdle();

  CHECK(leaf == leafOfGame);
  CHECK(leafLeasesBeforeRelease == 2);
  CHECK(fixture.server.state(head.untyped) == oly::assets::LoadState::NotLoaded);
  CHECK(fixture.server.state(middle.untyped) == oly::assets::LoadState::NotLoaded);
  CHECK(fixture.server.state(leafOfGame.untyped) == oly::assets::LoadState::Loaded);
  CHECK(fixture.server.leaseCount(leafOfGame.untyped) == 1);
  CHECK(fixture.server.liveAssetCount() == 1);
}

TEST_CASE("two parents loading one dependency share its handle with a dependency count of 2") {
  ServerFixture fixture;

  fixture.write("p.chain", "a.txt");
  fixture.write("q.chain", "a.txt");
  fixture.write("a.txt", "alpha");

  const oly::assets::Handle<Chain> first = fixture.server.load<Chain>("p.chain");
  const oly::assets::Handle<Chain> second = fixture.server.load<Chain>("q.chain");

  fixture.stepUntilIdle();

  const oly::assets::Handle<Text> dependencyOfFirst = fixture.server.dependency<Text>(first, 0);
  const oly::assets::Handle<Text> dependencyOfSecond = fixture.server.dependency<Text>(second, 0);

  CHECK(dependencyOfFirst == dependencyOfSecond);
  CHECK(fixture.server.leaseCount(dependencyOfFirst.untyped) == 2);
  CHECK(fixture.server.liveAssetCount() == 3);
}

TEST_CASE("dependency slots are the same with 0, 1 and 4 loader threads") {
  const std::vector<oly::assets::UntypedHandle> withoutThreads = runChainSequence(0);

  const std::vector<oly::assets::UntypedHandle> withOneThread = runChainSequence(1);
  const std::vector<oly::assets::UntypedHandle> withFourThreads = runChainSequence(4);

  CHECK(withOneThread == withoutThreads);
  CHECK(withFourThreads == withoutThreads);
}

TEST_CASE("a cycle loads both members and stateWithDependencies returns") {
  ServerFixture fixture;

  fixture.write("x.chain", "y.chain");
  fixture.write("y.chain", "x.chain");

  const oly::assets::Handle<Chain> first = fixture.server.load<Chain>("x.chain");

  fixture.stepUntilIdle();

  const oly::assets::Handle<Chain> second = fixture.server.dependency<Chain>(first, 0);

  CHECK(fixture.server.state(first.untyped) == oly::assets::LoadState::Loaded);
  CHECK(fixture.server.state(second.untyped) == oly::assets::LoadState::Loaded);
  CHECK(fixture.server.dependency<Chain>(second, 0) == first);
  CHECK(fixture.server.stateWithDependencies(first.untyped) == oly::assets::LoadState::Loaded);
}

TEST_CASE("a dependency whose owner released it in the step of its load stays alive and loads") {
  ServerFixture fixture;

  fixture.write("a.txt", "alpha");
  fixture.write("p.chain", "a.txt");

  const oly::assets::Handle<Text> leafOfGame = fixture.server.load<Text>("a.txt");
  const oly::assets::Handle<Chain> parent = fixture.server.load<Chain>("p.chain");

  fixture.server.release(leafOfGame.untyped);

  fixture.step();

  const oly::assets::Handle<Text> leaf = fixture.server.dependency<Text>(parent, 0);

  CHECK(leaf == leafOfGame);
  CHECK(fixture.server.state(leaf.untyped) == oly::assets::LoadState::Loaded);
  CHECK(hasEvent(fixture.server, leaf.untyped, oly::assets::AssetEventKind::Loaded));
  CHECK(fixture.world.resource<oly::assets::Assets<Text>>().get(leaf)->value == "alpha");
  CHECK(fixture.server.leaseCount(leaf.untyped) == 1);
  CHECK(fixture.server.stateWithDependencies(parent.untyped) == oly::assets::LoadState::Loaded);
}

TEST_CASE("a dependency path with no loader fails the parent with its dependencies, not the parent itself") {
  ServerFixture fixture;

  fixture.write("p.chain", "a.bin");

  const oly::assets::Handle<Chain> parent = fixture.server.load<Chain>("p.chain");

  fixture.stepUntilIdle();

  const std::string_view error = fixture.server.error(parent.untyped);

  CHECK(fixture.server.state(parent.untyped) == oly::assets::LoadState::Loaded);
  CHECK(fixture.server.stateWithDependencies(parent.untyped) == oly::assets::LoadState::Failed);
  CHECK(error.contains("p.chain"));
  CHECK(error.contains("a.bin"));
  CHECK(error.contains("no loader"));
  CHECK(fixture.server.dependency<Text>(parent, 0).isNull());
  CHECK(fixture.server.liveAssetCount() == 1);
}

TEST_CASE("a dependency path loaded as another type fails the parent with its dependencies and sends a Failed event") {
  ServerFixture fixture;

  fixture.write("a.txt", "alpha");
  fixture.write("m.any", "a.txt");

  const oly::assets::Handle<Text> leafOfGame = fixture.server.load<Text>("a.txt");

  const oly::assets::Handle<Chain> parent = fixture.server.load<Chain>("m.any");

  fixture.step();

  const bool failedEvent = hasEvent(fixture.server, parent.untyped, oly::assets::AssetEventKind::Failed);

  fixture.stepUntilIdle();

  const std::string_view error = fixture.server.error(parent.untyped);

  CHECK(failedEvent);
  CHECK(fixture.server.state(parent.untyped) == oly::assets::LoadState::Loaded);
  CHECK(fixture.server.stateWithDependencies(parent.untyped) == oly::assets::LoadState::Failed);
  CHECK(error.contains("m.any"));
  CHECK(error.contains("a.txt"));
  CHECK(error.contains("dependencies_test::Text"));
  CHECK(fixture.server.dependency<Chain>(parent, 0).isNull());
  CHECK(fixture.server.leaseCount(leafOfGame.untyped) == 1);
}

TEST_CASE("a failed parent requests none of its dependencies") {
  ServerFixture fixture;

  fixture.write("a.txt", "alpha");
  fixture.write("c.broken", "");

  const oly::assets::Handle<Chain> parent = fixture.server.load<Chain>("c.broken");

  fixture.stepUntilIdle();

  CHECK(fixture.server.state(parent.untyped) == oly::assets::LoadState::Failed);
  CHECK(fixture.server.error(parent.untyped) == "broken c.broken");
  CHECK(fixture.server.liveAssetCount() == 1);
  CHECK(fixture.server.loadsInFlight() == 0);
}
