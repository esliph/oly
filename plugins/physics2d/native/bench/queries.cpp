#include <benchmark/benchmark.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <random>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/physics2d/plugin.hpp"
#include "oly/physics2d/schema.generated.hpp"
#include "oly/shapes2d/geometry.hpp"

namespace {

  constexpr float Radius = 2.0f;
  constexpr float Spacing = 3.0f;
  constexpr float CellSize = 4.0f;
  constexpr float ShortRayDistance = 12.0f;
  constexpr float WideSide = 40.0f;
  constexpr uint32_t ColliderCount = 100000;
  constexpr uint32_t ProbeCount = 10000;
  constexpr uint32_t DirectQueryCount = 1000;

  enum class ProbeKind {
    Off,
    Raycast,
    Overlap,
  };

  struct ProbeMode {
    ProbeKind kind = ProbeKind::Off;
  };

  struct Probe {
    uint32_t index;
    float originX;
    float originY;
    float directionX;
    float directionY;
  };

  struct ProbeTiming {
    double seconds = 0.0;
  };

  struct ProbeBuffers {
    std::vector<std::vector<oly::ecs::Entity>> overlapping;
    std::vector<float> distances;
  };

  oly::app::EngineConfig configWithThreads(uint32_t threadCount) {
    oly::app::EngineConfig config;
    config.threadCount = threadCount;

    return config;
  }

  void runProbes(oly::app::Query<const Probe> probes, oly::app::Res<const oly::physics2d::ColliderIndex> index, oly::app::Res<const ProbeMode> mode, oly::app::Res<ProbeBuffers> buffers, oly::app::Res<ProbeTiming> timing) {
    if (mode->kind == ProbeKind::Off) {
      return;
    }

    const bool raycasting = mode->kind == ProbeKind::Raycast;
    const auto start = std::chrono::steady_clock::now();

    probes.eachParallel([&](oly::app::BlockContext<oly::app::NoOutput>&, const Probe& probe) {
      if (raycasting) {
        const std::optional<oly::physics2d::RaycastHit> hit = index->raycast(oly::shapes2d::Ray{probe.originX, probe.originY, probe.directionX, probe.directionY}, ShortRayDistance, UINT32_MAX);

        buffers->distances[probe.index] = hit ? hit->distance : -1.0f;
      } else {
        buffers->overlapping[probe.index].clear();
        index->overlapping(oly::shapes2d::WorldCircle{probe.originX, probe.originY, Radius}, UINT32_MAX, buffers->overlapping[probe.index]);
      }
    });

    timing->seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  }

  // One frame is one fixed step.
  struct Scene {
    oly::ecs::World world;
    oly::app::Engine engine;
    double now = 0.0;

    explicit Scene(uint32_t threadCount)
      : engine(world, configWithThreads(threadCount)) {
      ProbeBuffers buffers;
      buffers.overlapping.resize(ProbeCount);
      buffers.distances.resize(ProbeCount);

      for (std::vector<oly::ecs::Entity>& found : buffers.overlapping) {
        found.reserve(64);
      }

      world.insertResource(ProbeMode{});
      world.insertResource(ProbeTiming{});
      world.insertResource(std::move(buffers));

      engine.declareEvent<oly::physics2d::ContactBegan>();
      engine.declareEvent<oly::physics2d::ContactEnded>();

      engine.installPlugin<oly::essentials2d::Plugin>();
      engine.installPlugin<oly::physics2d::Plugin>();

      engine.addSystem<&runProbes>(oly::app::UpdateAfter{}, "bench.runProbes");
      world.resource<oly::physics2d::ColliderSettings>().cellSize = CellSize;

      engine.frame(0.0);
    }

    void step() {
      now += engine.fixedDeltaTime();
      engine.frame(now);
    }
  };

  float extentOf(uint32_t count) {
    return std::ceil(std::sqrt(static_cast<float>(count))) * Spacing;
  }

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

  std::vector<Probe> makeProbes(uint32_t probeCount, float extent) {
    std::mt19937 generator(11);
    std::vector<Probe> probes;

    for (uint32_t index = 0; index < probeCount; ++index) {
      const float originX = static_cast<float>(generator() % 100001) / 100000.0f * extent;
      const float originY = static_cast<float>(generator() % 100001) / 100000.0f * extent;
      const float angle = static_cast<float>(generator() % 62832) / 10000.0f;

      probes.push_back(Probe{index, originX, originY, std::cos(angle), std::sin(angle)});
    }

    return probes;
  }

