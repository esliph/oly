#include <benchmark/benchmark.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "oly/assets/memory_source.hpp"
#include "oly/assets/server.hpp"
#include "oly/canvas2d/canvas.hpp"
#include "oly/ecs/world.hpp"
#include "oly/render2d/atlas.hpp"
#include "oly/text2d/font.hpp"
#include "oly/text2d/writer.hpp"

namespace {

  constexpr const char* FontFile = "font.ttf";
  constexpr uint32_t LettersPerLine = 80;

  std::vector<std::byte> readFont() {
    std::ifstream file(OLY_TEXT2D_BENCH_FONT, std::ios::binary);
    const std::string content{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};

    if (content.empty()) {
      std::fprintf(stderr, "cannot read %s\n", OLY_TEXT2D_BENCH_FONT);
      std::exit(1);
    }

    const auto* bytes = reinterpret_cast<const std::byte*>(content.data());

    return {bytes, bytes + content.size()};
  }

  struct Loading {
    oly::ecs::World world;
    oly::assets::MemorySource source;
    oly::assets::AssetServer server;

    explicit Loading(const std::vector<std::byte>& font)
      : server(world, {.loaderThreads = 0, .deterministic = true}, [this] { return &source; }) {
      oly::text2d::registerFontLoaders(server);
      source.write(FontFile, font);
    }

    oly::assets::Handle<oly::text2d::Font> load(int64_t pixels) {
      const auto handle = server.load<oly::text2d::Font>(std::string(FontFile) + "#" + std::to_string(pixels));
      server.applyLeases({});
      server.waitForLoads();

      return handle;
    }
  };

  // Every character draws, so the text has this many letters; line breaks are not counted.
  std::string textOf(int64_t letterCount) {
    std::string text;

    for (int64_t letter = 0; letter < letterCount; ++letter) {
      if (letter != 0 && letter % LettersPerLine == 0) {
        text.push_back('\n');
      }

      text.push_back(static_cast<char>('A' + letter % 26));
    }

    return text;
  }

  void BM_LoadLatin1(benchmark::State& state) {
    const std::vector<std::byte> font = readFont();

    for (auto _ : state) {
      Loading loading(font);
      benchmark::DoNotOptimize(loading.load(state.range(0)));
    }
  }

  void BM_Write(benchmark::State& state) {
    Loading loading(readFont());
    const auto font = loading.load(20);
    const auto& fonts = loading.world.resource<oly::assets::Assets<oly::text2d::Font>>();
    const std::string text = textOf(state.range(0));
    oly::render2d::TriangleList triangles;

    for (auto _ : state) {
      triangles.vertices.clear();
      triangles.indices.clear();
      triangles.batches.clear();

      oly::canvas2d::Canvas canvas(triangles);
      oly::text2d::Writer writer(canvas, loading.server, fonts);
      writer.write(font, text, {0.0f, 20.0f});

      benchmark::DoNotOptimize(triangles.vertices.data());
    }

    state.SetItemsProcessed(state.iterations() * state.range(0));
  }

}

BENCHMARK(BM_LoadLatin1)->Arg(20)->Arg(40)->Arg(96)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_Write)->Arg(1000)->Arg(10000)->Unit(benchmark::kMicrosecond);

BENCHMARK_MAIN();
