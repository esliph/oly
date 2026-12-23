// Each case violates a contract of text2d and must trigger OLY_ASSERT with the required substrings; only compiled with
// asserts enabled. Same protocol as the app contract_death.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <vector>

#include "oly/assets/memory_source.hpp"
#include "oly/assets/server.hpp"
#include "oly/canvas2d/canvas.hpp"
#include "oly/core/assert.hpp"
#include "oly/ecs/world.hpp"
#include "oly/text2d/font.hpp"
#include "oly/text2d/text.hpp"
#include "oly/text2d/writer.hpp"

namespace {

  using namespace oly::text2d;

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

  void measureSizeZero() {
    const Font font{.pixels = 10.0f};

    measure(font, "A", {.size = 0.0f});
  }

  void writeSizeZero() {
    oly::ecs::World world;
    oly::assets::MemorySource source;
    oly::assets::AssetServer server(world, {.loaderThreads = 0, .deterministic = true}, [&] { return &source; });
    oly::render2d::TriangleList triangles;
    oly::canvas2d::Canvas canvas(triangles);
    const oly::assets::Assets<Font> fonts;

    Writer(canvas, server, fonts).write({}, "A", {0.0f, 0.0f}, {.size = 0.0f});
  }

  void measureSizeInfinite() {
    const Font font{.pixels = 10.0f};

    measure(font, "A", {.size = std::numeric_limits<float>::infinity()});
  }

  void writeSizeInfinite() {
    oly::ecs::World world;
    oly::assets::MemorySource source;
    oly::assets::AssetServer server(world, {.loaderThreads = 0, .deterministic = true}, [&] { return &source; });
    oly::render2d::TriangleList triangles;
    oly::canvas2d::Canvas canvas(triangles);
    const oly::assets::Assets<Font> fonts;

    Writer(canvas, server, fonts).write({}, "A", {0.0f, 0.0f}, {.size = std::numeric_limits<float>::infinity()});
  }

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };

}

int main(int argumentCount, char** arguments) {
  if (argumentCount != 2) {
    std::fprintf(stderr, "usage: %s <case>\n", arguments[0]);
    return 64;
  }

  oly::core::setAssertHandler(handler);

  const std::vector<Case> cases = {
    {"measure_size_zero", measureSizeZero, {"measure: size=0 is not a finite size above 0"}},
    {"write_size_zero", writeSizeZero, {"write: size=0 is not a finite size above 0"}},
    {"measure_size_infinite", measureSizeInfinite, {"measure: size=inf is not a finite size above 0"}},
    {"write_size_infinite", writeSizeInfinite, {"write: size=inf is not a finite size above 0"}},
  };

  for (const Case& deathCase : cases) {
    if (std::strcmp(deathCase.name, arguments[1]) == 0) {
      g_required = &deathCase.required;
      deathCase.run();
      std::fprintf(stderr, "the case ended without an assert\n");
      return 1;
    }
  }

  std::fprintf(stderr, "unknown case: %s\n", arguments[1]);
  return 64;
}
