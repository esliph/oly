// Each case violates a contract of the asset server and must trigger OLY_ASSERT with the required substrings; only
// compiled with asserts enabled. Same protocol as the app contract_death.
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <vector>

#include "oly/assets/loader.hpp"
#include "oly/assets/memory_source.hpp"
#include "oly/assets/server.hpp"
#include "oly/core/assert.hpp"
#include "oly/ecs/world.hpp"

namespace assets_death {
  struct Note {
    int value = 0;
  };
}

template <>
struct oly::core::Identity<assets_death::Note> {
  static constexpr std::string_view qualifiedName = "assets_death::Note";
};

namespace {
  using namespace oly::assets;

  const std::vector<const char*>* g_required = nullptr;

  void handler(const char* message) noexcept {
    std::fprintf(stderr, "%s\n", message);

    if (g_required) {
      for (const char* needle : *g_required) {
        if (!std::strstr(message, needle)) {
          std::fprintf(stderr, "message missing the required substring: \"%s\"\n", needle);
          std::fflush(stderr);
          std::_Exit(2);
        }
      }
    }

    std::fflush(stderr);
    std::_Exit(0);
  }

  bool loadNote(LoadContext&, assets_death::Note&) {
    return true;
  }

  struct Fixture {
    oly::ecs::World world;
    MemorySource source;
    AssetServer server;

    Fixture()
      : server(world, {.loaderThreads = 0, .deterministic = true}, [this] { return &source; }) {
      source.write("a.txt", {std::byte{1}});
      server.registerLoader<assets_death::Note>(".txt", loadNote);
    }

    void step() {
      server.applyLeases({});
      server.update();
    }
  };

  void loadWithoutLoader() {
    Fixture fixture;
    fixture.server.load<assets_death::Note>("a.bin");
  }

  void loadWithoutSource() {
    oly::ecs::World world;
    AssetServer server(world, {.loaderThreads = 0, .deterministic = true}, [] { return static_cast<AssetSource*>(nullptr); });
    server.registerLoader<assets_death::Note>(".txt", loadNote);
    server.load<assets_death::Note>("a.txt");
  }

  void releaseBelowZero() {
    Fixture fixture;
    const Handle<assets_death::Note> handle = fixture.server.load<assets_death::Note>("a.txt");
    fixture.step();
    fixture.server.release(handle.untyped);
    fixture.server.release(handle.untyped);
    fixture.server.applyLeases({});
  }

  void releaseStaleHandle() {
    Fixture fixture;
    const Handle<assets_death::Note> handle = fixture.server.load<assets_death::Note>("a.txt");
    fixture.server.release(handle.untyped);
    fixture.step();
    fixture.server.release(handle.untyped);
  }

  void registerExtensionTwice() {
    Fixture fixture;
    fixture.server.registerLoader<assets_death::Note>(".txt", loadNote);
  }

  void registerAfterLoad() {
    Fixture fixture;
    fixture.server.load<assets_death::Note>("a.txt");
    fixture.server.registerLoader<assets_death::Note>(".note", loadNote);
  }

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };
}

int main(int argumentCount, char** arguments) {
  if (argumentCount != 2) {
    std::fprintf(stderr, "usage: assets_contract_death <case>\n");
    return 64;
  }

  static const std::vector<Case> cases = {
    {"load_without_loader", loadWithoutLoader, {"load", "a.bin", "assets_death::Note", "no loader"}},
    {"load_without_source", loadWithoutSource, {"load", "a.txt", "assets_death::Note", "no asset source"}},
    {"release_below_zero", releaseBelowZero, {"applyLeases", "0:1", "a.txt", "below 0"}},
    {"release_stale_handle", releaseStaleHandle, {"release", "0:1", "stale"}},
    {"register_extension_twice", registerExtensionTwice, {"registerLoader", ".txt", "assets_death::Note", "already registered"}},
    {"register_after_load", registerAfterLoad, {"registerLoader", ".note", "assets_death::Note", "after the first load"}},
  };

  for (const Case& deathCase : cases) {
    if (std::strcmp(deathCase.name, arguments[1]) == 0) {
      g_required = &deathCase.required;
      oly::core::setAssertHandler(handler);
      deathCase.run();
      std::fprintf(stderr, "case \"%s\" ended without an assert\n", arguments[1]);
      return 1;
    }
  }

  std::fprintf(stderr, "unknown case \"%s\"\n", arguments[1]);
  return 64;
}
