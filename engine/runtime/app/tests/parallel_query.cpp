// The C++ exception crosses the Engine, which is only safe outside Emscripten, and the web build runs one thread.
#if !defined(__EMSCRIPTEN__)
#include <doctest/doctest.h>

#include <atomic>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <thread>
#include <vector>

#include "alloc_counter.hpp"
#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/handler.hpp"
#include "oly/app/parallel.hpp"

using oly::app::BlockContext;
using oly::app::BlockOutputs;
using oly::app::Commands;
using oly::app::Engine;
using oly::app::EngineConfig;
using oly::app::Events;
using oly::app::Extract;
using oly::app::HandlerContext;
using oly::app::Lookup;
using oly::app::ParallelBlockRows;
using oly::app::Query;
using oly::app::Render;
using oly::app::Res;
using oly::app::Update;

namespace {

  struct Cell {
    float x = 0;
    float y = 0;
  };

  struct Marked {};

  struct Draws {
    uint64_t next = 0;
  };

  struct Respawn {
    Cell* cell;
  };

  struct BlockInfo {
    uint32_t index;
    uint32_t spanSize;
    uint32_t entityCount;
  };

  struct Report {
    std::vector<BlockInfo> infos;
  };

  struct Ping {
    uint32_t value;
  };

  struct Pings {
    std::vector<uint32_t> values;
  };

  struct Probe {
    size_t allocations = 0;
  };

  struct Armed {
    std::atomic<bool> value{true};

    Armed() = default;
    Armed(const Armed&) {}
  };

  struct Ran {
    int count = 0;
  };

  struct ThreadOf {
    std::thread::id id;
  };

  struct Threads {
    std::vector<std::thread::id> ids;
  };

  void moveAll(Query<Cell> cells, Res<Draws> draws) {
    BlockOutputs<Respawn> respawns = cells.eachParallel<Respawn>([](BlockContext<Respawn>& block, Cell& cell) {
      if (cell.x > 100.0f) {
        block.output(Respawn{&cell});

        return;
      }

      cell.x += 1.0f;
    });

    respawns.each([&](const Respawn& respawn) { respawn.cell->x = static_cast<float>(draws->next++); });
  }

  void moveAllCounted(Query<Cell> cells, Res<Draws> draws, Res<Probe> probe) {
    const size_t before = allocationCount();

    moveAll(cells, draws);

    probe->allocations = allocationCount() - before;
  }

  void touchEachRow(Query<Cell> cells) {
    cells.eachParallel([](BlockContext<oly::app::NoOutput>&, Cell& cell) { cell.y += 1.0f; });
  }

  void reportBlocks(Query<Cell> cells, Res<Report> report) {
    BlockOutputs<BlockInfo> infos = cells.eachBlockParallel<BlockInfo>([](BlockContext<BlockInfo>& block, std::span<Cell> span) { block.output(BlockInfo{block.index(), static_cast<uint32_t>(span.size()), static_cast<uint32_t>(block.entities().size())}); });

    report->infos.clear();
    infos.each([&](const BlockInfo& info) { report->infos.push_back(info); });
  }

  void blockCommands(Query<const A> query) {
    query.eachParallel([](BlockContext<oly::app::NoOutput>& block, oly::ecs::Entity entity, const A& a) {
      if (a.value % 2 == 1) {
        block.commands().destroy(entity);
      } else {
        block.commands().add(entity, Marked{});
      }
    });
  }

  struct First {
    oly::ecs::Entity entity;
  };

  void commandsAroundLoop(Query<const A> query, Res<const First> first, Commands commands) {
    commands.add(first->entity, B{1, 0});

    query.eachParallel([](BlockContext<oly::app::NoOutput>& block, oly::ecs::Entity entity, const A&) { block.commands().add(entity, B{2, 0}); });

    commands.add(first->entity, B{3, 0});
  }

  void pingOnceFromBlocksOfA(Query<const A> query) {
    query.eachBlockParallel([](BlockContext<oly::app::NoOutput>& block, std::span<const A>) { block.emit(Ping{block.index()}); });
  }

  void pingOnceFromBlocksOfB(Query<const B> query) {
    query.eachBlockParallel([](BlockContext<oly::app::NoOutput>& block, std::span<const B>) { block.emit(Ping{block.index()}); });
  }

