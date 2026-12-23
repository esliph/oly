// The C++ exception crosses the Engine, which is only safe outside Emscripten, and the web build runs one thread.
#if !defined(__EMSCRIPTEN__)
#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

#include "components.hpp"
#include "machines.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/handler.hpp"

using oly::app::Commands;
using oly::app::Engine;
using oly::app::EngineConfig;
using oly::app::Events;
using oly::app::Extract;
using oly::app::HandlerContext;
using oly::app::Query;
using oly::app::Render;
using oly::app::Res;
using oly::app::Update;

namespace {

  // The only shared write of these tests: a system that touches one does it through the atomic.
  struct Counter {
    mutable std::atomic<int> value{0};

    Counter() = default;
    Counter(const Counter&) {}
  };

  struct Tickets : Counter {};

  struct Gate : Counter {};

  struct Running : Counter {};

  struct Stamp {
    uint32_t entry = 0;
    uint32_t exit = 0;
  };

  template <int Index>
  struct StampOf : Stamp {};

  template <int Index>
  struct Met {
    bool value = false;
  };

  template <int Index>
  void meetOther(Res<const Gate> gate, Res<Met<Index>> met) {
    gate->value.fetch_add(1);

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);

    while (gate->value.load() < 2 && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }

    met->value = gate->value.load() >= 2;
  }

  template <int Index>
  void takeTickets(Res<const Tickets> tickets, Res<StampOf<Index>> stamp) {
    stamp->entry = static_cast<uint32_t>(tickets->value.fetch_add(1));
    std::this_thread::yield();
    stamp->exit = static_cast<uint32_t>(tickets->value.fetch_add(1));
  }

  template <int Index>
  struct Ids {
    std::vector<oly::ecs::Entity> entities;
  };

  template <int Index>
  void spawnThree(Res<Ids<Index>> ids, const oly::app::StepInfo& step, Commands commands) {
    const uint64_t stepNumber = static_cast<uint64_t>(step.time * 60.0 + 0.5);

    for (uint64_t k = 0; k < 3; ++k) {
      ids->entities.push_back(commands.spawn(A{stepNumber * 10 + k}));
    }
  }

  template <int Index>
  struct Sum {
    uint64_t value = 0;
  };

  template <int Index>
  void sumA(Query<const A> query, Res<Sum<Index>> sum) {
    query.each([&](const A& a) { sum->value += a.value * (Index + 1); });
  }

  struct Ping {
    uint32_t value;
  };

  template <uint32_t First>
  void emitTwo(Events<Ping> pings) {
    pings.emit(Ping{First});
    pings.emit(Ping{First + 1});
  }

  void spawnFromCommands(Commands commands) {
    commands.spawn(A{7});
  }

  struct Pings {
    std::vector<uint32_t> values;
  };

  void collectPings(HandlerContext& context) {
    Pings& pings = *static_cast<Pings*>(context.userData());

    for (const Ping& ping : context.events<Ping>()) {
      pings.values.push_back(ping.value);
    }
  }

  struct AloneMax {
    int value = 0;
  };

  void spinWhileRunning(Res<const Running> running) {
    running->value.fetch_add(1);

    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(3);

    while (std::chrono::steady_clock::now() < end) {
      std::this_thread::yield();
    }

    running->value.fetch_sub(1);
  }

  void aloneSystem(Res<const Running> running, Res<AloneMax> maximum, Commands commands) {
    running->value.fetch_add(1);

    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(3);

    while (std::chrono::steady_clock::now() < end) {
      maximum->value = std::max(maximum->value, running->value.load());
      std::this_thread::yield();
    }

    running->value.fetch_sub(1);
    commands.spawn();
  }

  template <int Index>
  struct Calls {
    int count = 0;
  };

  template <int Index>
  void failOnFourthCall(Res<Calls<Index>> calls) {
    if (++calls->count == 4) {
      throw std::runtime_error("system failed");
    }
  }

  template <int Index>
  void countCalls(Res<Calls<Index>> calls) {
    ++calls->count;
  }

  void addToA(Query<A> query) {
    query.each([](A& a) { a.value += 1; });
  }

  void tripleA(Query<A> query) {
    query.each([](A& a) { a.value *= 3; });
  }

  template <int Index>
  void sumB(Query<const B> query, Res<Sum<Index>> sum) {
    query.each([&](const B& b) { sum->value += b.second; });
  }

  struct Where {
    std::thread::id thread;
  };

  void recordThread(Res<Where> where) {
    where->thread = std::this_thread::get_id();
  }

  // A running hash of the entities: index, generation and the A value, in query order.
  uint64_t worldHash(oly::ecs::World& world) {
    uint64_t hash = 14695981039346656037ull;

    world.query<const A>().each([&](oly::ecs::Entity entity, const A& a) {
      for (const uint64_t part : {uint64_t{entity.index}, uint64_t{entity.generation}, a.value}) {
        hash = (hash ^ part) * 1099511628211ull;
      }
    });

    return hash;
  }

  void runSteps(Engine& engine, int steps) {
    engine.frame(0.0);

    for (int step = 1; step <= steps; ++step) {
      engine.frame(static_cast<double>(step) / 60.0);
    }
  }

  EngineConfig threads(uint32_t count) {
    EngineConfig config;
    config.threadCount = count;

    return config;
  }

  template <int... Indices>
  void insertStamps(oly::ecs::World& world, std::integer_sequence<int, Indices...>) {
    (world.insertResource(StampOf<Indices>()), ...);
  }

  // s1 -> s2, s3 -> s4, ...: the first's exit ticket is below the second's entry ticket.
  template <int... Indices>
  bool constraintsHold(oly::ecs::World& world, std::integer_sequence<int, Indices...>) {
    const std::vector<const Stamp*> stamps{&world.resource<StampOf<Indices>>()...};
    bool holds = true;

    for (size_t index = 2; index < stamps.size(); index += 2) {
      holds = holds && stamps[index - 1]->exit < stamps[index]->entry;
    }

    return holds;
  }

  struct SpawnOrderResult {
    std::vector<oly::ecs::Entity> first;
    std::vector<oly::ecs::Entity> second;
    uint64_t hash;
    uint64_t sums;
  };

  SpawnOrderResult runSpawnOrder(uint32_t threadCount) {
    oly::ecs::World world;
    Engine engine(world, threads(threadCount));

    Ids<0>& first = world.insertResource(Ids<0>());
    Ids<1>& second = world.insertResource(Ids<1>());
    Sum<0>& sum0 = world.insertResource(Sum<0>());
    Sum<1>& sum1 = world.insertResource(Sum<1>());
    Sum<2>& sum2 = world.insertResource(Sum<2>());
    Sum<3>& sum3 = world.insertResource(Sum<3>());

    engine.addSystem<&sumA<0>>(Update{}, "m0");
    engine.addSystem<&sumA<1>>(Update{}, "m1");
    engine.addSystem<&spawnThree<0>>(Update{}, "spawnA");
    engine.addSystem<&spawnThree<1>>(Update{}, "spawnB");
    engine.addSystem<&sumA<2>>(Update{}, "t0");
    engine.addSystem<&sumA<3>>(Update{}, "t1");

    runSteps(engine, 20);

    CHECK_INVARIANTS(world);

    return SpawnOrderResult{first.entities, second.entities, worldHash(world), sum0.value + sum1.value + sum2.value + sum3.value};
  }

  struct OrderResult {
    std::vector<uint32_t> pings;
    uint64_t hash;
  };

  OrderResult runEventOrder(uint32_t threadCount) {
    oly::ecs::World world;
    Engine engine(world, threads(threadCount));
    Pings pings;

    engine.declareEvent<Ping>();
    engine.on<Ping>("collect", collectPings, &pings);
    engine.addSystem<&emitTwo<1>>(Update{}, "e1");
    engine.addSystem<&emitTwo<3>>(Update{}, "e2");
    engine.addSystem<&spawnFromCommands>(Update{}, "f");
    engine.addSystem<&emitTwo<5>>(Update{}, "g1");
    engine.addSystem<&emitTwo<7>>(Update{}, "g2");

    runSteps(engine, 3);

    CHECK_INVARIANTS(world);

    return OrderResult{pings.values, worldHash(world)};
  }

  uint64_t runDisjointStates(uint32_t threadCount) {
    oly::ecs::World world;
    Engine engine(world, threads(threadCount));

    engine.declareMachine(machines::game);
    world.insertResource(Sum<0>());
    world.insertResource(Sum<1>());

    for (uint64_t i = 0; i < 4096; ++i) {
      world.spawn(A{i}, B{i, 2 * i});
    }

    engine.addSystem<&addToA>(Update{}, "menuWrite").inStates({machines::menu});
    engine.addSystem<&tripleA>(Update{}, "playWrite").inStates({machines::playing});
    engine.addSystem<&sumB<0>>(Update{}, "read0");
    engine.addSystem<&sumB<1>>(Update{}, "read1");

    engine.frame(0.0);

    for (int step = 1; step <= 60; ++step) {
      if (step % 5 == 0) {
        engine.requestState(step % 10 == 0 ? machines::menu : machines::playing);
      }

      engine.frame(static_cast<double>(step) / 60.0);
    }

    CHECK_INVARIANTS(world);

    return worldHash(world);
  }

}

