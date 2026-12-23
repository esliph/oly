#include <doctest/doctest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <random>
#include <utility>
#include <variant>
#include <vector>

#include "alloc_counter.hpp"
#include "collision_fixture.hpp"
#include "components.hpp"
#include "drive.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/shapes2d/geometry.hpp"
#include "reflection_table.hpp"

namespace {

  using oly::physics2d::Body;

  constexpr uint32_t ColliderCount = 5000;
  constexpr uint32_t StepCount = 30;

  // The scene spans 400 units from its offset, so its centre is (-5000, 3000).
  constexpr float FarOffsetX = -5200.0f;
  constexpr float FarOffsetY = 2800.0f;

  constexpr uint64_t FnvOffset = 14695981039346656037ull;
  constexpr uint64_t FnvPrime = 1099511628211ull;

  // A web build has no threads: JobPool refuses any count above 1.
#if defined(__EMSCRIPTEN__)
  constexpr bool HasThreads = false;
  constexpr uint32_t ThreadCounts[] = {1};
#else
  constexpr bool HasThreads = true;
  constexpr uint32_t ThreadCounts[] = {1, 8};
#endif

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
    bool sensor = false;
  };

  struct AllocationProbe {
    size_t before = 0;
    std::vector<size_t> differences;
  };

  std::vector<Spec> makeScene(bool moving, float offsetX = 0.0f, float offsetY = 0.0f) {
    std::mt19937 generator(7);
    std::vector<Spec> scene;

    for (uint32_t index = 0; index < ColliderCount; ++index) {
      Spec spec;
      spec.kind = index % 3;
      spec.x = offsetX + static_cast<float>(generator() % 40001) / 100.0f;
      spec.y = offsetY + static_cast<float>(generator() % 40001) / 100.0f;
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

  std::vector<Spec> asSensors(std::vector<Spec> scene) {
    for (Spec& spec : scene) {
      spec.sensor = true;
    }

    return scene;
  }

  void spawnSpec(oly::ecs::World& world, const Spec& spec, uint32_t label) {
    const oly::essentials2d::Position position{spec.x, spec.y};
    const oly::essentials2d::Rotation rotation{spec.angle};
    const Body body{spec.velocityX, spec.velocityY};

    oly::ecs::Entity entity;

    if (spec.kind == 0) {
      entity = world.spawn(position, rotation, oly::shapes2d::CircleShape{oly::shapes2d::Circle{spec.sizeA}}, AcceptAll, body, Label{label});
    } else if (spec.kind == 1) {
      entity = world.spawn(position, rotation, oly::shapes2d::BoxShape{oly::shapes2d::Box{spec.sizeA, spec.sizeB}}, AcceptAll, body, Label{label});
    } else {
      entity = world.spawn(position, rotation, oly::shapes2d::CapsuleShape{oly::shapes2d::Capsule{spec.sizeA, spec.sizeB}}, AcceptAll, body, Label{label});
    }

    if (spec.sensor) {
      world.add(entity, oly::physics2d::Sensor{});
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
    size_t changedBodies;
  };

  RunResult runScene(uint32_t threadCount) {
    CollisionFixture fixture(threadCount);
    const std::vector<Spec> scene = makeScene(true);

    RunResult result{FnvOffset, 0, 0};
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

      fixture.world.query<const Body, const oly::essentials2d::WorldTransform>().each([&](const Body& body, const oly::essentials2d::WorldTransform& world) {
        fold(result.hash, std::bit_cast<uint32_t>(body.velocityX));
        fold(result.hash, std::bit_cast<uint32_t>(body.velocityY));
        fold(result.hash, std::bit_cast<uint32_t>(world.x));
        fold(result.hash, std::bit_cast<uint32_t>(world.y));
      });

      result.contactCount += fixture.contacts().pairs().size();
    }

    fixture.world.query<const Body, const Label>().each([&](const Body& body, const Label& label) {
      const Spec& spec = scene[label.value];

      if (body.velocityX != spec.velocityX || body.velocityY != spec.velocityY) {
        ++result.changedBodies;
      }
    });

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

  using Posed = std::variant<oly::shapes2d::WorldCircle, oly::shapes2d::Obb, oly::shapes2d::WorldCapsule>;

  struct PosedCollider {
    oly::ecs::Entity entity;
    Posed shape;
  };

  std::vector<PosedCollider> poseAll(oly::ecs::World& world) {
    std::vector<PosedCollider> posed;

    world.query<const oly::essentials2d::WorldTransform, const oly::shapes2d::CircleShape, const oly::physics2d::Collider>().each([&](oly::ecs::Entity entity, const oly::essentials2d::WorldTransform& transform, const oly::shapes2d::CircleShape& shape, const oly::physics2d::Collider&) {
      posed.push_back({entity, oly::shapes2d::pose(shape.circle, transform)});
    });

    world.query<const oly::essentials2d::WorldTransform, const oly::shapes2d::BoxShape, const oly::physics2d::Collider>().each([&](oly::ecs::Entity entity, const oly::essentials2d::WorldTransform& transform, const oly::shapes2d::BoxShape& shape, const oly::physics2d::Collider&) {
      posed.push_back({entity, oly::shapes2d::pose(shape.box, transform)});
    });

    world.query<const oly::essentials2d::WorldTransform, const oly::shapes2d::CapsuleShape, const oly::physics2d::Collider>().each([&](oly::ecs::Entity entity, const oly::essentials2d::WorldTransform& transform, const oly::shapes2d::CapsuleShape& shape, const oly::physics2d::Collider&) {
      posed.push_back({entity, oly::shapes2d::pose(shape.capsule, transform)});
    });

    return posed;
  }

  oly::shapes2d::Aabb boundsOf(const Posed& shape) {
    return std::visit([](const auto& posed) static { return oly::shapes2d::bounds(posed); }, shape);
  }

  // The bounds test is part of the reference: the grid only offers pairs whose AABBs touch.
  std::vector<std::pair<uint64_t, uint64_t>> allPairs(const std::vector<PosedCollider>& posed) {
    std::vector<std::pair<uint64_t, uint64_t>> pairs;
    std::vector<oly::shapes2d::Aabb> bounds;

    for (const PosedCollider& collider : posed) {
      bounds.push_back(boundsOf(collider.shape));
    }

    for (size_t first = 0; first < posed.size(); ++first) {
      for (size_t second = first + 1; second < posed.size(); ++second) {
        const bool touching = oly::shapes2d::overlaps(bounds[first], bounds[second]) && std::visit([](const auto& firstShape, const auto& secondShape) static { return oly::shapes2d::overlaps(firstShape, secondShape); }, posed[first].shape, posed[second].shape);

        if (touching) {
          const uint64_t firstKey = (uint64_t(posed[first].entity.index) << 32) | posed[first].entity.generation;
          const uint64_t secondKey = (uint64_t(posed[second].entity.index) << 32) | posed[second].entity.generation;

          pairs.emplace_back(std::min(firstKey, secondKey), std::max(firstKey, secondKey));
        }
      }
    }

    std::sort(pairs.begin(), pairs.end());

    return pairs;
  }

  std::vector<std::pair<uint64_t, uint64_t>> keysOf(const oly::physics2d::Contacts& contacts) {
    std::vector<std::pair<uint64_t, uint64_t>> pairs;

    for (const oly::physics2d::ContactPair& pair : contacts.pairs()) {
      pairs.emplace_back((uint64_t(pair.first.index) << 32) | pair.first.generation, (uint64_t(pair.second.index) << 32) | pair.second.generation);
    }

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

    const std::vector<Spec> scene = asSensors(makeScene(false));

    for (uint32_t index = 0; index < scene.size(); ++index) {
      spawnSpec(world, scene[index], index);
    }

    for (uint32_t step = 1; step <= 20; ++step) {
      engine.frame(step / 60.0);
    }

    CHECK_INVARIANTS(world);

    return std::vector<size_t>(probe.differences.end() - 10, probe.differences.end());
  }

  struct CorrectionRun {
    std::vector<size_t> differences;
    bool wallBodiesStopped = true;
  };

  CorrectionRun correctingRun(uint32_t threadCount) {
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

    engine.addSystem<&applyDrive>(oly::app::Update{}, "test.applyDrive");
    engine.addSystem<&beginProbe>(oly::app::Update{}, "test.beginProbe").after("test.applyDrive");
    engine.addSystem<&endProbe>(oly::app::UpdateAfter{}, "test.endProbe");

    engine.frame(0.0);

    std::vector<oly::ecs::Entity> wallBodies;

    const auto spawnCircle = [&](float x, float y, float velocityX) {
      return world.spawn(oly::essentials2d::Position{x, y}, oly::essentials2d::Rotation{0.0f}, oly::shapes2d::CircleShape{oly::shapes2d::Circle{1.0f}}, AcceptAll, Body{0.0f, 0.0f}, Drive{velocityX, 0.0f});
    };

    for (uint32_t index = 0; index < 500; ++index) {
      const float x = static_cast<float>(index) * 40.0f;

      world.spawn(oly::essentials2d::Position{x, 0.0f}, oly::essentials2d::Rotation{0.0f}, oly::shapes2d::BoxShape{oly::shapes2d::Box{1.0f, 10.0f}}, AcceptAll);

      wallBodies.push_back(spawnCircle(x + 2.5f, 0.0f, -60.0f));
    }

    for (uint32_t index = 0; index < 250; ++index) {
      const float x = static_cast<float>(index) * 40.0f;

      spawnCircle(x, 100.0f, 15.0f);
      spawnCircle(x + 1.9f, 100.0f, -15.0f);
    }

    for (uint32_t step = 1; step <= 20; ++step) {
      engine.frame(step / 60.0);
    }

    CorrectionRun run;
    run.differences.assign(probe.differences.end() - 10, probe.differences.end());

    for (const oly::ecs::Entity body : wallBodies) {
      run.wallBodiesStopped = run.wallBodiesStopped && world.get<const Body>(body).velocityX == 0.0f;
    }

    CHECK_INVARIANTS(world);

    return run;
  }

  constexpr uint32_t ProbeCount = 2000;

  using OverlapShape = std::variant<oly::shapes2d::WorldCircle, oly::shapes2d::Aabb, oly::shapes2d::Obb, oly::shapes2d::WorldCapsule>;

  struct ProbeSpec {
    oly::shapes2d::Ray ray;
    float maxDistance;
    OverlapShape shape;
    float pointX;
    float pointY;
  };

  struct Probe {
    uint32_t index;
  };

  struct ProbeTable {
    std::vector<ProbeSpec> specs;
  };

  struct ProbeHash {
    uint64_t value = FnvOffset;
  };

  struct ProbeResult {
    uint64_t hitKey;
    uint32_t distanceBits;
    uint32_t hit;
    uint64_t overlapFold;
    uint64_t containingFold;
  };

  struct ProbeBuffers {
    std::vector<std::vector<oly::ecs::Entity>> overlapping;
    std::vector<std::vector<oly::ecs::Entity>> containing;
    std::vector<float> distances;
  };

  struct AllocationDifferences {
    size_t before = 0;
    std::vector<size_t> values;
  };

  uint64_t entityKey(oly::ecs::Entity entity) {
    return (uint64_t(entity.index) << 32) | entity.generation;
  }

  std::vector<ProbeSpec> makeProbes(uint32_t count = ProbeCount, float offsetX = 0.0f, float offsetY = 0.0f) {
    std::mt19937 generator(11);
    std::vector<ProbeSpec> probes;

    for (uint32_t index = 0; index < count; ++index) {
      const float originX = offsetX + static_cast<float>(generator() % 40001) / 100.0f;
      const float originY = offsetY + static_cast<float>(generator() % 40001) / 100.0f;
      const float angle = static_cast<float>(generator() % 62832) / 10000.0f;
      const float maxDistance = static_cast<float>(generator() % 20001) / 100.0f;

      const float centerX = offsetX + static_cast<float>(generator() % 40001) / 100.0f;
      const float centerY = offsetY + static_cast<float>(generator() % 40001) / 100.0f;
      const float sizeA = 1.0f + static_cast<float>(generator() % 901) / 100.0f;
      const float sizeB = 1.0f + static_cast<float>(generator() % 901) / 100.0f;
      const float shapeAngle = static_cast<float>(generator() % 62832) / 10000.0f;

      const float pointX = offsetX + static_cast<float>(generator() % 40001) / 100.0f;
      const float pointY = offsetY + static_cast<float>(generator() % 40001) / 100.0f;

      const float cosine = std::cos(shapeAngle);
      const float sine = std::sin(shapeAngle);

      OverlapShape shape;

      if (index % 4 == 0) {
        shape = oly::shapes2d::WorldCircle{centerX, centerY, sizeA};
      } else if (index % 4 == 1) {
        shape = oly::shapes2d::Aabb{centerX - sizeA, centerY - sizeB, centerX + sizeA, centerY + sizeB};
      } else if (index % 4 == 2) {
        shape = oly::shapes2d::Obb{centerX, centerY, sizeA, sizeB, cosine, sine};
      } else {
        shape = oly::shapes2d::WorldCapsule{centerX, centerY, centerX + sizeB * cosine, centerY + sizeB * sine, sizeA};
      }

      probes.push_back({oly::shapes2d::Ray{originX, originY, std::cos(angle), std::sin(angle)}, maxDistance, shape, pointX, pointY});
    }

    return probes;
  }

  void overlappingShape(const oly::physics2d::ColliderIndex& index, const OverlapShape& shape, std::vector<oly::ecs::Entity>& out) {
    std::visit([&](const auto& concrete) { index.overlapping(concrete, UINT32_MAX, out); }, shape);
  }

  std::optional<oly::physics2d::RaycastHit> bruteRaycast(const std::vector<PosedCollider>& posed, const ProbeSpec& probe) {
    std::optional<oly::physics2d::RaycastHit> nearest;

    for (const PosedCollider& collider : posed) {
      const std::optional<oly::shapes2d::RayHit> hit = std::visit([&](const auto& shape) { return oly::shapes2d::raycast(probe.ray, probe.maxDistance, shape); }, collider.shape);
      const bool replacesNearest = hit && (!nearest || hit->distance < nearest->distance || (hit->distance == nearest->distance && entityKey(collider.entity) < entityKey(nearest->entity)));

      if (replacesNearest) {
        nearest = oly::physics2d::RaycastHit{collider.entity, hit->distance, hit->normalX, hit->normalY};
      }
    }

    return nearest;
  }

  std::vector<oly::ecs::Entity> bruteOverlapping(const std::vector<PosedCollider>& posed, const OverlapShape& shape) {
    std::vector<oly::ecs::Entity> found;

    for (const PosedCollider& collider : posed) {
      const bool touching = std::visit([](const auto& probeShape, const auto& colliderShape) static { return oly::shapes2d::overlaps(probeShape, colliderShape); }, shape, collider.shape);

      if (touching) {
        found.push_back(collider.entity);
      }
    }

    return found;
  }

  std::vector<oly::ecs::Entity> bruteContaining(const std::vector<PosedCollider>& posed, float x, float y) {
    std::vector<oly::ecs::Entity> found;

    for (const PosedCollider& collider : posed) {
      const bool containsPoint = std::visit([&](const auto& shape) { return oly::shapes2d::contains(shape, x, y); }, collider.shape);

      if (containsPoint) {
        found.push_back(collider.entity);
      }
    }

    return found;
  }

  struct ExpectedAnswer {
    std::optional<oly::physics2d::RaycastHit> hit;
    std::vector<oly::ecs::Entity> overlapping;
    std::vector<oly::ecs::Entity> containing;
  };

  std::vector<ExpectedAnswer> bruteForceAnswers(const std::vector<PosedCollider>& posed, const std::vector<ProbeSpec>& probes) {
    std::vector<ExpectedAnswer> expected;

    for (const ProbeSpec& probe : probes) {
      expected.push_back({bruteRaycast(posed, probe), sortedByKey(bruteOverlapping(posed, probe.shape)), sortedByKey(bruteContaining(posed, probe.pointX, probe.pointY))});
    }

    return expected;
  }

  void stepScene(CollisionFixture& fixture, const std::vector<Spec>& scene, float cellSize) {
    fixture.world.resource<oly::physics2d::ColliderSettings>().cellSize = cellSize;

    for (uint32_t index = 0; index < scene.size(); ++index) {
      spawnSpec(fixture.world, scene[index], index);
    }

    fixture.step();

    CHECK_INVARIANTS(fixture.world);
  }

  bool samePoses(const std::vector<PosedCollider>& first, const std::vector<PosedCollider>& second) {
    return std::equal(first.begin(), first.end(), second.begin(), second.end(), [](const PosedCollider& firstCollider, const PosedCollider& secondCollider) static {
      const oly::shapes2d::Aabb firstBounds = boundsOf(firstCollider.shape);
      const oly::shapes2d::Aabb secondBounds = boundsOf(secondCollider.shape);

      return firstCollider.entity == secondCollider.entity && firstBounds.minX == secondBounds.minX && firstBounds.minY == secondBounds.minY && firstBounds.maxX == secondBounds.maxX && firstBounds.maxY == secondBounds.maxY;
    });
  }

  void checkAnswers(const oly::physics2d::ColliderIndex& index, const std::vector<ProbeSpec>& probes, const std::vector<ExpectedAnswer>& expected) {
    uint32_t hitCount = 0;
    uint32_t overlappingCount = 0;
    uint32_t containingCount = 0;

    for (uint32_t probeIndex = 0; probeIndex < probes.size(); ++probeIndex) {
      CAPTURE(probeIndex);

      const ProbeSpec& probe = probes[probeIndex];
      const ExpectedAnswer& answer = expected[probeIndex];
      const std::optional<oly::physics2d::RaycastHit> hit = index.raycast(probe.ray, probe.maxDistance, UINT32_MAX);

      REQUIRE(hit.has_value() == answer.hit.has_value());

      if (hit) {
        CHECK(hit->entity == answer.hit->entity);
        CHECK(hit->distance == answer.hit->distance);
        CHECK(hit->normalX == answer.hit->normalX);
        CHECK(hit->normalY == answer.hit->normalY);

        ++hitCount;
      }

      std::vector<oly::ecs::Entity> overlapping;
      std::vector<oly::ecs::Entity> containing;

      overlappingShape(index, probe.shape, overlapping);
      index.containing(probe.pointX, probe.pointY, UINT32_MAX, containing);

      CHECK(sortedByKey(overlapping) == answer.overlapping);
      CHECK(sortedByKey(containing) == answer.containing);

      overlappingCount += overlapping.empty() ? 0 : 1;
      containingCount += containing.empty() ? 0 : 1;
    }

    CHECK(hitCount > 0);
    CHECK(overlappingCount > 0);
    CHECK(containingCount > 0);
  }

  uint64_t foldEntities(const std::vector<oly::ecs::Entity>& entities) {
    uint64_t hash = FnvOffset;

    for (const oly::ecs::Entity entity : entities) {
      foldEntity(hash, entity);
    }

    return hash;
  }

  void runProbes(oly::app::Query<const Probe> probes, oly::app::Res<const oly::physics2d::ColliderIndex> index, oly::app::Res<const ProbeTable> table, oly::app::Res<ProbeHash> hash) {
    const oly::app::BlockOutputs<ProbeResult> results = probes.eachParallel<ProbeResult>([&](oly::app::BlockContext<ProbeResult>& block, const Probe& probe) {
      const ProbeSpec& spec = table->specs[probe.index];
      const std::optional<oly::physics2d::RaycastHit> hit = index->raycast(spec.ray, spec.maxDistance, UINT32_MAX);
      std::vector<oly::ecs::Entity> overlapping;
      std::vector<oly::ecs::Entity> containing;

      overlappingShape(*index, spec.shape, overlapping);
      index->containing(spec.pointX, spec.pointY, UINT32_MAX, containing);

      const uint64_t hitKey = hit ? entityKey(hit->entity) : 0;
      const uint32_t distanceBits = hit ? std::bit_cast<uint32_t>(hit->distance) : 0;
      const uint32_t hitFlag = hit ? 1u : 0u;

      block.output(ProbeResult{hitKey, distanceBits, hitFlag, foldEntities(overlapping), foldEntities(containing)});
    });

    results.each([&](const ProbeResult& result) {
      fold(hash->value, result.hitKey);
      fold(hash->value, result.distanceBits);
      fold(hash->value, result.hit);
      fold(hash->value, result.overlapFold);
      fold(hash->value, result.containingFold);
    });
  }

  void runBufferedProbes(oly::app::Query<const Probe> probes, oly::app::Res<const oly::physics2d::ColliderIndex> index, oly::app::Res<const ProbeTable> table, oly::app::Res<ProbeBuffers> buffers) {
    probes.eachParallel([&](oly::app::BlockContext<oly::app::NoOutput>&, const Probe& probe) {
      const ProbeSpec& spec = table->specs[probe.index];
      const std::optional<oly::physics2d::RaycastHit> hit = index->raycast(spec.ray, spec.maxDistance, UINT32_MAX);

      buffers->overlapping[probe.index].clear();
      buffers->containing[probe.index].clear();

      overlappingShape(*index, spec.shape, buffers->overlapping[probe.index]);
      index->containing(spec.pointX, spec.pointY, UINT32_MAX, buffers->containing[probe.index]);

      buffers->distances[probe.index] = hit ? hit->distance : -1.0f;
    });
  }

  void beginQueryProbe(oly::app::Res<AllocationDifferences> differences) {
    differences->before = allocationCount();
  }

  void endQueryProbe(oly::app::Res<AllocationDifferences> differences) {
    const size_t difference = allocationCount() - differences->before;

    differences->values.push_back(difference);
  }

  void spawnProbes(oly::ecs::World& world) {
    for (uint32_t index = 0; index < ProbeCount; ++index) {
      world.spawn(Probe{index});
    }
  }

  uint64_t probeHashOn(uint32_t threadCount) {
    CollisionFixture fixture(threadCount, [](oly::app::Engine& engine) {
      engine.world().insertResource(ProbeTable{makeProbes()});
      engine.world().insertResource(ProbeHash{});
      engine.addSystem<&runProbes>(oly::app::UpdateAfter{}, "test.runProbes");
    });

    const std::vector<Spec> scene = makeScene(true);

    for (uint32_t index = 0; index < scene.size(); ++index) {
      spawnSpec(fixture.world, scene[index], index);
    }

    spawnProbes(fixture.world);
    fixture.step(10);

    CHECK_INVARIANTS(fixture.world);

    return fixture.world.resource<ProbeHash>().value;
  }

  void checkBuffersFilled(const ProbeBuffers& buffers) {
    const auto isFilled = [](const std::vector<oly::ecs::Entity>& entities) {
      return !entities.empty();
    };

    CHECK(std::any_of(buffers.distances.begin(), buffers.distances.end(), [](float distance) static { return distance > 0.0f; }));
    CHECK(std::any_of(buffers.overlapping.begin(), buffers.overlapping.end(), isFilled));
    CHECK(std::any_of(buffers.containing.begin(), buffers.containing.end(), isFilled));
  }

  std::vector<size_t> warmQueryAllocations(uint32_t threadCount) {
    CollisionFixture fixture(threadCount, [](oly::app::Engine& engine) {
      ProbeBuffers buffers;
      buffers.overlapping.resize(ProbeCount);
      buffers.containing.resize(ProbeCount);
      buffers.distances.resize(ProbeCount);

      for (uint32_t index = 0; index < ProbeCount; ++index) {
        buffers.overlapping[index].reserve(256);
        buffers.containing[index].reserve(256);
      }

      AllocationDifferences differences;
      differences.values.reserve(64);

      engine.world().insertResource(ProbeTable{makeProbes()});
      engine.world().insertResource(std::move(buffers));
      engine.world().insertResource(std::move(differences));

      engine.addSystem<&beginQueryProbe>(oly::app::UpdateAfter{}, "test.beginQueryProbe").before<&runBufferedProbes>();
      engine.addSystem<&runBufferedProbes>(oly::app::UpdateAfter{}, "test.runBufferedProbes");
      engine.addSystem<&endQueryProbe>(oly::app::UpdateAfter{}, "test.endQueryProbe").after<&runBufferedProbes>();
    });

    const std::vector<Spec> scene = makeScene(false);

    for (uint32_t index = 0; index < scene.size(); ++index) {
      spawnSpec(fixture.world, scene[index], index);
    }

    spawnProbes(fixture.world);
    fixture.step(20);

    CHECK_INVARIANTS(fixture.world);
    checkBuffersFilled(fixture.world.resource<ProbeBuffers>());

    const std::vector<size_t>& values = fixture.world.resource<AllocationDifferences>().values;

    return std::vector<size_t>(values.end() - 10, values.end());
  }

}

TEST_CASE("contacts and events do not depend on the thread count" * doctest::skip(!HasThreads)) {
  const RunResult single = runScene(1);
  const RunResult parallel = runScene(8);

  CHECK(single.contactCount > 0);
  CHECK(single.changedBodies > 0);
  CHECK(parallel.hash == single.hash);
}

TEST_CASE("contacts do not depend on the spawn order") {
  const std::vector<std::pair<uint32_t, uint32_t>> inOrder = labelPairs(false);
  const std::vector<std::pair<uint32_t, uint32_t>> reversed = labelPairs(true);

  CHECK_FALSE(inOrder.empty());
  CHECK(reversed == inOrder);
}

TEST_CASE("the contacts equal the pairs of an all-pairs test at every cell size") {
  const std::vector<Spec> scene = asSensors(makeScene(true));
  std::vector<std::pair<uint64_t, uint64_t>> expected;

  for (const float cellSize : {0.5f, 32.0f, 1000.0f}) {
    CAPTURE(cellSize);

    CollisionFixture fixture;

    fixture.world.resource<oly::physics2d::ColliderSettings>().cellSize = cellSize;

    for (uint32_t index = 0; index < scene.size(); ++index) {
      spawnSpec(fixture.world, scene[index], index);
    }

    fixture.step();

    if (expected.empty()) {
      expected = allPairs(poseAll(fixture.world));
    }

    CHECK_FALSE(expected.empty());
    CHECK(keysOf(fixture.contacts()) == expected);

    CHECK_INVARIANTS(fixture.world);
  }
}

TEST_CASE("a warm step allocates nothing") {
  for (const uint32_t threadCount : ThreadCounts) {
    CAPTURE(threadCount);

    for (const size_t difference : restingAllocations(threadCount)) {
      CHECK(difference == 0);
    }
  }
}

TEST_CASE("a warm step with corrections allocates nothing") {
  for (const uint32_t threadCount : ThreadCounts) {
    CAPTURE(threadCount);

    const CorrectionRun run = correctingRun(threadCount);

    for (const size_t difference : run.differences) {
      CHECK(difference == 0);
    }

    CHECK(run.wallBodiesStopped);
  }
}

TEST_CASE("queries equal a brute-force scan at every cell size") {
  const std::vector<Spec> scene = asSensors(makeScene(false));
  const std::vector<ProbeSpec> probes = makeProbes();
  std::vector<PosedCollider> posed;
  std::vector<ExpectedAnswer> expected;

  for (const float cellSize : {0.5f, 4.0f, 32.0f, 1000.0f}) {
    CAPTURE(cellSize);

    CollisionFixture fixture;

    stepScene(fixture, scene, cellSize);

    if (expected.empty()) {
      posed = poseAll(fixture.world);
      expected = bruteForceAnswers(posed, probes);
    }

    REQUIRE(samePoses(poseAll(fixture.world), posed));
    checkAnswers(fixture.index(), probes, expected);
  }
}

TEST_CASE("queries equal a brute-force scan in negative cells far from the origin") {
  const std::vector<ProbeSpec> probes = makeProbes(500, FarOffsetX, FarOffsetY);
  CollisionFixture fixture;

  stepScene(fixture, asSensors(makeScene(false, FarOffsetX, FarOffsetY)), 4.0f);
  checkAnswers(fixture.index(), probes, bruteForceAnswers(poseAll(fixture.world), probes));
}

TEST_CASE("the saved contacts do not depend on the thread count" * doctest::skip(!HasThreads)) {
  std::vector<std::vector<std::byte>> saves;

  for (const uint32_t threadCount : {1u, 4u}) {
    CollisionFixture fixture(threadCount, [](oly::app::Engine& engine) { engine.declareReflection(reflection_table::table); });

    for (int column = 0; column < 64; ++column) {
      fixture.spawnCircle(1.5f * static_cast<float>(column), 0.0f, 1.0f);
    }

    fixture.step(2);

    REQUIRE(fixture.contacts().pairs().size() == 63);

    saves.push_back(fixture.engine.save());
  }

  CHECK(saves[0] == saves[1]);
}

TEST_CASE("queries do not depend on the thread count" * doctest::skip(!HasThreads)) {
  const uint64_t single = probeHashOn(1);
  const uint64_t parallel = probeHashOn(8);

  CHECK(single != FnvOffset);
  CHECK(parallel == single);
}

TEST_CASE("warm queries inside eachParallel allocate nothing") {
  for (const uint32_t threadCount : ThreadCounts) {
    CAPTURE(threadCount);

    for (const size_t difference : warmQueryAllocations(threadCount)) {
      CHECK(difference == 0);
    }
  }
}
