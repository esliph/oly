#include <benchmark/benchmark.h>

#include <cmath>
#include <cstdint>
#include <random>
#include <string_view>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/physics2d/plugin.hpp"
#include "oly/physics2d/schema.generated.hpp"
#include "oly/shapes2d/schema.generated.hpp"

namespace {

  constexpr float Radius = 2.0f;
  constexpr float Spacing = 3.0f;
  constexpr double NanosecondsPerMillisecond = 1.0e6;

  struct Home {
    float x;
    float y;
  };

  // Puts every body back where it started, so each measured step has the same contacts and the same corrections.
  void resetFromHome(oly::app::Query<oly::essentials2d::Position, oly::physics2d::Body, const Home> bodies) {
    bodies.each([](oly::essentials2d::Position& position, oly::physics2d::Body& body, const Home& home) {
      position = oly::essentials2d::Position{home.x, home.y};
      body = oly::physics2d::Body{0.0f, 0.0f};
    });
  }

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

      engine.addSystem<&resetFromHome>(oly::app::Update{}, "bench.resetFromHome");

      engine.frame(0.0);
      engine.setTimingEnabled(true);
    }

    void step() {
      now += engine.fixedDeltaTime();
      engine.frame(now);
    }

    double lastNanosecondsOf(std::string_view name) const {
      for (const oly::app::SystemTiming& timing : engine.systemTimings()) {
        if (timing.name == name) {
          return static_cast<double>(timing.nanoseconds);
        }
      }

      return 0.0;
    }
  };

  // A lattice of spacing 3 with a jitter of +-1.5, from a fixed seed, so a collider touches about two others.
  std::vector<Home> latticeHomes(uint32_t count) {
    std::mt19937 generator(7);
    const auto columns = static_cast<uint32_t>(std::ceil(std::sqrt(static_cast<double>(count))));
    std::vector<Home> homes;

    for (uint32_t index = 0; index < count; ++index) {
      const float jitterX = static_cast<float>(generator() % 301) / 100.0f - 1.5f;
      const float jitterY = static_cast<float>(generator() % 301) / 100.0f - 1.5f;

      homes.push_back(Home{static_cast<float>(index % columns) * Spacing + jitterX, static_cast<float>(index / columns) * Spacing + jitterY});
    }

    return homes;
  }

  void spawnBodies(Scene& scene, uint32_t count, bool sensors) {
    for (const Home& home : latticeHomes(count)) {
      const oly::ecs::Entity entity = scene.world.spawn(oly::essentials2d::Position{home.x, home.y}, oly::essentials2d::Rotation{0.0f}, oly::shapes2d::CircleShape{oly::shapes2d::Circle{Radius}}, oly::physics2d::Collider{UINT32_MAX, UINT32_MAX}, oly::physics2d::Body{0.0f, 0.0f}, home);

      if (sensors) {
        scene.world.add(entity, oly::physics2d::Sensor{});
      }
    }
  }

  void measureStep(benchmark::State& state, bool sensors) {
    const auto colliderCount = static_cast<uint32_t>(state.range(0));

    Scene scene(static_cast<uint32_t>(state.range(1)));

    double resolveNanoseconds = 0.0;
    double propagateNanoseconds = 0.0;

    spawnBodies(scene, colliderCount, sensors);
    scene.step();

    for (auto _ : state) {
      scene.step();

      resolveNanoseconds += scene.lastNanosecondsOf("physics2d.resolveContacts");
      propagateNanoseconds += scene.lastNanosecondsOf("physics2d.propagateCorrected");
    }

    const auto iterations = static_cast<double>(state.iterations());

    state.counters["per_collider"] = benchmark::Counter(static_cast<double>(colliderCount), benchmark::Counter::kIsIterationInvariantRate | benchmark::Counter::kInvert);
    state.counters["contacts"] = static_cast<double>(scene.world.resource<oly::physics2d::Contacts>().pairs().size());
    state.counters["resolveContacts_ms"] = resolveNanoseconds / iterations / NanosecondsPerMillisecond;
    state.counters["propagateCorrected_ms"] = propagateNanoseconds / iterations / NanosecondsPerMillisecond;
  }

}

static void BM_StepWithBodies(benchmark::State& state) {
  measureStep(state, false);
}

static void BM_StepWithSensors(benchmark::State& state) {
  measureStep(state, true);
}

BENCHMARK(BM_StepWithBodies)->ArgsProduct({{1000, 10000, 100000}, {1, 8}})->Unit(benchmark::kMillisecond);
BENCHMARK(BM_StepWithSensors)->ArgsProduct({{1000, 10000, 100000}, {1, 8}})->Unit(benchmark::kMillisecond);

BENCHMARK_MAIN();
