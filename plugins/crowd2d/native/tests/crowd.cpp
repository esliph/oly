#include <doctest/doctest.h>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/core/identity.hpp"
#include "oly/core/reflection.hpp"
#include "oly/crowd2d/flocking.hpp"
#include "oly/crowd2d/point_grid.hpp"
#include "oly/math/random.hpp"

namespace {

  struct Place {
    float x;
    float y;
  };

  struct Motion {
    float velocityX;
    float velocityY;
  };

  struct Neighbour {
    float x;
    float y;
    float velocityX;
    float velocityY;
    oly::ecs::Entity entity;
  };

}

template <>
struct oly::core::Identity<Place> {
  static constexpr std::string_view qualifiedName = "crowd2d_crowd::Place";
};

template <>
struct oly::core::Identity<Motion> {
  static constexpr std::string_view qualifiedName = "crowd2d_crowd::Motion";
};

namespace {

  using oly::core::DescriptorKind;
  using oly::core::FieldDescriptor;
  using oly::core::FieldType;
  using oly::core::TypeDescriptor;
  using Grid = oly::crowd2d::PointGrid<Neighbour>;

  constexpr uint32_t AgentCount = 2000;
  constexpr float Side = 600.0f;
  constexpr float PersonalSpace = 10.0f;
  constexpr float SightRadius = 30.0f;
  constexpr double FixedStep = 1.0 / 60;

  // The hash of the crowd after 60 frames, recorded on native: the web build must reach the same one.
  constexpr uint64_t HashAfterSixtyFrames = 17450346870720301570ull;

  constexpr FieldDescriptor clockFields[] = {
    {"steps", FieldType::U64, 0, 0, oly::core::NoStableId},
    {"accumulator", FieldType::F64, 8, 0, oly::core::NoStableId},
    {"paused", FieldType::U8, 16, 0, oly::core::NoStableId},
  };
  constexpr FieldDescriptor placeFields[] = {
    {"x", FieldType::F32, 0, 0, oly::core::NoStableId},
    {"y", FieldType::F32, 4, 0, oly::core::NoStableId},
  };
  constexpr FieldDescriptor motionFields[] = {
    {"velocityX", FieldType::F32, 0, 0, oly::core::NoStableId},
    {"velocityY", FieldType::F32, 4, 0, oly::core::NoStableId},
  };

  // Written by hand because a plugin test cannot be a game.
  constexpr TypeDescriptor table[] = {
    {"app::Clock", oly::core::stableIdOf("app::Clock"), DescriptorKind::Struct, 24, 8, true, clockFields, {}},
    {"crowd2d_crowd::Place", oly::core::stableIdOf("crowd2d_crowd::Place"), DescriptorKind::Component, sizeof(Place), alignof(Place), true, placeFields, {}},
    {"crowd2d_crowd::Motion", oly::core::stableIdOf("crowd2d_crowd::Motion"), DescriptorKind::Component, sizeof(Motion), alignof(Motion), true, motionFields, {}},
  };

  void fillGrid(oly::app::Query<const Place, const Motion> agents, oly::app::Res<Grid> grid) {
    grid->clear();
    agents.each([&](oly::ecs::Entity entity, const Place& place, const Motion& motion) {
      grid->add({place.x, place.y, motion.velocityX, motion.velocityY, entity});
    });
    grid->build();
  }

  void steer(oly::app::Query<const Place, Motion> agents, oly::app::Res<const Grid> grid, const oly::app::StepInfo& step) {
    agents.eachParallel([&, deltaTime = step.fixedDeltaTime](oly::app::BlockContext<oly::app::NoOutput>&, oly::ecs::Entity self, const Place& place, Motion& motion) {
      const oly::math::Vector2 center = oly::math::vectorOf(place);
      oly::crowd2d::Flock flock(center, oly::math::Vector2{motion.velocityX, motion.velocityY}, PersonalSpace);

      grid->forEachWithin(center, SightRadius, [&](const Neighbour& other) {
        if (other.entity != self) {
          flock.add(oly::math::vectorOf(other), oly::math::Vector2{other.velocityX, other.velocityY});
        }
      });

      const oly::math::Vector2 change = flock.separation() * 900.0f + flock.alignment() * 3.4f + flock.cohesion() * 2.0f;

      motion.velocityX += change.x * deltaTime;
      motion.velocityY += change.y * deltaTime;
    });
  }

