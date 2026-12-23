#include <doctest/doctest.h>

#include <vector>

#include "components.hpp"
#include "oly/app/engine.hpp"

using oly::app::Engine;
using oly::app::Lookup;
using oly::app::Query;
using oly::app::Res;
using oly::app::Update;
using oly::app::UpdateAfter;
using oly::app::UpdateBefore;

namespace {

  struct Health {
    int value;
  };

  struct Target {
    oly::ecs::Entity entity;
  };

  struct Seen {
    std::vector<std::vector<oly::ecs::Entity>> perStep;
    std::vector<bool> changed;
  };

  struct Writes {
    int remaining = 0;
    oly::ecs::Tick tick = 0;
  };

  void collectChangedHealth(Query<const Health, oly::ecs::Changed<Health>> rows, Res<Seen> seen) {
    std::vector<oly::ecs::Entity>& visited = seen->perStep.emplace_back();

    rows.each([&](oly::ecs::Entity entity, const Health&) { visited.push_back(entity); });
  }

  void raiseFirstHealth(Lookup<Health> healths, Res<const Target> target) {
    healths.get(target->entity).value += 1;
  }

  void raiseFirstHealthOnce(Lookup<Health> healths, Res<const Target> target, Res<Writes> writes) {
    if (writes->remaining > 0) {
      --writes->remaining;
      healths.get(target->entity).value += 1;
    }
  }

  void raiseVisitedHealth(Query<Health, oly::ecs::Changed<Health>> rows, Res<Seen> seen) {
    std::vector<oly::ecs::Entity>& visited = seen->perStep.emplace_back();

    rows.each([&](oly::ecs::Entity entity, Health& health) {
      visited.push_back(entity);
      health.value += 1;
    });
  }

  void raiseFirstHealthExclusively(oly::ecs::World& world) {
    Writes& writes = world.resource<Writes>();

    world.get<Health>(world.resource<Target>().entity).value += 1;
    writes.tick = world.changeTick();
  }

  void recordChanged(Lookup<const Health> healths, Res<const Target> target, Res<Seen> seen) {
    seen->changed.push_back(healths.changed(target->entity));
  }

  void raiseAndCountExclusively(oly::ecs::World& world, Query<const Health, oly::ecs::Changed<Health>> rows) {
    std::vector<oly::ecs::Entity>& visited = world.resource<Seen>().perStep.emplace_back();

    rows.each([&](oly::ecs::Entity entity, const Health&) { visited.push_back(entity); });

    world.get<Health>(world.resource<Target>().entity).value += 1;
  }

#if defined(__EMSCRIPTEN__)
  // The web build has one thread.
  constexpr uint32_t threadCounts[] = {1u};
#else
  constexpr uint32_t threadCounts[] = {1u, 4u};
#endif

  oly::app::EngineConfig threads(uint32_t count) {
    oly::app::EngineConfig config;
    config.threadCount = count;

    return config;
  }

  void stepTimes(Engine& engine, int count) {
    engine.frame(0.0);

    for (int step = 1; step <= count; ++step) {
      engine.frame(step / 60.0);
    }
  }

  struct Fixture {
    oly::ecs::World world;
    Engine engine;
    oly::ecs::Entity written = world.spawn(Health{1});
    oly::ecs::Entity other = world.spawn(Health{2});

    explicit Fixture(uint32_t threadCount = 1)
      : engine(world, threads(threadCount)) {
      world.insertResource(Target{written});
      world.insertResource(Seen{});
      world.insertResource(Writes{});
    }

    Seen& seen() {
      return world.resource<Seen>();
    }
  };

}

