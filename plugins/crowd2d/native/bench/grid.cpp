#include <benchmark/benchmark.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <random>
#include <vector>

#include "bounds_grid.hpp"
#include "oly/crowd2d/point_grid.hpp"
#include "oly/ecs/world.hpp"

namespace {

  constexpr float SearchRadius = 30.0f;

  struct Neighbour {
    float x;
    float y;
    float velocityX;
    float velocityY;
    oly::ecs::Entity entity;
  };

  using Table = oly::crowd2d::PointGrid<Neighbour>;
  using Bounds = oly::crowd2d::bench::BoundsGrid<Neighbour>;

  // Height 0 is a square; any other height is a strip with the same area.
  std::vector<Neighbour> makeAgents(const benchmark::State& state) {
    const auto agentCount = static_cast<uint32_t>(state.range(0));
    const auto neighbourCount = static_cast<float>(state.range(1));
    const auto stripHeight = static_cast<float>(state.range(2));

    const float area = static_cast<float>(agentCount) * std::numbers::pi_v<float> * SearchRadius * SearchRadius / neighbourCount;
    const float height = stripHeight > 0.0f ? stripHeight : std::sqrt(area);

    std::mt19937 generator(7);
    std::uniform_real_distribution<float> positionX(0.0f, area / height);
    std::uniform_real_distribution<float> positionY(0.0f, height);
    std::uniform_real_distribution<float> velocity(-60.0f, 60.0f);
    std::vector<Neighbour> agents;

    for (uint32_t index = 0; index < agentCount; ++index) {
      agents.push_back({positionX(generator), positionY(generator), velocity(generator), velocity(generator), oly::ecs::Entity{index, 0}});
    }

    return agents;
  }

  template <class Grid>
  void fill(Grid& grid, const std::vector<Neighbour>& agents) {
    grid.clear();

    for (const Neighbour& agent : agents) {
      grid.add(agent);
    }

    grid.build();
  }

  template <class Grid>
  uint64_t searchAll(const Grid& grid, const std::vector<Neighbour>& agents) {
    uint64_t found = 0;

    for (const Neighbour& agent : agents) {
      oly::math::Vector2 sum{0.0f, 0.0f};

      grid.forEachWithin(oly::math::vectorOf(agent), SearchRadius, [&](const Neighbour& other) {
        sum.x += other.velocityX;
        sum.y += other.velocityY;
        ++found;
      });

      benchmark::DoNotOptimize(sum);
    }

    return found;
  }

  template <class Grid>
  void buildGrid(benchmark::State& state) {
    const std::vector<Neighbour> agents = makeAgents(state);
    Grid grid(SearchRadius);

    for (auto _ : state) {
      fill(grid, agents);
      benchmark::ClobberMemory();
    }
  }

  template <class Grid>
  void searchGrid(benchmark::State& state) {
    const std::vector<Neighbour> agents = makeAgents(state);
    Grid grid(SearchRadius);
    uint64_t found = 0;

    fill(grid, agents);

    for (auto _ : state) {
      found = searchAll(grid, agents);
    }

    state.counters["found_per_search"] = static_cast<double>(found) / static_cast<double>(agents.size());
  }

  template <class Grid>
  void stepGrid(benchmark::State& state) {
    const std::vector<Neighbour> agents = makeAgents(state);
    Grid grid(SearchRadius);
    uint64_t found = 0;

    for (auto _ : state) {
      fill(grid, agents);
      found = searchAll(grid, agents);
    }

    state.counters["found_per_search"] = static_cast<double>(found) / static_cast<double>(agents.size());
  }

  void sceneArguments(benchmark::internal::Benchmark* registered) {
    registered->ArgsProduct({{3000, 26000}, {8, 32}, {0, 180, 30}})->Unit(benchmark::kMillisecond);
  }

}

BENCHMARK(buildGrid<Table>)->Name("BM_TableBuild")->Apply(sceneArguments);
BENCHMARK(buildGrid<Bounds>)->Name("BM_BoundsBuild")->Apply(sceneArguments);
BENCHMARK(searchGrid<Table>)->Name("BM_TableSearch")->Apply(sceneArguments);
BENCHMARK(searchGrid<Bounds>)->Name("BM_BoundsSearch")->Apply(sceneArguments);
BENCHMARK(stepGrid<Table>)->Name("BM_TableStep")->Apply(sceneArguments);
BENCHMARK(stepGrid<Bounds>)->Name("BM_BoundsStep")->Apply(sceneArguments);

BENCHMARK_MAIN();