  void collectPings(HandlerContext& context) {
    Pings& pings = *static_cast<Pings*>(context.userData());

    for (const Ping& ping : context.events<Ping>()) {
      pings.values.push_back(ping.value);
    }
  }

  void throwOnBlockFive(Query<const A> query, Res<Armed> armed, Res<Ran> ran) {
    ++ran->count;

    query.eachBlockParallel([&](BlockContext<oly::app::NoOutput>& block, std::span<const A>) {
      if (block.index() == 5 && armed->value.exchange(false)) {
        throw std::runtime_error("block failed");
      }
    });
  }

  void recordThreadsPerBlock(Query<const A> query, Res<Threads> threads) {
    BlockOutputs<ThreadOf> blocks = query.eachBlockParallel<ThreadOf>([](BlockContext<ThreadOf>& block, std::span<const A>) { block.output(ThreadOf{std::this_thread::get_id()}); });

    blocks.each([&](const ThreadOf& thread) { threads->ids.push_back(thread.id); });
  }

  EngineConfig threads(uint32_t count) {
    EngineConfig config;
    config.threadCount = count;

    return config;
  }

  void runSteps(Engine& engine, int steps) {
    engine.frame(0.0);

    for (int step = 1; step <= steps; ++step) {
      engine.frame(static_cast<double>(step) / 60.0);
    }
  }

  // Half of the rows are in a table that also holds B.
  void spawnCells(oly::ecs::World& world, uint32_t count) {
    for (uint32_t index = 0; index < count; ++index) {
      const Cell cell{static_cast<float>(index % 120), 0.0f};

      if (index % 2 == 0) {
        world.spawn(cell);
      } else {
        world.spawn(cell, B{index, 0});
      }
    }
  }

  std::vector<float> runMoveAll(uint32_t threadCount, uint64_t& draws) {
    oly::ecs::World world;
    Engine engine(world, threads(threadCount));
    Draws& state = world.insertResource(Draws());

    spawnCells(world, ParallelBlockRows * 3 + 7);
    engine.addSystem<&moveAll>(Update{}, "move");

    runSteps(engine, 50);

    CHECK_INVARIANTS(world);

    std::vector<float> xs;

    world.query<const Cell>().each([&](const Cell& cell) { xs.push_back(cell.x); });
    draws = state.next;

    return xs;
  }

  struct Survivors {
    std::vector<uint64_t> values;
    size_t marked = 0;
  };

  Survivors runBlockCommands(uint32_t threadCount) {
    oly::ecs::World world;

    oly::ecs::componentId<Marked>();

    Engine engine(world, threads(threadCount));

    for (uint64_t index = 0; index < ParallelBlockRows * 2 + 5; ++index) {
      world.spawn(A{index});
    }

    engine.addSystem<&blockCommands>(Update{}, "commands");

    engine.frame(0.0);
    engine.frame(1.0 / 60.0);

    CHECK_INVARIANTS(world);

    Survivors survivors;

    world.query<const A>().each([&](const A& a) { survivors.values.push_back(a.value); });
    world.query<const A>(oly::ecs::With<Marked>{}).each([&](const A&) { ++survivors.marked; });

    return survivors;
  }

  std::vector<uint32_t> runPingOrder(uint32_t threadCount) {
    oly::ecs::World world;
    Engine engine(world, threads(threadCount));
    Pings pings;

    engine.declareEvent<Ping>();
    engine.on<Ping>("collect", collectPings, &pings);

    for (uint64_t index = 0; index < ParallelBlockRows * 2 + 1; ++index) {
      world.spawn(A{index});
    }

    for (uint64_t index = 0; index < ParallelBlockRows + 1; ++index) {
      world.spawn(B{index, 0});
    }

    engine.addSystem<&pingOnceFromBlocksOfA>(Update{}, "a");
    engine.addSystem<&pingOnceFromBlocksOfB>(Update{}, "b");

    runSteps(engine, 3);

    return pings.values;
  }

  struct Rows {
    std::vector<oly::ecs::Entity> entities;
  };

