#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "components.hpp"
#include "oly/app/engine.hpp"

using oly::app::Engine;
using oly::app::Extract;
using oly::app::ExtractBefore;
using oly::app::Extracted;
using oly::app::ExtractInto;
using oly::app::FrameRes;
using oly::app::Lookup;
using oly::app::Query;
using oly::app::Render;
using oly::app::Res;
using oly::app::Update;

namespace {

  struct Health {
    int value;
  };

  struct Steps {
    int count = 0;
  };

  struct Extractions {
    int count = 0;
  };

  struct Pending {
    std::vector<oly::ecs::Entity> entities;
  };

  struct Total {
    int value = 0;
  };

  struct Copied {
    int value = 0;
  };

  struct History {
    std::vector<int> numbers;
  };

  struct HistoryLog {
    std::vector<std::vector<int>> perFrame;
  };

  struct Seen {
    int count = 0;
  };

  struct SeenLog {
    std::vector<int> perFrame;
  };

  struct Fills {
    int count = 0;
  };

  std::vector<std::string> sequence;

  void stepName() {
    sequence.push_back("step");
  }

  void extractName() {
    sequence.push_back("extract");
  }

  void beforeName() {
    sequence.push_back("before");
  }

  void renderName() {
    sequence.push_back("render");
  }

  void countStep(Res<Steps> steps) {
    ++steps->count;
  }

  void extractTotal(Res<const Steps> steps, ExtractInto<Total> total) {
    total->value = steps->count;
  }

  void copyTotal(Extracted<Total> total, FrameRes<Copied> copied) {
    copied->value = total->value;
  }

  void extractHistory(Res<Extractions> extractions, ExtractInto<History> history) {
    ++extractions->count;
    history->numbers.push_back(extractions->count);
  }

  void copyHistory(Extracted<History> history, FrameRes<HistoryLog> log) {
    log->perFrame.push_back(history->numbers);
  }

  void raisePending(Lookup<Health> healths, Res<Pending> pending) {
    for (const oly::ecs::Entity entity : pending->entities) {
      healths.get(entity).value += 1;
    }

    pending->entities.clear();
  }

  void extractChanged(Query<const Health, oly::ecs::Changed<Health>> rows, ExtractInto<Seen> seen) {
    seen->count = 0;

    rows.each([&](oly::ecs::Entity, const Health&) { ++seen->count; });
  }

  void copySeen(Extracted<Seen> seen, FrameRes<SeenLog> log) {
    log->perFrame.push_back(seen->count);
  }

  void countFill(FrameRes<Fills> fills) {
    ++fills->count;
  }

}

TEST_CASE("Extract runs after the fixed steps and before Render, every frame") {
  sequence.clear();

  oly::ecs::World world;
  Engine engine(world);

  engine.addSystem<&stepName>(Update{}, "step");
  engine.addSystem<&extractName>(Extract{}, "extract");
  engine.addSystem<&renderName>(Render{}, "render");

  engine.frame(0.0);
  engine.frame(1.0 / 60);

  CHECK(sequence == std::vector<std::string>{"extract", "render", "step", "extract", "render"});
}

TEST_CASE("Render reads what Extract wrote in the same frame") {
  oly::ecs::World world;
  Steps& steps = world.insertResource(Steps{});
  Engine engine(world);

  engine.addSnapshot<Total>();

  Copied& copied = engine.insertFrameResource(Copied{});

  engine.addSystem<&countStep>(Update{}, "countStep");
  engine.addSystem<&extractTotal>(Extract{}, "extractTotal");
  engine.addSystem<&copyTotal>(Render{}, "copyTotal");

  engine.frame(0.0);

  for (int frameIndex = 1; frameIndex <= 4; ++frameIndex) {
    engine.frame(frameIndex / 60.0);

    CHECK(steps.count == frameIndex);
    CHECK(copied.value == steps.count);
  }
}

TEST_CASE("the back instance is two extractions old") {
  oly::ecs::World world;

  world.insertResource(Extractions{});

  Engine engine(world);

  engine.addSnapshot<History>();

  HistoryLog& log = engine.insertFrameResource(HistoryLog{});

  engine.addSystem<&extractHistory>(Extract{}, "extractHistory");
  engine.addSystem<&copyHistory>(Render{}, "copyHistory");

  for (int frameIndex = 0; frameIndex < 5; ++frameIndex) {
    engine.frame(frameIndex / 60.0);
  }

  REQUIRE(log.perFrame.size() == 5);
  CHECK(log.perFrame[3] == std::vector<int>{2, 4});
  CHECK(log.perFrame[4] == std::vector<int>{1, 3, 5});
}

TEST_CASE("Changed sees the changes since the last fill of the same buffer") {
  oly::ecs::World world;

  const oly::ecs::Entity first = world.spawn(Health{1});
  const oly::ecs::Entity second = world.spawn(Health{1});

  world.spawn(Health{1});

  Pending& pending = world.insertResource(Pending{});
  Engine engine(world);

  engine.addSnapshot<Seen>();

  SeenLog& log = engine.insertFrameResource(SeenLog{});

  engine.addSystem<&raisePending>(Update{}, "raisePending");
  engine.addSystem<&extractChanged>(Extract{}, "extractChanged");
  engine.addSystem<&copySeen>(Render{}, "copySeen");

  engine.frame(0.0);

  pending.entities.push_back(first);
  engine.frame(1.0 / 60);

  pending.entities.push_back(second);
  engine.frame(2.0 / 60);

  engine.frame(3.0 / 60);
  engine.frame(4.0 / 60);

  CHECK(log.perFrame == std::vector<int>{3, 3, 2, 1, 0});
}

TEST_CASE("an extraction with no new step still runs") {
  oly::ecs::World world;

  world.spawn(Health{1});

  Engine engine(world);

  engine.addSnapshot<Seen>();

  SeenLog& log = engine.insertFrameResource(SeenLog{});
  Fills& fills = engine.insertFrameResource(Fills{});

  engine.addSystem<&extractChanged>(Extract{}, "extractChanged");
  engine.addSystem<&copySeen>(Render{}, "copySeen");
  engine.addSystem<&countFill>(Render{}, "countFill");

  for (int frameIndex = 0; frameIndex < 4; ++frameIndex) {
    engine.frame(frameIndex * 0.001);
  }

  CHECK(fills.count == 4);
  CHECK(log.perFrame == std::vector<int>{1, 1, 0, 0});
}

TEST_CASE("ExtractBefore runs after the fixed steps and before Extract") {
  oly::ecs::World world;

  Engine engine(world);

  engine.addSystem<&extractName>(Extract{}, "extract");
  engine.addSystem<&beforeName>(ExtractBefore{}, "before");
  engine.addSystem<&stepName>(Update{}, "step");
  engine.frame(0.0);
  sequence.clear();

  engine.frame(1.0 / 60);

  CHECK(sequence == std::vector<std::string>{"step", "before", "extract"});
}
