#include <doctest/doctest.h>

#include <algorithm>
#include <bit>
#include <cstdint>
#include <numbers>
#include <random>
#include <utility>
#include <vector>

#include "alloc_counter.hpp"
#include "collision_fixture.hpp"
#include "components.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/ecs/diagnostics.hpp"

namespace {
  using oly::physics2d::Body;

  constexpr uint32_t ColliderCount = 5000;
  constexpr uint32_t StepCount = 30;
  constexpr uint64_t FnvOffset = 14695981039346656037ull;
  constexpr uint64_t FnvPrime = 1099511628211ull;

  struct Label {
    uint32_t value;
  };

  struct Spec {
    uint32_t kind;
    float x;
    float y;
    float sizeA;
    float sizeB;
    float angle;
    float velocityX;
    float velocityY;
  };

  struct AllocationProbe {
    size_t before = 0;
    std::vector<size_t> differences;
  };

  std::vector<Spec> makeScene(bool moving) {
    std::mt19937 generator(7);
    std::vector<Spec> scene;

    for (uint32_t index = 0; index < ColliderCount; ++index) {
      Spec spec;

      spec.kind = index % 3;
      spec.x = static_cast<float>(generator() % 40001) / 100.0f;
      spec.y = static_cast<float>(generator() % 40001) / 100.0f;
      spec.sizeA = 1.0f + static_cast<float>(generator() % 301) / 100.0f;
      spec.sizeB = 1.0f + static_cast<float>(generator() % 301) / 100.0f;
      spec.angle = static_cast<float>(generator() % 314) / 100.0f;
      spec.velocityX = static_cast<float>(generator() % 12001) / 100.0f - 60.0f;
      spec.velocityY = static_cast<float>(generator() % 12001) / 100.0f - 60.0f;

      if (!moving) {
        spec.velocityX = 0.0f;
        spec.velocityY = 0.0f;
      }

      scene.push_back(spec);
    }

    return scene;
  }

  void spawnSpec(oly::ecs::World& world, const Spec& spec, uint32_t label) {
    const oly::essentials2d::Position position{spec.x, spec.y};
    const oly::essentials2d::Rotation rotation{spec.angle};
    const Body body{spec.velocityX, spec.velocityY};

    if (spec.kind == 0) {
      world.spawn(position, rotation, oly::shapes2d::CircleShape{oly::shapes2d::Circle{spec.sizeA}}, AcceptAll, body, Label{label});
    } else if (spec.kind == 1) {
      world.spawn(position, rotation, oly::shapes2d::BoxShape{oly::shapes2d::Box{spec.sizeA, spec.sizeB}}, AcceptAll, body, Label{label});
    } else {
      world.spawn(position, rotation, oly::shapes2d::CapsuleShape{oly::shapes2d::Capsule{spec.sizeA, spec.sizeB}}, AcceptAll, body, Label{label});
    }
  }

  void fold(uint64_t& hash, uint64_t part) {
    hash = (hash ^ part) * FnvPrime;
  }

  void foldEntity(uint64_t& hash, oly::ecs::Entity entity) {
    fold(hash, entity.index);
    fold(hash, entity.generation);
  }

  struct RunResult {
    uint64_t hash;
    size_t contactCount;
  };

  RunResult runScene(uint32_t threadCount) {
    CollisionFixture fixture(threadCount);
    const std::vector<Spec> scene = makeScene(true);
    RunResult result{FnvOffset, 0};
    size_t seenBegan = 0;
    size_t seenEnded = 0;

    for (uint32_t index = 0; index < scene.size(); ++index) {
      spawnSpec(fixture.world, scene[index], index);
    }

    for (uint32_t step = 0; step < StepCount; ++step) {
      fixture.step();

      for (const oly::physics2d::ContactPair& pair : fixture.contacts().pairs()) {
        foldEntity(result.hash, pair.first);
        foldEntity(result.hash, pair.second);
      }

      for (; seenBegan < fixture.began.size(); ++seenBegan) {
        fold(result.hash, 1);
        foldEntity(result.hash, fixture.began[seenBegan].first);
        foldEntity(result.hash, fixture.began[seenBegan].second);
      }

      for (; seenEnded < fixture.ended.size(); ++seenEnded) {
        fold(result.hash, 2);
        foldEntity(result.hash, fixture.ended[seenEnded].first);
        foldEntity(result.hash, fixture.ended[seenEnded].second);
      }

      fixture.world.query<const oly::essentials2d::Position>().each([&](const oly::essentials2d::Position& position) {
        fold(result.hash, std::bit_cast<uint32_t>(position.x));
        fold(result.hash, std::bit_cast<uint32_t>(position.y));
      });

      result.contactCount += fixture.contacts().pairs().size();
    }

    CHECK_INVARIANTS(fixture.world);

    return result;
  }