  // A holds the index of its row, and the neighbour is the next row: the last row of a block reads a row of another block.
  void sumWithNeighbour(Query<Cell, const A> cells, Lookup<const A> lookup, Lookup<const Cell> written, Res<const Rows> rows) {
    cells.eachParallel([&](BlockContext<oly::app::NoOutput>&, Cell& cell, const A& a) {
      const oly::ecs::Entity neighbour = rows->entities[(a.value + 1) % rows->entities.size()];

      cell.x = static_cast<float>(a.value + lookup.get(neighbour).value);
      cell.y = written.has(neighbour) ? 1.0f : 0.0f;
    });
  }

  void writeOwnRowByLookup(Query<Cell> cells, Lookup<B> lookup) {
    cells.eachParallel([&](BlockContext<oly::app::NoOutput>&, oly::ecs::Entity entity, Cell& cell) {
      B& own = lookup.get(entity);

      own.second = own.first + 1;
      cell.x = static_cast<float>(own.second);
    });
  }

  // The second loop writes A, not Cell, so its blocks may read any Cell the first one wrote.
  void writeThenReadNeighbour(Query<Cell, const A> writer, Query<A> reader, Lookup<const Cell> lookup, Res<const Rows> rows) {
    writer.eachParallel([](BlockContext<oly::app::NoOutput>&, Cell& cell, const A& a) { cell.x = static_cast<float>(a.value); });

    reader.eachParallel([&](BlockContext<oly::app::NoOutput>&, A& a) {
      const oly::ecs::Entity neighbour = rows->entities[(a.value + 1) % rows->entities.size()];

      a.value = static_cast<uint64_t>(lookup.get(neighbour).x);
    });
  }

  constexpr uint32_t NeighbourRows = ParallelBlockRows * 3 + 7;

  template <auto System>
  void runOnRows(oly::ecs::World& world, uint32_t threadCount) {
    Engine engine(world, threads(threadCount));
    Rows& rows = world.insertResource(Rows());

    for (uint64_t index = 0; index < NeighbourRows; ++index) {
      rows.entities.push_back(world.spawn(Cell{}, A{index}, B{index, 0}));
    }

    engine.addSystem<System>(Update{}, "rows");

    runSteps(engine, 1);

    CHECK_INVARIANTS(world);
  }

}

TEST_CASE("eachParallel moves every row and orders the draws by block, on any thread count") {
  uint64_t serialDraws = 0;
  const std::vector<float> serial = runMoveAll(1, serialDraws);

  CHECK(serial.size() == ParallelBlockRows * 3 + 7);
  CHECK(serialDraws > 0);

  for (const uint32_t threadCount : {2u, 8u}) {
    uint64_t draws = 0;
    const std::vector<float> result = runMoveAll(threadCount, draws);

    CHECK(result == serial);
    CHECK(draws == serialDraws);
  }
}

TEST_CASE("every row is visited once for tables of 0, 1, ParallelBlockRows - 1 and + 1 rows") {
  for (const uint32_t threadCount : {1u, 8u}) {
    oly::ecs::World world;
    Engine engine(world, threads(threadCount));
    Report& report = world.insertResource(Report());

    for (uint32_t row = 0; row < ParallelBlockRows - 1; ++row) {
      world.spawn(Cell{});
    }

    world.spawn(Cell{}, A{1});

    for (uint32_t row = 0; row < ParallelBlockRows + 1; ++row) {
      world.spawn(Cell{}, B{1, 1});
    }

    const oly::ecs::Entity gone = world.spawn(Cell{}, A{1}, B{1, 1});

    world.destroy(gone);

    engine.addSystem<&touchEachRow>(Update{}, "touch");
    engine.addSystem<&reportBlocks>(Update{}, "report").after("touch");

    runSteps(engine, 1);

    CHECK_INVARIANTS(world);

    size_t visited = 0;

    world.query<const Cell>().each([&](const Cell& cell) {
      CHECK(cell.y == 1.0f);

      ++visited;
    });

    CHECK(visited == ParallelBlockRows * 2 + 1);
    REQUIRE(report.infos.size() == 4);

    uint32_t total = 0;

    for (uint32_t index = 0; index < report.infos.size(); ++index) {
      CHECK(report.infos[index].index == index);
      CHECK(report.infos[index].spanSize == report.infos[index].entityCount);
      CHECK(report.infos[index].spanSize <= ParallelBlockRows);

      total += report.infos[index].spanSize;
    }

    CHECK(total == ParallelBlockRows * 2 + 1);
  }
}

