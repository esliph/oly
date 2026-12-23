#include <benchmark/benchmark.h>

#include <cstdint>
#include <string_view>

#include "oly/app/engine.hpp"
#include "oly/app/host_devices.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/canvas2d/canvas.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/native_host/window.hpp"
#include "oly/render2d/plugin.hpp"

namespace {

  constexpr int Width = 320;
  constexpr int Height = 200;
  constexpr uint32_t VerticesPerQuad = 4;

  struct Load {
    uint32_t vertices = 0;
  };

  // Quads of 2 units on a lattice over the logical area, so the fill rate stays small beside the vertex work.
  void extractQuads(oly::app::FrameRes<const Load> load, oly::app::ExtractInto<oly::render2d::TriangleList> triangles) {
    oly::canvas2d::Canvas canvas(*triangles);

    const uint32_t count = load->vertices / VerticesPerQuad;

    for (uint32_t index = 0; index < count; ++index) {
      const float x = static_cast<float>(index % Width);
      const float y = static_cast<float>(index / Width % Height);

      canvas.quad({{x, y}, {x + 2.0f, y}, {x + 2.0f, y + 2.0f}, {x, y + 2.0f}}, {255, 0, 0, 255});
    }
  }

  double lastNanosecondsOf(const oly::app::Engine& engine, std::string_view name) {
    for (const oly::app::SystemTiming& timing : engine.systemTimings()) {
      if (timing.name == name) {
        return static_cast<double>(timing.nanoseconds);
      }
    }

    return 0.0;
  }

  void BM_Frame(benchmark::State& state) {
    oly::ecs::World world;
    oly::app::Engine engine(world);

    oly::native_host::installWindow(engine, oly::native_host::Window({"canvas2d bench", Width, Height})).setLogicalSize({Width, Height});
    engine.installPlugin<oly::essentials2d::Plugin>();
    engine.installPlugin<oly::render2d::Plugin>();
    engine.frameResource<oly::app::DisplaySettings>().vsync = false;
    engine.insertFrameResource(Load{static_cast<uint32_t>(state.range(0))});
    engine.addSystem<&extractQuads>(oly::app::Extract{}, "bench.extractQuads");

    engine.frame(0.0);
    engine.setTimingEnabled(true);

    const oly::render2d::Statistics& statistics = engine.frameResource<oly::render2d::Statistics>();
    double now = 0.0;
    double extractNanoseconds = 0.0;
    double renderNanoseconds = 0.0;

    for (auto _ : state) {
      now += engine.fixedDeltaTime();
      engine.frame(now);

      extractNanoseconds += lastNanosecondsOf(engine, "bench.extractQuads");
      renderNanoseconds += static_cast<double>(statistics.renderNanoseconds);
    }

    state.counters["extractNanoseconds"] = benchmark::Counter(extractNanoseconds, benchmark::Counter::kAvgIterations);
    state.counters["renderNanoseconds"] = benchmark::Counter(renderNanoseconds, benchmark::Counter::kAvgIterations);
  }

  BENCHMARK(BM_Frame)->Arg(1000)->Arg(10000)->Arg(100000)->Arg(1000000)->Unit(benchmark::kMillisecond)->UseRealTime();

}

BENCHMARK_MAIN();
