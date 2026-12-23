#include <benchmark/benchmark.h>

#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/physics2d/plugin.hpp"
#include "oly/physics2d/schema.generated.hpp"
#include "oly/shapes2d/geometry.hpp"

namespace {

  constexpr float Radius = 2.0f;
  constexpr float Spacing = 3.0f;

  oly::app::EngineConfig configWithThreads(uint32_t threadCount) {
    oly::app::EngineConfig config;
    config.threadCount = threadCount;

    return config;
  }

  // One frame is one fixed step.
  struct Scene {
    oly::ecs::World world;
    oly::app::Engine engine;
    double now = 0.0;

    explicit Scene(uint32_t threadCount)
      : engine(world, configWithThreads(threadCount)) {
      engine.declareEvent<oly::physics2d::ContactBegan>();
      engine.declareEvent<oly::physics2d::ContactEnded>();

      engine.installPlugin<oly::essentials2d::Plugin>();
      engine.installPlugin<oly::physics2d::Plugin>();

      engine.frame(0.0);
    }

    void step() {
      now += engine.fixedDeltaTime();
      engine.frame(now);
    }
  };

  // A lattice of spacing 3 with a jitter of +-1.5, from a fixed seed, so a collider touches about two others.
  std::vector<oly::essentials2d::Position> latticePositions(uint32_t count) {
    std::mt19937 generator(7);
    const auto columns = static_cast<uint32_t>(std::ceil(std::sqrt(static_cast<double>(count))));
    std::vector<oly::essentials2d::Position> positions;

    for (uint32_t index = 0; index < count; ++index) {
      const float jitterX = static_cast<float>(generator() % 301) / 100.0f - 1.5f;
      const float jitterY = static_cast<float>(generator() % 301) / 100.0f - 1.5f;

      positions.push_back(oly::essentials2d::Position{static_cast<float>(index % columns) * Spacing + jitterX, static_cast<float>(index / columns) * Spacing + jitterY});
    }

    return positions;
  }

}

static void BM_StepWithColliders(benchmark::State& state) {
  const auto colliderCount = static_cast<uint32_t>(state.range(0));

  Scene scene(static_cast<uint32_t>(state.range(1)));

  for (const oly::essentials2d::Position& position : latticePositions(colliderCount)) {
    scene.world.spawn(position, oly::essentials2d::Rotation{0.0f}, oly::shapes2d::CircleShape{oly::shapes2d::Circle{Radius}}, oly::physics2d::Collider{UINT32_MAX, UINT32_MAX});
  }

  scene.step();

  for (auto _ : state) {
    scene.step();
  }

  state.counters["per_collider"] = benchmark::Counter(static_cast<double>(colliderCount), benchmark::Counter::kIsIterationInvariantRate | benchmark::Counter::kInvert);
  state.counters["contacts"] = static_cast<double>(scene.world.resource<oly::physics2d::Contacts>().pairs().size());
}

static void BM_StepWithoutColliders(benchmark::State& state) {
  const auto colliderCount = static_cast<uint32_t>(state.range(0));

  Scene scene(static_cast<uint32_t>(state.range(1)));

  for (const oly::essentials2d::Position& position : latticePositions(colliderCount)) {
    scene.world.spawn(position, oly::essentials2d::Rotation{0.0f}, oly::shapes2d::CircleShape{oly::shapes2d::Circle{Radius}});
  }

  scene.step();

  for (auto _ : state) {
    scene.step();
  }

  state.counters["per_collider"] = benchmark::Counter(static_cast<double>(colliderCount), benchmark::Counter::kIsIterationInvariantRate | benchmark::Counter::kInvert);
}

static void BM_AllPairs(benchmark::State& state) {
  const auto colliderCount = static_cast<uint32_t>(state.range(0));
  std::vector<oly::shapes2d::WorldCircle> circles;

  for (const oly::essentials2d::Position& position : latticePositions(colliderCount)) {
    circles.push_back(oly::shapes2d::WorldCircle{position.x, position.y, Radius});
  }

  for (auto _ : state) {
    uint64_t touching = 0;

    for (size_t first = 0; first < circles.size(); ++first) {
      for (size_t second = first + 1; second < circles.size(); ++second) {
        touching += oly::shapes2d::overlaps(circles[first], circles[second]) ? 1 : 0;
      }
    }

    benchmark::DoNotOptimize(touching);
  }

  state.counters["per_collider"] = benchmark::Counter(static_cast<double>(circles.size()), benchmark::Counter::kIsIterationInvariantRate | benchmark::Counter::kInvert);
}

BENCHMARK(BM_StepWithColliders)->ArgsProduct({{1000, 10000, 100000}, {1, 8}})->Unit(benchmark::kMillisecond);
BENCHMARK(BM_StepWithoutColliders)->ArgsProduct({{1000, 10000, 100000}, {1, 8}})->Unit(benchmark::kMillisecond);
BENCHMARK(BM_AllPairs)->Arg(1000)->Arg(10000)->Unit(benchmark::kMillisecond);

BENCHMARK_MAIN();