TEST_CASE("block commands destroy and tag the same entities on any thread count") {
  const Survivors serial = runBlockCommands(1);

  CHECK(serial.values.size() == ParallelBlockRows + 3);
  CHECK(serial.marked == serial.values.size());

  for (const uint32_t threadCount : {2u, 8u}) {
    const Survivors result = runBlockCommands(threadCount);

    CHECK(result.values == serial.values);
    CHECK(result.marked == serial.marked);
  }
}

TEST_CASE("commands before, between and after a parallel loop reach the flush in the serial order") {
  for (const uint32_t threadCount : {1u, 8u}) {
    oly::ecs::World world;
    Engine engine(world, threads(threadCount));
    First& first = world.insertResource(First());
    std::vector<oly::ecs::Entity> entities;

    for (uint64_t index = 0; index < ParallelBlockRows + 5; ++index) {
      entities.push_back(world.spawn(A{index}));
    }

    first.entity = entities.front();
    engine.addSystem<&commandsAroundLoop>(Update{}, "around");

    runSteps(engine, 1);

    CHECK_INVARIANTS(world);

    CHECK(world.get<B>(entities.front()).first == 3);

    for (size_t index = 1; index < entities.size(); ++index) {
      CHECK(world.get<B>(entities[index]).first == 2);
    }
  }
}

TEST_CASE("two side-by-side systems with a parallel query each emit in system, then block, order") {
  const std::vector<uint32_t> serial = runPingOrder(1);
  const std::vector<uint32_t> pattern{0, 1, 2, 0, 1};

  REQUIRE(serial.size() == pattern.size() * 3);

  for (size_t index = 0; index < serial.size(); ++index) {
    CHECK(serial[index] == pattern[index % pattern.size()]);
  }

  CHECK(runPingOrder(4) == serial);
}

TEST_CASE("a block that throws reaches the frame caller and the Engine recovers") {
  oly::ecs::World world;
  Engine engine(world, threads(4));

  world.insertResource(Armed());

  Ran& ran = world.insertResource(Ran());

  for (uint64_t index = 0; index < ParallelBlockRows * 8; ++index) {
    world.spawn(A{index});
  }

  engine.addSystem<&throwOnBlockFive>(Update{}, "thrower");

  engine.frame(0.0);

  CHECK_THROWS_WITH(engine.frame(1.0 / 60.0), "block failed");
  CHECK_FALSE(world.isIterating());

  CHECK_INVARIANTS(world);

  engine.frame(2.0 / 60.0);

  const int before = ran.count;

  engine.frame(3.0 / 60.0);
  engine.frame(4.0 / 60.0);

  CHECK(ran.count == before + 2);
  CHECK_FALSE(world.isIterating());

  CHECK_INVARIANTS(world);
}

TEST_CASE("a parallel query in the frame schedule runs its blocks on the calling thread") {
  oly::ecs::World world;
  Engine engine(world, threads(8));
  Threads& recorded = world.insertResource(Threads());

  for (uint64_t index = 0; index < ParallelBlockRows * 3; ++index) {
    world.spawn(A{index});
  }

  engine.addSystem<&recordThreadsPerBlock>(Extract{}, "threads");

  runSteps(engine, 2);

  REQUIRE(!recorded.ids.empty());

  for (const std::thread::id id : recorded.ids) {
    CHECK(id == std::this_thread::get_id());
  }
}

TEST_CASE("a warm step allocates nothing") {
  for (const uint32_t threadCount : {1u, 8u}) {
    oly::ecs::World world;
    Engine engine(world, threads(threadCount));

    world.insertResource(Draws());

    Probe& probe = world.insertResource(Probe());

    spawnCells(world, ParallelBlockRows * 3 + 7);
    engine.addSystem<&moveAllCounted>(Update{}, "move");

    runSteps(engine, 10);

    CHECK(probe.allocations == 0);
  }
}

namespace {

  struct ChangedRows {
    std::vector<std::vector<oly::ecs::Entity>> perStep;
  };

  struct AllRows {
    std::vector<oly::ecs::Entity> entities;
  };

  void collectChangedCells(Query<const Cell, oly::ecs::Changed<Cell>> cells, Res<ChangedRows> changed) {
    BlockOutputs<oly::ecs::Entity> outputs = cells.eachParallel<oly::ecs::Entity>([](BlockContext<oly::ecs::Entity>& block, oly::ecs::Entity entity, const Cell&) { block.output(entity); });
    std::vector<oly::ecs::Entity>& step = changed->perStep.emplace_back();

    outputs.each([&](const oly::ecs::Entity& entity) { step.push_back(entity); });
  }

