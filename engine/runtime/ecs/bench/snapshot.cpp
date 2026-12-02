#include <benchmark/benchmark.h>

#include <cstdint>
#include <memory>
#include <vector>

#include "common.hpp"
#include "oly/ecs/world.hpp"

namespace {
  using oly::ecs::Entity;
  using oly::ecs::World;

  constexpr int kArchetypeCount = 8;

  template <int I>
  Entity spawnInto(World& world) {
    return world.spawn(Component<0>{0}, Component<I + 1>{0});
  }

  Entity spawnInto(World& world, int archetype) {
    switch (archetype) {
      case 0:
        return spawnInto<0>(world);
      case 1:
        return spawnInto<1>(world);
      case 2:
        return spawnInto<2>(world);
      case 3:
        return spawnInto<3>(world);
      case 4:
        return spawnInto<4>(world);
      case 5:
        return spawnInto<5>(world);
      case 6:
        return spawnInto<6>(world);
      default:
        return spawnInto<7>(world);
    }
  }

  void BM_WorldImage(benchmark::State& state) {
    auto world = std::make_unique<World>();
    std::vector<Entity> entities;
    entities.reserve(static_cast<size_t>(state.range(0)));

    for (int64_t i = 0; i < state.range(0); ++i) {
      entities.push_back(spawnInto(*world, static_cast<int>(i % kArchetypeCount)));
    }

    for (size_t i = 0; i < entities.size(); i += 10) {
      world->destroy(entities[i]);
    }

    for (auto _ : state) {
      benchmark::DoNotOptimize(world->image());
    }
  }
} // namespace

BENCHMARK(BM_WorldImage)->Arg(1000)->Arg(100000)->Unit(benchmark::kMicrosecond);

BENCHMARK_MAIN();