  std::vector<std::pair<uint32_t, uint32_t>> labelPairs(bool reversed) {
    CollisionFixture fixture;
    const std::vector<Spec> scene = makeScene(true);

    for (uint32_t position = 0; position < scene.size(); ++position) {
      const uint32_t label = reversed ? static_cast<uint32_t>(scene.size()) - 1 - position : position;

      spawnSpec(fixture.world, scene[label], label);
    }

    fixture.step();

    std::vector<std::pair<uint32_t, uint32_t>> pairs;

    for (const oly::physics2d::ContactPair& pair : fixture.contacts().pairs()) {
      const uint32_t first = fixture.world.get<Label>(pair.first).value;
      const uint32_t second = fixture.world.get<Label>(pair.second).value;

      pairs.emplace_back(std::min(first, second), std::max(first, second));
    }

    std::sort(pairs.begin(), pairs.end());
    CHECK_INVARIANTS(fixture.world);

    return pairs;
  }

  void beginProbe(oly::app::Res<AllocationProbe> probe) {
    probe->before = allocationCount();
  }

  void endProbe(oly::app::Res<AllocationProbe> probe) {
    const size_t difference = allocationCount() - probe->before;

    probe->differences.push_back(difference);
  }

  std::vector<size_t> restingAllocations(uint32_t threadCount) {
    oly::ecs::World world;
    oly::app::EngineConfig config;

    config.threadCount = threadCount;

    oly::app::Engine engine(world, config);
    AllocationProbe& probe = world.insertResource(AllocationProbe{});

    probe.differences.reserve(64);
    engine.declareEvent<oly::physics2d::ContactBegan>();
    engine.declareEvent<oly::physics2d::ContactEnded>();
    engine.installPlugin<oly::essentials2d::Plugin>();
    engine.installPlugin<oly::physics2d::Plugin>();
    engine.addSystem<&beginProbe>(oly::app::Update{}, "test.beginProbe");
    engine.addSystem<&endProbe>(oly::app::UpdateAfter{}, "test.endProbe");
    engine.frame(0.0);

    const std::vector<Spec> scene = makeScene(false);

    for (uint32_t index = 0; index < scene.size(); ++index) {
      spawnSpec(world, scene[index], index);
    }

    for (uint32_t step = 1; step <= 20; ++step) {
      engine.frame(step / 60.0);
    }

    CHECK_INVARIANTS(world);

    return std::vector<size_t>(probe.differences.end() - 10, probe.differences.end());
  }
}

TEST_CASE("contacts and events do not depend on the thread count") {
  const RunResult single = runScene(1);
  const RunResult parallel = runScene(8);

  CHECK(single.contactCount > 0);
  CHECK(parallel.hash == single.hash);
}

TEST_CASE("contacts do not depend on the spawn order") {
  const std::vector<std::pair<uint32_t, uint32_t>> inOrder = labelPairs(false);
  const std::vector<std::pair<uint32_t, uint32_t>> reversed = labelPairs(true);

  CHECK_FALSE(inOrder.empty());
  CHECK(reversed == inOrder);
}

TEST_CASE("a warm step allocates nothing") {
  for (const uint32_t threadCount : {1u, 8u}) {
    CAPTURE(threadCount);

    for (const size_t difference : restingAllocations(threadCount)) {
      CHECK(difference == 0);
    }
  }
}