TEST_CASE("the Engine owns a pool of the configured size") {
  oly::ecs::World world;
  Engine one(world);
  Engine four(world, threads(4));

  CHECK(one.threadCount() == 1);
  CHECK(four.threadCount() == 4);
}

TEST_CASE("systems with no conflict and no constraint run side by side") {
  oly::ecs::World world;
  Engine engine(world, threads(4));

  world.insertResource(Gate());

  Met<0>& first = world.insertResource(Met<0>());
  Met<1>& second = world.insertResource(Met<1>());

  engine.addSystem<&meetOther<0>>(Update{}, "a");
  engine.addSystem<&meetOther<1>>(Update{}, "b");

  engine.frame(0.0);
  engine.frame(1.0 / 60.0);

  CHECK(first.value);
  CHECK(second.value);
}

TEST_CASE("on one thread, systems run in dispatch order") {
  oly::ecs::World world;
  Engine engine(world, threads(1));

  world.insertResource(Tickets());

  StampOf<0>& first = world.insertResource(StampOf<0>());
  StampOf<1>& second = world.insertResource(StampOf<1>());

  engine.addSystem<&takeTickets<0>>(Update{}, "a");
  engine.addSystem<&takeTickets<1>>(Update{}, "b");

  runSteps(engine, 1);

  CHECK(first.exit < second.entry);
}