  void populate(Scene& scene, ProbeKind kind) {
    for (const oly::essentials2d::Position& position : latticePositions(ColliderCount)) {
      scene.world.spawn(position, oly::essentials2d::Rotation{0.0f}, oly::shapes2d::CircleShape{oly::shapes2d::Circle{Radius}}, oly::physics2d::Collider{UINT32_MAX, UINT32_MAX});
    }

    for (const Probe& probe : makeProbes(ProbeCount, extentOf(ColliderCount))) {
      scene.world.spawn(probe);
    }

    scene.world.resource<ProbeMode>().kind = kind;

    scene.step();
  }

  void stepWith(benchmark::State& state, ProbeKind kind) {
    Scene scene(static_cast<uint32_t>(state.range(0)));

    populate(scene, kind);

    for (auto _ : state) {
      scene.step();

      benchmark::DoNotOptimize(scene.world.resource<ProbeBuffers>().distances.data());
      benchmark::ClobberMemory();
    }

    state.counters["per_query"] = benchmark::Counter(static_cast<double>(ProbeCount), benchmark::Counter::kIsIterationInvariantRate | benchmark::Counter::kInvert);
  }

  void setPerQueryCounter(benchmark::State& state) {
    state.counters["per_query"] = benchmark::Counter(static_cast<double>(DirectQueryCount), benchmark::Counter::kIsIterationInvariantRate | benchmark::Counter::kInvert);
  }

  void querySystemWith(benchmark::State& state, ProbeKind kind) {
    Scene scene(static_cast<uint32_t>(state.range(0)));

    populate(scene, kind);

    for (auto _ : state) {
      scene.step();

      state.SetIterationTime(scene.world.resource<ProbeTiming>().seconds);
    }

    state.counters["per_query"] = benchmark::Counter(static_cast<double>(ProbeCount), benchmark::Counter::kIsIterationInvariantRate | benchmark::Counter::kInvert);
  }

  void directRaycasts(benchmark::State& state, float maxDistance, uint32_t mask) {
    Scene scene(1);

    populate(scene, ProbeKind::Off);

    const std::vector<Probe> probes = makeProbes(DirectQueryCount, extentOf(ColliderCount));
    const auto& index = scene.world.resource<oly::physics2d::ColliderIndex>();
    uint32_t hitCount = 0;

    for (auto _ : state) {
      hitCount = 0;

      for (const Probe& probe : probes) {
        std::optional<oly::physics2d::RaycastHit> hit = index.raycast(oly::shapes2d::Ray{probe.originX, probe.originY, probe.directionX, probe.directionY}, maxDistance, mask);

        hitCount += hit ? 1 : 0;
        benchmark::DoNotOptimize(hit);
      }
    }

    setPerQueryCounter(state);
    state.counters["hits"] = static_cast<double>(hitCount);
  }

  void bruteRaycasts(benchmark::State& state, float maxDistance) {
    const auto count = static_cast<uint32_t>(state.range(0));
    std::vector<oly::shapes2d::WorldCircle> circles;

    for (const oly::essentials2d::Position& position : latticePositions(count)) {
      circles.push_back(oly::shapes2d::WorldCircle{position.x, position.y, Radius});
    }

    const std::vector<Probe> probes = makeProbes(DirectQueryCount, extentOf(count));

    for (auto _ : state) {
      for (const Probe& probe : probes) {
        const oly::shapes2d::Ray ray{probe.originX, probe.originY, probe.directionX, probe.directionY};
        std::optional<oly::shapes2d::RayHit> nearest;

        for (const oly::shapes2d::WorldCircle& circle : circles) {
          const std::optional<oly::shapes2d::RayHit> hit = oly::shapes2d::raycast(ray, maxDistance, circle);

          if (hit && (!nearest || hit->distance < nearest->distance)) {
            nearest = hit;
          }
        }

        benchmark::DoNotOptimize(nearest);
      }
    }

    setPerQueryCounter(state);
  }

}

static void BM_StepWithoutQueries(benchmark::State& state) {
  stepWith(state, ProbeKind::Off);
}

static void BM_StepWithRaycasts(benchmark::State& state) {
  stepWith(state, ProbeKind::Raycast);
}

static void BM_StepWithOverlaps(benchmark::State& state) {
  stepWith(state, ProbeKind::Overlap);
}

static void BM_ShortRaycasts(benchmark::State& state) {
  directRaycasts(state, ShortRayDistance, UINT32_MAX);
}