  void touchEveryFifthCell(oly::app::Lookup<Cell> cells, Res<const AllRows> rows) {
    for (size_t index = 0; index < rows->entities.size(); index += 5) {
      cells.get(rows->entities[index]).x += 1.0f;
    }
  }

  std::vector<std::vector<oly::ecs::Entity>> changedPerStep(uint32_t threadCount, std::vector<oly::ecs::Entity>& everyFifth) {
    oly::ecs::World world;
    Engine engine(world, threads(threadCount));
    ChangedRows& changed = world.insertResource(ChangedRows());
    AllRows& rows = world.insertResource(AllRows());

    for (uint32_t index = 0; index < ParallelBlockRows + 37; ++index) {
      rows.entities.push_back(world.spawn(Cell{}));
    }

    for (uint32_t index = 0; index < 20; ++index) {
      rows.entities.push_back(world.spawn(Cell{}, B{1, 1}));
    }

    for (size_t index = 0; index < rows.entities.size(); index += 5) {
      everyFifth.push_back(rows.entities[index]);
    }

    engine.addSystem<&collectChangedCells>(oly::app::UpdateBefore{}, "collect");
    engine.addSystem<&touchEveryFifthCell>(Update{}, "touch");

    runSteps(engine, 3);

    return changed.perStep;
  }

}

TEST_CASE("eachParallel with Changed visits the rows each visits, on 1 and 4 threads") {
  std::vector<oly::ecs::Entity> everyFifth;
  const auto serial = changedPerStep(1, everyFifth);

  std::vector<oly::ecs::Entity> unused;
  const auto parallel = changedPerStep(4, unused);

  REQUIRE(serial.size() == 3);
  CHECK(serial[0].size() == ParallelBlockRows + 37 + 20);
  CHECK(serial[1].size() == everyFifth.size());
  CHECK(serial[2].size() == everyFifth.size());
  CHECK(parallel == serial);
}

TEST_CASE("an unfiltered eachParallel marks every row of its blocks") {
  for (const uint32_t threadCount : {1u, 4u}) {
    oly::ecs::World world;
    Engine engine(world, threads(threadCount));
    std::vector<oly::ecs::Entity> entities;

    for (uint32_t index = 0; index < ParallelBlockRows + 37; ++index) {
      entities.push_back(world.spawn(Cell{}));
    }

    engine.addSystem<&touchEachRow>(Update{}, "touch");

    runSteps(engine, 1);

    for (const oly::ecs::Entity entity : entities) {
      CHECK(world.changeTickOf<Cell>(entity) == world.changeTickOf<Cell>(entities.front()));
      CHECK(world.changeTickOf<Cell>(entity) > 1);
    }

    CHECK_INVARIANTS(world);
  }
}

TEST_CASE("a block reads through a Lookup the component its loop only reads, of any entity") {
  for (const uint32_t threadCount : {1u, 8u}) {
    oly::ecs::World world;

    runOnRows<&sumWithNeighbour>(world, threadCount);

    world.query<const Cell, const A>().each([](const Cell& cell, const A& a) {
      CHECK(cell.x == static_cast<float>(a.value + (a.value + 1) % NeighbourRows));
      CHECK(cell.y == 1.0f);
    });
  }
}

TEST_CASE("a block writes its own entities through a mutable Lookup of a component its loop does not iterate") {
  for (const uint32_t threadCount : {1u, 8u}) {
    oly::ecs::World world;

    runOnRows<&writeOwnRowByLookup>(world, threadCount);

    world.query<const Cell, const B>().each([](const Cell& cell, const B& b) {
      CHECK(b.second == b.first + 1);
      CHECK(cell.x == static_cast<float>(b.second));
    });
  }
}

TEST_CASE("a parallel loop reads any row of what an earlier loop of the system wrote") {
  for (const uint32_t threadCount : {1u, 8u}) {
    oly::ecs::World world;

    runOnRows<&writeThenReadNeighbour>(world, threadCount);

    world.query<const A, const B>().each([](const A& a, const B& b) { CHECK(a.value == (b.first + 1) % NeighbourRows); });
  }
}
#endif