TEST_CASE("constraints hold on 8 threads") {
  oly::ecs::World world;
  Engine engine(world, threads(8));

  world.insertResource(Tickets());
  insertStamps(world, std::make_integer_sequence<int, 10>());

  engine.addSystem<&takeTickets<0>>(Update{}, "s0");
  engine.addSystem<&takeTickets<1>>(Update{}, "s1");
  engine.addSystem<&takeTickets<2>>(Update{}, "s2").after("s1");
  engine.addSystem<&takeTickets<3>>(Update{}, "s3");
  engine.addSystem<&takeTickets<4>>(Update{}, "s4").after("s3");
  engine.addSystem<&takeTickets<5>>(Update{}, "s5");
  engine.addSystem<&takeTickets<6>>(Update{}, "s6").after("s5");
  engine.addSystem<&takeTickets<7>>(Update{}, "s7");
  engine.addSystem<&takeTickets<8>>(Update{}, "s8").after("s7");
  engine.addSystem<&takeTickets<9>>(Update{}, "s9");

  engine.frame(0.0);

  for (int step = 1; step <= 100; ++step) {
    engine.frame(static_cast<double>(step) / 60.0);

    CHECK(constraintsHold(world, std::make_integer_sequence<int, 10>()));
  }
}

TEST_CASE("entity ids and the world hash do not depend on the thread count") {
  const SpawnOrderResult serial = runSpawnOrder(1);

  CHECK(serial.first.size() == 60);

  for (const uint32_t threadCount : {2u, 8u}) {
    const SpawnOrderResult result = runSpawnOrder(threadCount);

    CHECK(result.first == serial.first);
    CHECK(result.second == serial.second);
    CHECK(result.hash == serial.hash);
    CHECK(result.sums == serial.sums);
  }
}