static void BM_LongRaycasts(benchmark::State& state) {
  directRaycasts(state, extentOf(ColliderCount) * std::numbers::sqrt2_v<float>, UINT32_MAX);
}

static void BM_FullWalkRaycasts(benchmark::State& state) {
  directRaycasts(state, extentOf(ColliderCount) * std::numbers::sqrt2_v<float>, 0);
}

static void BM_QuerySystemRaycasts(benchmark::State& state) {
  querySystemWith(state, ProbeKind::Raycast);
}

static void BM_QuerySystemOverlaps(benchmark::State& state) {
  querySystemWith(state, ProbeKind::Overlap);
}

static void BM_NarrowOverlaps(benchmark::State& state) {
  Scene scene(1);

  populate(scene, ProbeKind::Off);

  const std::vector<Probe> probes = makeProbes(DirectQueryCount, extentOf(ColliderCount));
  const auto& index = scene.world.resource<oly::physics2d::ColliderIndex>();
  std::vector<oly::ecs::Entity> found;

  found.reserve(64);

  for (auto _ : state) {
    for (const Probe& probe : probes) {
      found.clear();
      index.overlapping(oly::shapes2d::WorldCircle{probe.originX, probe.originY, Radius}, UINT32_MAX, found);

      benchmark::DoNotOptimize(found.data());
    }
  }

  setPerQueryCounter(state);
}

static void BM_WideOverlaps(benchmark::State& state) {
  Scene scene(1);

  populate(scene, ProbeKind::Off);

  const std::vector<Probe> probes = makeProbes(DirectQueryCount, extentOf(ColliderCount));
  const auto& index = scene.world.resource<oly::physics2d::ColliderIndex>();
  std::vector<oly::ecs::Entity> found;
  size_t foundCount = 0;

  for (auto _ : state) {
    foundCount = 0;

    for (const Probe& probe : probes) {
      found.clear();
      index.overlapping(oly::shapes2d::Aabb{probe.originX, probe.originY, probe.originX + WideSide, probe.originY + WideSide}, UINT32_MAX, found);
      foundCount += found.size();

      benchmark::DoNotOptimize(found.data());
    }
  }

  setPerQueryCounter(state);
  state.counters["found_per_query"] = static_cast<double>(foundCount) / static_cast<double>(DirectQueryCount);
}

static void BM_BruteForceRaycasts(benchmark::State& state) {
  bruteRaycasts(state, ShortRayDistance);
}

static void BM_BruteForceLongRaycasts(benchmark::State& state) {
  bruteRaycasts(state, extentOf(static_cast<uint32_t>(state.range(0))) * std::numbers::sqrt2_v<float>);
}

static void BM_BruteForceOverlaps(benchmark::State& state) {
  const auto count = static_cast<uint32_t>(state.range(0));
  std::vector<oly::shapes2d::WorldCircle> circles;

  for (const oly::essentials2d::Position& position : latticePositions(count)) {
    circles.push_back(oly::shapes2d::WorldCircle{position.x, position.y, Radius});
  }

  const std::vector<Probe> probes = makeProbes(DirectQueryCount, extentOf(count));
  std::vector<uint32_t> found;

  found.reserve(64);

  for (auto _ : state) {
    for (const Probe& probe : probes) {
      const oly::shapes2d::WorldCircle shape{probe.originX, probe.originY, Radius};

      found.clear();

      for (uint32_t index = 0; index < circles.size(); ++index) {
        if (oly::shapes2d::overlaps(shape, circles[index])) {
          found.push_back(index);
        }
      }

      benchmark::DoNotOptimize(found.data());
    }
  }

  setPerQueryCounter(state);
}

BENCHMARK(BM_StepWithoutQueries)->Arg(1)->Arg(0)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_StepWithRaycasts)->Arg(1)->Arg(0)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_StepWithOverlaps)->Arg(1)->Arg(0)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_QuerySystemRaycasts)->Arg(1)->Arg(0)->UseManualTime()->Unit(benchmark::kMillisecond);
BENCHMARK(BM_QuerySystemOverlaps)->Arg(1)->Arg(0)->UseManualTime()->Unit(benchmark::kMillisecond);
BENCHMARK(BM_ShortRaycasts)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_NarrowOverlaps)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_LongRaycasts)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_FullWalkRaycasts)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_WideOverlaps)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_BruteForceRaycasts)->Arg(10000)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_BruteForceLongRaycasts)->Arg(10000)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_BruteForceOverlaps)->Arg(10000)->Unit(benchmark::kMillisecond);

BENCHMARK_MAIN();