  void move(oly::app::Query<Place, const Motion> agents, const oly::app::StepInfo& step) {
    agents.each([deltaTime = step.fixedDeltaTime](Place& place, const Motion& motion) {
      place.x += motion.velocityX * deltaTime;
      place.y += motion.velocityY * deltaTime;
    });
  }

  oly::app::EngineConfig configWithThreads(uint32_t threadCount) {
    oly::app::EngineConfig config;
    config.threadCount = threadCount;

    return config;
  }

  struct Rig {
   private:
    uint32_t frameCount_ = 0;

   public:
    oly::ecs::World world;
    oly::app::Engine engine;

    explicit Rig(uint32_t threadCount = 1)
      : engine(world, configWithThreads(threadCount)) {
      engine.declareReflection(table);
      world.insertResource(Grid{SightRadius});

      engine.addSystem<&fillGrid>(oly::app::UpdateBefore{}, "test.fillGrid");
      engine.addSystem<&steer>(oly::app::Update{}, "test.steer");
      engine.addSystem<&move>(oly::app::Update{}, "test.move").after<&steer>();
    }

    void spawnCrowd() {
      oly::math::Random random{42};

      for (uint32_t index = 0; index < AgentCount; ++index) {
        const float x = oly::math::between(random, 0.0f, Side);
        const float y = oly::math::between(random, 0.0f, Side);
        const float velocityX = oly::math::between(random, -30.0f, 30.0f);
        const float velocityY = oly::math::between(random, -30.0f, 30.0f);

        world.spawn(Place{x, y}, Motion{velocityX, velocityY});
      }
    }

    // The first frame of an Engine only records the time, so a restored one starts where the saved one stopped.
    void start(uint32_t frameCount = 0) {
      frameCount_ = frameCount;
      engine.frame(frameCount_ * FixedStep);
    }

    void run(uint32_t frames) {
      for (uint32_t frame = 0; frame < frames; ++frame) {
        ++frameCount_;
        engine.frame(frameCount_ * FixedStep);
      }
    }

    uint64_t hash() {
      uint64_t hash = 14695981039346656037ull;

      const auto fold = [&](float value) {
        hash = (hash ^ std::bit_cast<uint32_t>(value)) * 1099511628211ull;
      };

      world.query<const Place, const Motion>().each([&](const Place& place, const Motion& motion) {
        fold(place.x);
        fold(place.y);
        fold(motion.velocityX);
        fold(motion.velocityY);
      });

      return hash;
    }
  };

  uint64_t hashAfterSixtyFrames(uint32_t threadCount) {
    Rig rig(threadCount);

    rig.spawnCrowd();
    rig.start();
    rig.run(60);

    CHECK_INVARIANTS(rig.world);

    return rig.hash();
  }

}

// A web build has no threads: JobPool refuses any count above 1.
#if defined(__EMSCRIPTEN__)
constexpr bool HasThreads = false;
#else
constexpr bool HasThreads = true;
#endif

TEST_CASE("a crowd does not depend on the thread count" * doctest::skip(!HasThreads)) {
  CHECK(hashAfterSixtyFrames(1) == hashAfterSixtyFrames(8));
}

TEST_CASE("a restored crowd moves as the one that was never saved") {
  Rig original;

  original.spawnCrowd();
  original.start();
  original.run(30);

  const std::vector<std::byte> save = original.engine.save();
  Rig restored;

  const oly::app::LoadReport report = restored.engine.restore(save);

  REQUIRE(report.loaded());
  REQUIRE(report.droppedTypes.empty());

  restored.start(30);

  original.run(30);
  restored.run(30);

  CHECK_INVARIANTS(restored.world);

  CHECK(restored.hash() == original.hash());
}

TEST_CASE("a crowd has the same bits on native and web") {
  CHECK(hashAfterSixtyFrames(1) == HashAfterSixtyFrames);
}