TEST_CASE("systems of disjoint states write one component with no order on any thread count") {
  CHECK(runDisjointStates(8) == runDisjointStates(1));
}

TEST_CASE("commands and events reach the flush in dispatch order") {
  const OrderResult serial = runEventOrder(1);

  REQUIRE(serial.pings.size() == 24);
  CHECK(serial.pings[0] == 1);
  CHECK(serial.pings[7] == 8);

  for (const uint32_t threadCount : {2u, 8u}) {
    const OrderResult result = runEventOrder(threadCount);

    CHECK(result.pings == serial.pings);
    CHECK(result.hash == serial.hash);
  }
}

TEST_CASE("a system with Commands runs alone") {
  oly::ecs::World world;
  Engine engine(world, threads(8));

  world.insertResource(Running());

  AloneMax& maximum = world.insertResource(AloneMax());

  engine.addSystem<&spinWhileRunning>(Update{}, "o1");
  engine.addSystem<&spinWhileRunning>(Update{}, "o2");
  engine.addSystem<&aloneSystem>(Update{}, "p");
  engine.addSystem<&spinWhileRunning>(Update{}, "q1");
  engine.addSystem<&spinWhileRunning>(Update{}, "q2");

  runSteps(engine, 30);

  CHECK(maximum.value == 1);

  CHECK_INVARIANTS(world);
}

TEST_CASE("an exception on a worker reaches the frame caller and the Engine recovers") {
  oly::ecs::World world;
  Engine engine(world, threads(4));

  Calls<0>& thrower = world.insertResource(Calls<0>());
  Calls<1>& bystander = world.insertResource(Calls<1>());

  engine.addSystem<&failOnFourthCall<0>>(Update{}, "x1");
  engine.addSystem<&countCalls<1>>(Update{}, "x2");

  engine.frame(0.0);
  engine.frame(1.0 / 60.0);
  engine.frame(2.0 / 60.0);
  engine.frame(3.0 / 60.0);

  CHECK_THROWS_WITH(engine.frame(4.0 / 60.0), "system failed");

  // The frame after an interrupted one only records the time.
  engine.frame(5.0 / 60.0);

  const int bystanderBefore = bystander.count;

  engine.frame(6.0 / 60.0);
  engine.frame(7.0 / 60.0);

  CHECK(thrower.count == 6);
  CHECK(bystander.count == bystanderBefore + 2);

  CHECK_INVARIANTS(world);
}

TEST_CASE("two Engines at 4 threads, destroyed right after their frames") {
  oly::ecs::World firstWorld;
  oly::ecs::World secondWorld;

  Engine first(firstWorld, threads(4));
  Engine second(secondWorld, threads(4));

  firstWorld.insertResource(Gate());
  secondWorld.insertResource(Gate());

  Met<0>& firstMet = firstWorld.insertResource(Met<0>());
  Met<1>& firstOtherMet = firstWorld.insertResource(Met<1>());

  secondWorld.insertResource(Met<0>());
  secondWorld.insertResource(Met<1>());

  first.addSystem<&meetOther<0>>(Update{}, "a");
  first.addSystem<&meetOther<1>>(Update{}, "b");
  second.addSystem<&meetOther<0>>(Update{}, "a");
  second.addSystem<&meetOther<1>>(Update{}, "b");

  first.frame(0.0);
  second.frame(0.0);

  for (int step = 1; step <= 10; ++step) {
    first.frame(static_cast<double>(step) / 60.0);
    second.frame(static_cast<double>(step) / 60.0);
  }

  CHECK(firstMet.value);
  CHECK(firstOtherMet.value);
}

TEST_CASE("the extraction schedule stays on the calling thread") {
  oly::ecs::World world;
  Engine engine(world, threads(8));
  Where& where = world.insertResource(Where());

  engine.addSystem<&recordThread>(Extract{}, "where");

  runSteps(engine, 3);

  CHECK(where.thread == std::this_thread::get_id());
}
#endif