TEST_CASE("a Changed reader in UpdateBefore sees, in the next step, the write a system of Update made") {
  Fixture fixture;

  fixture.engine.addSystem<&collectChangedHealth>(UpdateBefore{}, "collectChangedHealth");
  fixture.engine.addSystem<&raiseFirstHealth>(Update{}, "raiseFirstHealth");

  stepTimes(fixture.engine, 3);

  const Seen& seen = fixture.seen();

  CHECK(seen.perStep.at(0).size() == 2);
  CHECK(seen.perStep.at(1) == std::vector<oly::ecs::Entity>{fixture.written});
  CHECK(seen.perStep.at(2) == std::vector<oly::ecs::Entity>{fixture.written});

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("a reader sees no change in a step where nothing wrote") {
  Fixture fixture;

  fixture.world.resource<Writes>().remaining = 1;
  fixture.engine.addSystem<&collectChangedHealth>(UpdateBefore{}, "collectChangedHealth");
  fixture.engine.addSystem<&raiseFirstHealthOnce>(Update{}, "raiseFirstHealthOnce");

  stepTimes(fixture.engine, 3);

  const Seen& seen = fixture.seen();

  CHECK(seen.perStep.at(0).size() == 2);
  CHECK(seen.perStep.at(1) == std::vector<oly::ecs::Entity>{fixture.written});
  CHECK(seen.perStep.at(2).empty());
}

TEST_CASE("a system does not see its own writes in its next run") {
  Fixture fixture;

  fixture.engine.addSystem<&raiseVisitedHealth>(Update{}, "raiseVisitedHealth");

  stepTimes(fixture.engine, 3);

  const Seen& seen = fixture.seen();

  CHECK(seen.perStep.at(0).size() == 2);
  CHECK(seen.perStep.at(1).empty());
  CHECK(seen.perStep.at(2).empty());
}

TEST_CASE("an exclusive system does not see its own writes") {
  Fixture fixture;

  fixture.engine.addSystem<&raiseFirstHealthExclusively>(Update{}, "raiseFirstHealthExclusively");
  fixture.engine.addSystem<&recordChanged>(UpdateAfter{}, "recordChanged");

  stepTimes(fixture.engine, 2);

  const Writes& writes = fixture.world.resource<Writes>();

  CHECK(fixture.world.changeTickOf<Health>(fixture.written) == writes.tick);
  CHECK(fixture.world.changeTick() > writes.tick);

  CHECK(fixture.seen().changed == std::vector<bool>{true, true});

  CHECK_INVARIANTS(fixture.world);
}

TEST_CASE("Lookup::changed sees a write made in Update in the next step, and false when nothing wrote") {
  Fixture fixture;

  fixture.world.resource<Writes>().remaining = 1;
  fixture.engine.addSystem<&recordChanged>(UpdateBefore{}, "recordChanged");
  fixture.engine.addSystem<&raiseFirstHealthOnce>(Update{}, "raiseFirstHealthOnce");

  stepTimes(fixture.engine, 3);

  CHECK(fixture.seen().changed == std::vector<bool>{true, true, false});
}

TEST_CASE("a system that did not run sees the writes of the steps it missed") {
  Fixture fixture;

  fixture.engine.addSystem<&collectChangedHealth>(UpdateBefore{}, "collectChangedHealth");
  fixture.engine.addSystem<&raiseFirstHealth>(Update{}, "raiseFirstHealth");
  fixture.engine.addSystem<&raiseFirstHealth>(Update{}, "raiseFirstHealthWhilePaused").after("raiseFirstHealth").whilePaused();

  fixture.engine.frame(0.0);
  fixture.engine.frame(1.0 / 60);

  fixture.engine.pause();
  fixture.engine.frame(2.0 / 60);
  fixture.engine.frame(3.0 / 60);
  fixture.engine.resume();

  fixture.engine.frame(4.0 / 60);

  const Seen& seen = fixture.seen();

  REQUIRE(seen.perStep.size() == 2);
  CHECK(seen.perStep.at(0).size() == 2);
  CHECK(seen.perStep.at(1) == std::vector<oly::ecs::Entity>{fixture.written});
}

TEST_CASE("a restored world reads as changed to every system") {
  oly::ecs::World source;

  source.spawn(Health{1});
  source.spawn(Health{2});
  source.spawn(Health{3});

  oly::ecs::World world;

  world.restore(source.image());

  Engine engine(world);

  world.insertResource(Seen{});
  engine.addSystem<&collectChangedHealth>(Update{}, "collectChangedHealth");

  stepTimes(engine, 2);

  const Seen& seen = world.resource<Seen>();

  CHECK(seen.perStep.at(0).size() == 3);
  CHECK(seen.perStep.at(1).empty());
}

TEST_CASE("an exclusive system with a Changed query does not see its own writes") {
  Fixture fixture;

  fixture.engine.addSystem<&raiseAndCountExclusively>(Update{}, "raiseAndCountExclusively");

  stepTimes(fixture.engine, 3);

  const Seen& seen = fixture.seen();

  CHECK(seen.perStep.at(0).size() == 2);
  CHECK(seen.perStep.at(1).empty());
  CHECK(seen.perStep.at(2).empty());
}

TEST_CASE("a reader and a writer of one phase see each other's writes in either order, on 1 and 4 threads") {
  for (const uint32_t threadCount : threadCounts) {
    for (const bool writerFirst : {true, false}) {
      Fixture fixture(threadCount);

      auto reader = fixture.engine.addSystem<&collectChangedHealth>(Update{}, "reader");
      auto writer = fixture.engine.addSystem<&raiseFirstHealth>(Update{}, "writer");

      if (writerFirst) {
        reader.after("writer");
      } else {
        writer.after("reader");
      }

      stepTimes(fixture.engine, 3);

      const Seen& seen = fixture.seen();

      CHECK(seen.perStep.at(0).size() == 2);
      CHECK(seen.perStep.at(1) == std::vector<oly::ecs::Entity>{fixture.written});
      CHECK(seen.perStep.at(2) == std::vector<oly::ecs::Entity>{fixture.written});

      CHECK_INVARIANTS(fixture.world);
    }
  }
}
