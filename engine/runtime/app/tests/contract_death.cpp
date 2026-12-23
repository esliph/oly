// Each case violates an app contract and must trigger OLY_ASSERT with the required substrings; it is only compiled with
// asserts enabled. Same protocol as the ecs contract_death.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include "clock_table.hpp"
#include "machines.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/frame_service.hpp"
#include "oly/app/handler.hpp"
#include "oly/app/host_devices.hpp"
#include "oly/app/plugin.hpp"
#include "oly/app/plugin_configs.hpp"
#include "oly/app/service.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/app/task_context.hpp"
#include "oly/assets/loader.hpp"
#include "oly/assets/memory_source.hpp"
#include "oly/assets/server.hpp"
#include "oly/assets/source.hpp"
#include "oly/core/assert.hpp"
#include "oly/input/action_map.hpp"

namespace {

  struct DeathText {};

}

template <>
struct oly::core::Identity<DeathText> {
  static constexpr std::string_view qualifiedName = "app_death::DeathText";
};

namespace {

  using oly::app::Engine;
  using oly::app::HandlerContext;
  using oly::app::Res;
  using oly::app::State;
  using oly::app::StateRequest;
  using oly::app::SystemInfo;
  using oly::app::TaskContext;
  using oly::app::TaskHandle;
  using oly::app::Update;

  // A system reaches the Engine only through this non-owning handle: the cases below call the Engine during a frame.
  struct EngineHandle {
    Engine* engine;
  };

  void idle() {}

  struct Needed {};

  struct Unannounced {
    int value;
  };

  struct DeathFirst {};

  struct DeathSecond {};

  struct DeathOverlay {};

  const std::vector<const char*>* g_required = nullptr;

  void handler(const char* message) noexcept {
    std::fprintf(stderr, "%s\n", message);

    if (g_required) {
      for (const char* needle : *g_required) {
        if (!std::strstr(message, needle)) {
          std::fprintf(stderr, "message missing the required substring: \"%s\"\n", needle);
          std::fflush(stderr);
          std::_Exit(2);
        }
      }
    }

    std::fflush(stderr);
    std::_Exit(0);
  }

  void addSystemFromSystem(Res<EngineHandle> handle) {
    handle->engine->addSystem<&idle>(Update{}, "other");
  }

  void addSystemDuringFrame() {
    oly::ecs::World world;
    Engine engine(world);

    world.insertResource(EngineHandle{&engine});
    engine.addSystem<&addSystemFromSystem>(Update{}, "adder");

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  void enableTimingFromSystem(Res<EngineHandle> handle) {
    handle->engine->setTimingEnabled(true);
  }

  void setTimingEnabledDuringFrame() {
    oly::ecs::World world;
    Engine engine(world);

    world.insertResource(EngineHandle{&engine});
    engine.addSystem<&enableTimingFromSystem>(Update{}, "enabler");

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  void idleWithResource(oly::app::Res<Needed>) {}

  struct Vitality {
    int value;
  };

  struct DeadTarget {
    oly::ecs::Entity entity;
  };

  void asksChangedOfDead(oly::app::Lookup<const Vitality> vitalities, oly::app::Res<const DeadTarget> target) {
    (void)vitalities.changed(target->entity);
  }

  void lookupChangedDeadEntity() {
    oly::ecs::World world;
    Engine engine(world);

    const oly::ecs::Entity entity = world.spawn(Vitality{1});

    world.destroy(entity);
    world.insertResource(DeadTarget{entity});
    engine.addSystem<&asksChangedOfDead>(oly::app::Update{}, "asker");

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  void idleWithEvent(oly::app::Events<Unannounced>) {}

  void whilePausedFrameSystem() {
    oly::ecs::World world;
    Engine engine(world);

    const auto system = engine.addSystem<&idle>(oly::app::Render{}, "drawing");

    engine.setWhilePaused(system.id(), true);
  }

  void whilePausedRebuildSystem() {
    oly::ecs::World world;
    Engine engine(world);

    const auto system = engine.addSystem<&idle>(oly::app::RebuildDerived{}, "rebuilding");

    engine.setWhilePaused(system.id(), true);
  }

  void whilePausedBeforeFramePhase() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&idle>(DeathOverlay{}, "overlay").whilePaused();
    engine.addPhase<DeathOverlay>(oly::app::Frame{}).after<oly::app::Render>();

    engine.frame(0.0);
  }

  void systemCycle() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&idle>(oly::app::Update{}, "a").before("b");
    engine.addSystem<&idle>(oly::app::Update{}, "b").before("a");

    engine.frame(0.0);
  }

  void phaseCycle() {
    oly::ecs::World world;
    Engine engine(world);

    engine.phase<oly::app::UpdateAfter>().before<oly::app::UpdateBefore>();

    engine.frame(0.0);
  }

  void unorderedPhases() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addPhase<DeathFirst>(oly::app::FixedStep{}).after<oly::app::Update>();
    engine.addPhase<DeathSecond>(oly::app::FixedStep{}).after<oly::app::Update>();

    engine.frame(0.0);
  }

  void duplicateSystemName() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&idle>(oly::app::Update{}, "twice");
    engine.addSystem<&idle>(oly::app::Update{}, "twice");
  }

  void addSystemAfterFirstFrame() {
    oly::ecs::World world;
    Engine engine(world);

    engine.frame(0.0);

    engine.addSystem<&idle>(oly::app::Update{}, "late");
  }

  struct Health {
    int value;
  };

  struct Gold {
    int value;
  };

  void writeHealth(oly::app::Query<Health> query) {
    query.each([](Health& health) { health.value += 1; });
  }

  void readHealth(oly::app::Query<const Health> query) {
    query.each([](const Health&) {});
  }

  void writeGold(oly::app::Res<Gold> gold) {
    gold->value += 1;
  }

  void readGold(oly::app::Res<const Gold> gold) {
    (void)gold;
  }

  void writeWriteConflict() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&writeHealth>(oly::app::Update{}, "healA");
    engine.addSystem<&writeHealth>(oly::app::Update{}, "healB");

    engine.frame(0.0);
  }

  void whilePausedConflict() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&writeHealth>(oly::app::Update{}, "healA");
    engine.addSystem<&writeHealth>(oly::app::Update{}, "healB").whilePaused();

    engine.frame(0.0);
  }

  void restrictionChangeConflict() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);
    engine.addSystem<&writeHealth>(oly::app::Update{}, "healA").inStates({machines::menu});

    const auto healB = engine.addSystem<&writeHealth>(oly::app::Update{}, "healB").inStates({machines::playing}).id();

    engine.frame(0.0);
    engine.setSystemStates(healB, {machines::menu});
    engine.frame(0.0);
  }

  void manyConflicts() {
    oly::ecs::World world;
    Engine engine(world);

    for (int index = 0; index < 8; ++index) {
      engine.addSystem<&writeHealth>(oly::app::Update{}, "healSystemWithALongName" + std::to_string(index));
    }

    engine.frame(0.0);
  }

  void readWriteConflict() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&writeHealth>(oly::app::Update{}, "heal");
    engine.addSystem<&readHealth>(oly::app::Update{}, "show");

    engine.frame(0.0);
  }

  void resourceConflict() {
    oly::ecs::World world;

    world.insertResource(Gold{0});

    Engine engine(world);

    engine.addSystem<&writeGold>(oly::app::Update{}, "earn");
    engine.addSystem<&readGold>(oly::app::Update{}, "show");

    engine.frame(0.0);
  }

  void missingConstraintTarget() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&idle>(oly::app::Update{}, "a").before("typo");

    engine.frame(0.0);
  }

  void contradictingCrossPhaseConstraint() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&idle>(oly::app::UpdateAfter{}, "late").before("early");
    engine.addSystem<&idle>(oly::app::UpdateBefore{}, "early");

    engine.frame(0.0);
  }

  void missingResource() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&idleWithResource>(oly::app::Update{}, "needy");

    engine.frame(0.0);
  }

  void undeclaredEvent() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&idleWithEvent>(oly::app::Update{}, "announcer");

    engine.frame(0.0);
  }

  void frameTimeBackwards() {
    oly::ecs::World world;
    Engine engine(world);

    engine.frame(1.0);
    engine.frame(0.5);
  }

  struct Ping {
    uint32_t value;
  };

  struct Absent {
    uint32_t value;
  };

  void readAbsentResource(oly::app::HandlerContext& context) {
    context.resource<Absent>();
  }

  void contextMissingResource() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareEvent<Ping>("Ping");
    engine.on<Ping>("reader", readAbsentResource);
    engine.emit(Ping{1});

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  struct Echo {
    uint32_t depth;
  };

  void nothing(HandlerContext&) {}

  void emitUndeclaredEvent() {
    oly::ecs::World world;
    Engine engine(world);

    engine.emit(Ping{});
  }

  struct BlockCell {
    float x = 0;
  };

  void emitsFromBlock(oly::app::Query<BlockCell> cells) {
    cells.eachParallel([](oly::app::BlockContext<oly::app::NoOutput>& block, BlockCell&) { block.emit(Ping{}); });
  }

  void blockEmitUndeclared() {
    oly::ecs::World world;
    Engine engine(world);

    world.spawn(BlockCell{});
    engine.addSystem<&emitsFromBlock>(Update{}, "emitter");

    engine.frame(0.0);
    engine.frame(1.0 / 60.0);
  }

  void nestsParallelLoops(oly::app::Query<BlockCell> cells, oly::app::Query<BlockCell> inner) {
    cells.eachParallel([&](oly::app::BlockContext<oly::app::NoOutput>&, BlockCell&) { inner.eachParallel([](oly::app::BlockContext<oly::app::NoOutput>&, BlockCell&) {}); });
  }

  void nestedParallelQuery() {
    oly::ecs::World world;
    Engine engine(world);

    world.spawn(BlockCell{});
    engine.addSystem<&nestsParallelLoops>(Update{}, "nester");

    engine.frame(0.0);
    engine.frame(1.0 / 60.0);
  }

  using BlockCells = oly::app::Query<BlockCell>;
  using CellBlock = oly::app::BlockContext<oly::app::NoOutput>;

  struct Neighbour {
    oly::ecs::Entity entity;
  };

  void getsWritten(BlockCells cells, oly::app::Lookup<const BlockCell> lookup, Res<const Neighbour> neighbour) {
    cells.eachParallel([&](CellBlock&, BlockCell& cell) { cell.x = lookup.get(neighbour->entity).x; });
  }

  void triesToGetWritten(BlockCells cells, oly::app::Lookup<BlockCell> lookup, Res<const Neighbour> neighbour) {
    cells.eachParallel([&](CellBlock&, BlockCell& cell) { cell.x = lookup.tryGet(neighbour->entity)->x; });
  }

  void asksChangedOfWritten(BlockCells cells, oly::app::Lookup<const BlockCell> lookup, Res<const Neighbour> neighbour) {
    cells.eachParallel([&](CellBlock&, BlockCell&) { (void)lookup.changed(neighbour->entity); });
  }

  void getsWrittenByBlockLoop(BlockCells cells, oly::app::Lookup<const BlockCell> lookup, Res<const Neighbour> neighbour) {
    cells.eachBlockParallel([&](CellBlock&, std::span<BlockCell> span) { span[0].x = lookup.get(neighbour->entity).x; });
  }

  void iteratesWritten(BlockCells cells, oly::app::Query<const BlockCell> others) {
    cells.eachParallel([&](CellBlock&, BlockCell&) { others.each([](const BlockCell&) {}); });
  }

  void iteratesBlocksOfWritten(BlockCells cells, oly::app::Query<const BlockCell> others) {
    cells.eachParallel([&](CellBlock&, BlockCell&) { others.eachBlock([](std::span<const BlockCell>) {}); });
  }

  void takesSingleWritten(BlockCells cells, oly::app::Query<const BlockCell> others) {
    cells.eachParallel([&](CellBlock&, BlockCell&) { (void)others.single(); });
  }

  void triesToTakeSingleWritten(BlockCells cells, oly::app::Query<const BlockCell> others) {
    cells.eachParallel([&](CellBlock&, BlockCell&) { (void)others.trySingle(); });
  }

  void filtersByChangedWritten(BlockCells cells, oly::app::Query<const Vitality, oly::ecs::Changed<BlockCell>> others) {
    cells.eachParallel([&](CellBlock&, BlockCell&) { others.each([](const Vitality&) {}); });
  }

  // One row, so no assert about the number of rows can fire before the one under test.
  template <auto System>
  void readInsideWritingLoop() {
    oly::ecs::World world;
    Engine engine(world);

    world.insertResource(Neighbour{world.spawn(BlockCell{}, Vitality{1})});
    engine.addSystem<System>(Update{}, "reader");

    engine.frame(0.0);
    engine.frame(1.0 / 60.0);
  }

  void onUndeclaredEvent() {
    oly::ecs::World world;
    Engine engine(world);

    engine.on<Ping>("h", nothing);
  }

  void declareEventTwice() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareEvent<Ping>();
    engine.declareEvent<Ping>();
  }

  void onFromSystem(Res<EngineHandle> handle) {
    handle->engine->on<Ping>("late", nothing);
  }

  void onDuringFrame() {
    oly::ecs::World world;
    Engine engine(world);

    world.insertResource(EngineHandle{&engine});
    engine.declareEvent<Ping>();
    engine.addSystem<&onFromSystem>(Update{}, "registrar");

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  void declareEventFromSystem(Res<EngineHandle> handle) {
    handle->engine->declareEvent<Echo>();
  }

  void declareEventDuringFrame() {
    oly::ecs::World world;
    Engine engine(world);

    world.insertResource(EngineHandle{&engine});
    engine.addSystem<&declareEventFromSystem>(Update{}, "declarer");

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  void declareActionFromSystem(Res<oly::input::ActionMap> actionMap) {
    actionMap->declareButton("late");
  }

  void declareActionDuringFrame() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&declareActionFromSystem>(Update{}, "declarer");

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  void actionOfAnotherEngine() {
    oly::ecs::World firstWorld;
    oly::ecs::World secondWorld;
    Engine first(firstWorld);
    Engine second(secondWorld);

    const oly::input::ButtonAction handle = oly::input::buttonAction("death::first_only");

    first.declareAction(handle.id);
    second.actions().button(handle);
  }

  void emitEchoAgain(HandlerContext& context) {
    context.emit(Echo{0});
  }

  void eventRoundLimit() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareEvent<Echo>("Echo");
    engine.on<Echo>("loop", emitEchoAgain);
    engine.emit(Echo{0});

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  void readWrongType(HandlerContext& context) {
    context.events<Echo>();
  }

  void eventsWrongType() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareEvent<Ping>();
    engine.declareEvent<Echo>();
    engine.on<Ping>("wrong", readWrongType);
    engine.emit(Ping{});

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  struct Mark {
    int value;
  };

  struct Other {
    double value;
  };

  void nothingTask(TaskContext&) {}

  void readWrongPayload(TaskContext& context) {
    context.payload<Other>();
  }

  void scheduleNegativeDelay() {
    oly::ecs::World world;
    Engine engine(world);

    engine.schedule().after(-1.0, nothingTask);
  }

  void scheduleNotFiniteDelay() {
    oly::ecs::World world;
    Engine engine(world);

    engine.schedule().after(NAN, nothingTask);
  }

  void everyZeroInterval() {
    oly::ecs::World world;
    Engine engine(world);

    engine.schedule().every(0.0, nothingTask);
  }

  void scheduleNullFunction() {
    oly::ecs::World world;
    Engine engine(world);

    engine.schedule().after(1.0, nullptr);
  }

  void taskPayloadWrongType() {
    oly::ecs::World world;
    Engine engine(world);

    engine.schedule().after(0.0, readWrongPayload, Mark{1});

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  void cancelSlotOutOfRange() {
    oly::ecs::World world;
    Engine engine(world);

    engine.schedule().cancel(TaskHandle{7, 0});
  }

  void declareMachineFromSystem(Res<EngineHandle> handle) {
    handle->engine->declareMachine(machines::waves);
  }

  void declareMachineDuringFrame() {
    oly::ecs::World world;
    Engine engine(world);

    world.insertResource(EngineHandle{&engine});
    engine.addSystem<&declareMachineFromSystem>(Update{}, "declarer");

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  void declareMachineTwice() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);
    engine.declareMachine(machines::game);
  }

  void requestStateOutOfRange() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);

    engine.requestState(State{machines::game.id, 5});
  }

  void machineUnresolved() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);

    engine.requestState(State{0, 0});
  }

  void machineUndeclared() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);

    engine.requestState(machines::assault);
  }

  void requestGameA(StateRequest<machines::Game> request) {
    request.request(machines::menu);
  }

  void requestGameB(StateRequest<machines::Game> request) {
    request.request(machines::playing);
  }

  void stateRequestConflict() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);
    engine.addSystem<&requestGameA>(Update{}, "a");
    engine.addSystem<&requestGameB>(Update{}, "b");

    engine.frame(0.0);
  }

  void requestOtherMachineFromSystem(StateRequest<machines::Game> request) {
    request.request(machines::assault);
  }

  void requestOtherMachine() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);
    engine.declareMachine(machines::waves);
    engine.addSystem<&requestOtherMachineFromSystem>(Update{}, "requester");

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  void machineSecondParent() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);
    engine.declareMachine(machines::boss);
    engine.declareMachine(machines::waves);
    engine.bindSubMachine(machines::waves, machines::playing);
    engine.bindSubMachine(machines::waves, machines::enraged);

    engine.frame(0.0);
  }

  void machineCycle() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);
    engine.declareMachine(machines::waves);
    engine.bindSubMachine(machines::game, machines::assault);
    engine.bindSubMachine(machines::waves, machines::playing);

    engine.frame(0.0);
  }

  void onEnterFromSystem(Res<EngineHandle> handle) {
    handle->engine->onEnter(machines::menu, "late", [](oly::app::StateContext&) {});
  }

  void onEnterDuringFrame() {
    oly::ecs::World world;
    Engine engine(world);

    world.insertResource(EngineHandle{&engine});
    engine.declareMachine(machines::game);
    engine.addSystem<&onEnterFromSystem>(Update{}, "registrar");

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  void setSystemStatesFromSystem(Res<EngineHandle> handle, const SystemInfo& self) {
    handle->engine->setSystemStates(self.id, {machines::menu});
  }

  void systemStatesDuringFrame() {
    oly::ecs::World world;
    Engine engine(world);

    world.insertResource(EngineHandle{&engine});
    engine.declareMachine(machines::game);
    engine.addSystem<&setSystemStatesFromSystem>(Update{}, "restrictor");

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  void scopeGameFromTask(TaskContext& context) {
    context.scopeTo(context.payload<oly::ecs::Entity>(), machines::game);
  }

  void scopeWavesFromTask(TaskContext& context) {
    context.scopeTo(context.payload<oly::ecs::Entity>(), machines::waves);
  }

  void scopeDeadEntity() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);

    const oly::ecs::Entity entity = world.spawn();

    world.destroy(entity);

    engine.requestState(machines::menu);
    engine.frame(0.0);
    engine.frame(1.0 / 60);

    engine.schedule().after(0.0, scopeGameFromTask, entity);

    engine.frame(2.0 / 60);
  }

  void scopeInactiveMachine() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);
    engine.declareMachine(machines::waves);
    engine.bindSubMachine(machines::waves, machines::playing);
    engine.schedule().after(0.0, scopeWavesFromTask, world.spawn());

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  void scopeUndeclaredMachine() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);
    engine.schedule().after(0.0, scopeWavesFromTask, world.spawn());

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  void systemStateMaskUndeclared() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);

    const auto system = engine.addSystem<&idle>(Update{}, "s").id();

    engine.setSystemStateMask(system, machines::game, 0b1000);
  }

  void systemStatesUnknownSystem() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);

    engine.setSystemStateMask(7, machines::game, 0b1);
  }

  void handlerStatesUnknownHandler() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);

    engine.setHandlerStateMask(7, machines::game, 0b1);
  }

  struct ProbePlugin : oly::app::Plugin {
    void install(Engine&) override {}
  };

  struct MissingPlugin : oly::app::Plugin {
    void install(Engine&) override {}
  };

  void installPluginTwice() {
    oly::ecs::World world;
    Engine engine(world);

    engine.installPlugin<ProbePlugin>();

    engine.installPlugin<ProbePlugin>();
  }

  void declareReflectionTwice() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareReflection({});

    engine.declareReflection({});
  }

  void declareReflectionAfterFirstFrame() {
    oly::ecs::World world;
    Engine engine(world);

    engine.frame(0.0);

    engine.declareReflection({});
  }

  void saveFromSystem(Res<EngineHandle> handle) {
    handle->engine->save();
  }

  void saveInsideSystem() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareReflection(clockTable);
    world.insertResource(EngineHandle{&engine});
    engine.addSystem<&saveFromSystem>(Update{}, "saver");

    engine.frame(0.0);
    engine.frame(1.0 / 60);
  }

  void saveWithoutReflection() {
    oly::ecs::World world;
    Engine engine(world);

    engine.save();
  }

  void saveWithPendingTask() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareReflection(clockTable);
    engine.schedule().after(1.0, nothingTask);

    engine.save();
  }

  void saveWithPendingStateRequest() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareReflection(clockTable);
    engine.declareMachine(machines::game);
    engine.requestState(machines::menu);

    engine.save();
  }

  void saveComponentWithoutStableId() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareReflection(clockTable);
    world.spawn(Unannounced{1});

    engine.save();
  }

  void restoreAfterFirstFrame() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareReflection(clockTable);
    engine.frame(0.0);

    engine.restore({});
  }

  void restoreOnUsedWorld() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareReflection(clockTable);
    world.spawn(Unannounced{1});

    engine.restore({});
  }

  void restoreTwice() {
    oly::ecs::World source;
    Engine sourceEngine(source);
    sourceEngine.declareReflection(clockTable);

    const std::vector<std::byte> bytes = sourceEngine.save();

    oly::ecs::World world;
    Engine engine(world);

    engine.declareReflection(clockTable);
    engine.restore(bytes);

    engine.restore(bytes);
  }

  struct Journal {
    std::vector<uint32_t> lines;
  };

  void writeJournal(const Journal&, std::vector<std::byte>&) {}

  std::expected<Journal, std::string> readJournal(std::span<const std::byte>) {
    return Journal{};
  }

  struct Diary {};

  void writeDiary(const Diary&, std::vector<std::byte>&) {}

  std::expected<Diary, std::string> readDiary(std::span<const std::byte>) {
    return Diary{};
  }

  void saveResourceAfterFirstFrame() {
    oly::ecs::World world;
    Engine engine(world);

    engine.frame(0.0);

    engine.saveResource<Journal>("app_death::Journal", writeJournal, readJournal);
  }

  void saveResourceAfterRestore() {
    oly::ecs::World source;
    Engine sourceEngine(source);
    sourceEngine.declareReflection(clockTable);

    const std::vector<std::byte> bytes = sourceEngine.save();

    oly::ecs::World world;
    Engine engine(world);

    engine.declareReflection(clockTable);
    engine.restore(bytes);

    engine.saveResource<Journal>("app_death::Journal", writeJournal, readJournal);
  }

  void saveResourceTypeTwice() {
    oly::ecs::World world;
    Engine engine(world);

    engine.saveResource<Journal>("app_death::Journal", writeJournal, readJournal);

    engine.saveResource<Journal>("app_death::Other", writeJournal, readJournal);
  }

  void saveResourceNameTwice() {
    oly::ecs::World world;
    Engine engine(world);

    engine.saveResource<Journal>("app_death::Journal", writeJournal, readJournal);

    engine.saveResource<Diary>("app_death::Journal", writeDiary, readDiary);
  }

  void saveResourceNamedAsSchemaType() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareReflection(clockTable);

    engine.saveResource<Journal>("app::Clock", writeJournal, readJournal);
  }

  void schemaTypeNamedAsSavedResource() {
    oly::ecs::World world;
    Engine engine(world);

    engine.saveResource<Journal>("app::Clock", writeJournal, readJournal);

    engine.declareReflection(clockTable);
  }

  void saveWithoutSavedResource() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareReflection(clockTable);
    engine.saveResource<Journal>("app_death::Journal", writeJournal, readJournal);

    engine.save();
  }

  void restoreWithoutSavedResource() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareReflection(clockTable);
    engine.saveResource<Journal>("app_death::Journal", writeJournal, readJournal);

    engine.restore({});
  }

  void installPluginAfterFirstFrame() {
    oly::ecs::World world;
    Engine engine(world);

    engine.frame(0.0);

    engine.installPlugin<ProbePlugin>();
  }

  struct ConfiguredPluginConfig {
    uint32_t slots = 4;
  };

  struct ConfiguredPlugin : oly::app::Plugin {
    using Config = ConfiguredPluginConfig;

    explicit ConfiguredPlugin(Config = {}) {}

    void install(Engine&) override {}
  };

  void configLeftOver() {
    oly::app::PluginConfigs configs;

    configs.set<ConfiguredPlugin>({});

    configs.checkAllTaken();
  }

  void pluginNotInstalled() {
    oly::ecs::World world;
    Engine engine(world);

    engine.installPlugin<ProbePlugin>();

    engine.plugin<MissingPlugin>();
  }

  struct Greeter {
    virtual ~Greeter() = default;
  };

  struct PlainGreeter : Greeter {};

  struct LoudGreeter : Greeter {};

  struct DeathWindow : oly::app::HostWindow {
    void* nativeHandle() const noexcept override {
      return nullptr;
    }

    oly::app::Extent pixelSize() const noexcept override {
      return {1, 1};
    }

    oly::app::Extent logicalSize() const noexcept override {
      return {1, 1};
    }

    void setLogicalSize(oly::app::Extent) override {}
  };

  struct DeathDevice : oly::app::GpuDevice {
    bool beginFrame() override {
      return true;
    }

    void present() override {}

    void setVsync(bool) override {}
    void setFrameReceiver(oly::app::FrameReceiver*) override {}

    bool vsync() const override {
      return true;
    }
  };

  void provideDeathDevice(Engine& engine, std::string_view provider) {
    engine.provideFrameService<oly::app::GpuDevice, DeathDevice>(provider, [](Engine&) { return std::make_unique<DeathDevice>(); });
  }

  void twoFrameProvidersWithoutChoice() {
    oly::ecs::World world;
    Engine engine(world);

    provideDeathDevice(engine, "first");
    provideDeathDevice(engine, "second");

    engine.frame(0.0);
  }

  void chooseAbsentFrameProvider() {
    oly::ecs::World world;
    Engine engine(world);

    provideDeathDevice(engine, "first");
    engine.chooseFrameService<oly::app::GpuDevice>("ghost");

    engine.frame(0.0);
  }

  void provideFrameServiceTwice() {
    oly::ecs::World world;
    Engine engine(world);

    provideDeathDevice(engine, "first");

    provideDeathDevice(engine, "first");
  }

  void provideFrameServiceAfterResolution() {
    oly::ecs::World world;
    Engine engine(world);

    provideDeathDevice(engine, "first");
    engine.frameService<oly::app::GpuDevice>();

    provideDeathDevice(engine, "second");
  }

  void restrictionFromFactoryConflict() {
    oly::ecs::World world;
    Engine engine(world);

    engine.declareMachine(machines::game);
    engine.addSystem<&writeHealth>(oly::app::Update{}, "healA").inStates({machines::menu});

    const auto healB = engine.addSystem<&writeHealth>(oly::app::Update{}, "healB").inStates({machines::playing}).id();

    engine.provideFrameService<oly::app::GpuDevice, DeathDevice>("device", [healB](Engine& owner) {
      owner.setSystemStates(healB, {machines::menu});

      return std::make_unique<DeathDevice>();
    });

    engine.frame(0.0);
  }

  void frameServiceCycle() {
    oly::ecs::World world;
    Engine engine(world);

    engine.provideFrameService<oly::app::GpuDevice, DeathDevice>("device", [](Engine& owner) {
      owner.frameService<oly::app::HostWindow>();

      return std::make_unique<DeathDevice>();
    });

    engine.provideFrameService<oly::app::HostWindow, DeathWindow>("window", [](Engine& owner) {
      owner.frameService<oly::app::GpuDevice>();

      return std::make_unique<DeathWindow>();
    });

    engine.frame(0.0);
  }

  void twoProvidersWithoutChoice() {
    oly::ecs::World world;
    Engine engine(world);

    engine.provideService<Greeter>("loud", std::make_unique<LoudGreeter>());
    engine.provideService<Greeter>("plain", std::make_unique<PlainGreeter>());

    engine.frame(0.0);
  }

  void chooseAbsentProvider() {
    oly::ecs::World world;
    Engine engine(world);

    engine.provideService<Greeter>("plain", std::make_unique<PlainGreeter>());
    engine.chooseService<Greeter>("ghost");

    engine.frame(0.0);
  }

  void provideServiceTwice() {
    oly::ecs::World world;
    Engine engine(world);

    engine.provideService<Greeter>("plain", std::make_unique<PlainGreeter>());

    engine.provideService<Greeter>("plain", std::make_unique<PlainGreeter>());
  }

  void provideServiceAfterResolution() {
    oly::ecs::World world;
    Engine engine(world);

    engine.provideService<Greeter>("plain", std::make_unique<PlainGreeter>());
    engine.service<Greeter>();

    engine.provideService<Greeter>("loud", std::make_unique<LoudGreeter>());
  }

  void chooseServiceAfterResolution() {
    oly::ecs::World world;
    Engine engine(world);

    engine.provideService<Greeter>("plain", std::make_unique<PlainGreeter>());
    engine.frame(0.0);

    engine.chooseService<Greeter>("plain");
  }

  std::expected<void, std::string> loadDeathText(oly::assets::LoadContext&, DeathText&) {
    return {};
  }

  void twoAssetSourcesWithoutChoice() {
    oly::ecs::World world;
    Engine engine(world);

    engine.provideService<oly::assets::AssetSource>("memory", std::make_unique<oly::assets::MemorySource>());
    engine.assets().registerLoader<DeathText>(".txt", loadDeathText);

    engine.assets().load<DeathText>("a.txt");
  }

  void provideAssetSourceAfterLoad() {
    oly::ecs::World world;
    Engine engine(world);

    engine.provideService<oly::assets::AssetSource>("memory", std::make_unique<oly::assets::MemorySource>());
    engine.chooseService<oly::assets::AssetSource>("memory");
    engine.assets().registerLoader<DeathText>(".txt", loadDeathText);
    engine.assets().load<DeathText>("a.txt");

    engine.provideService<oly::assets::AssetSource>("other", std::make_unique<oly::assets::MemorySource>());
  }

  void loadWithServer(Res<oly::assets::AssetServer>) {}

  void assetServerUnordered() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&loadWithServer>(Update{}, "loadA");
    engine.addSystem<&loadWithServer>(Update{}, "loadB");

    engine.frame(0.0);
  }

  struct DeathCounter {
    int value = 0;
  };

  void bumpCounter(oly::app::FrameRes<DeathCounter> counter) {
    ++counter->value;
  }

  void readSurface(oly::app::FrameRes<const DeathCounter> counter) {
    [[maybe_unused]] const int value = counter->value;
  }

  void frameResourceConflict() {
    oly::ecs::World world;
    Engine engine(world);

    engine.insertFrameResource(DeathCounter{});
    engine.addSystem<&bumpCounter>(oly::app::Render{}, "bumpA");
    engine.addSystem<&bumpCounter>(oly::app::Render{}, "bumpB");

    engine.frame(0.0);
  }

  void frameResourceInFixedStep() {
    oly::ecs::World world;
    Engine engine(world);

    engine.insertFrameResource(DeathCounter{});
    engine.addSystem<&readSurface>(Update{}, "readSurface");

    engine.frame(0.0);
  }

  struct DeathSnapshot {
    int value = 0;
  };

  void fillSnapshot(oly::app::ExtractInto<DeathSnapshot> snapshot) {
    ++snapshot->value;
  }

  void snapshotAddedTwice() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSnapshot<DeathSnapshot>();
    engine.addSnapshot<DeathSnapshot>();
  }

  void snapshotNotAdded() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&fillSnapshot>(oly::app::Extract{}, "fill");

    engine.frame(0.0);
  }

  void extractWhilePaused() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&idle>(oly::app::Extract{}, "extractIdle").whilePaused();
  }

  void drawFromWorld(oly::app::Query<const DeathCounter> counters) {
    counters.each([](const DeathCounter&) {});
  }

  void drawFromResource(oly::app::Res<const oly::input::ActionMap> actions) {
    [[maybe_unused]] const oly::input::ActionMap* map = &*actions;
  }

  void drawWithCommands(oly::app::Commands commands) {
    commands.spawn(DeathCounter{});
  }

  void drawIntoBack(oly::app::ExtractInto<DeathSnapshot> snapshot) {
    ++snapshot->value;
  }

  struct LatePhase {};

  void queryInRender() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&drawFromWorld>(oly::app::Render{}, "draw");

    engine.frame(0.0);
  }

  void resourceInRender() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&drawFromResource>(oly::app::Render{}, "draw");

    engine.frame(0.0);
  }

  void commandsInRender() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSystem<&drawWithCommands>(oly::app::Render{}, "draw");

    engine.frame(0.0);
  }

  void backSnapshotInRender() {
    oly::ecs::World world;
    Engine engine(world);

    engine.addSnapshot<DeathSnapshot>();
    engine.addSystem<&drawIntoBack>(oly::app::Render{}, "draw");

    engine.frame(0.0);
  }

  void frameParameterInPluginFixedPhase() {
    oly::ecs::World world;
    Engine engine(world);

    engine.insertFrameResource(DeathCounter{});
    engine.addSystem<&bumpCounter>(LatePhase{}, "bumpLate");
    engine.addPhase<LatePhase>(oly::app::FixedStep{});

    engine.frame(0.0);
  }

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };

}

int main(int argumentCount, char** arguments) {
  static const std::vector<Case> cases = {
    {"add_system_during_frame", addSystemDuringFrame, {"addSystem", "during frame"}},
    {"set_timing_enabled_during_frame", setTimingEnabledDuringFrame, {"setTimingEnabled", "during frame"}},
    {"while_paused_frame_system", whilePausedFrameSystem, {"setWhilePaused", "cannot be whilePaused"}},
    {"while_paused_before_frame_phase", whilePausedBeforeFramePhase, {"frame: system \"overlay\"", "DeathOverlay", "of the frame cannot be whilePaused"}},
    {"while_paused_rebuild_system", whilePausedRebuildSystem, {"setWhilePaused", "rebuild system \"rebuilding\"", "cannot be whilePaused"}},
    {"system_cycle", systemCycle, {"frame: cycle of system constraints", "a", "b"}},
    {"phase_cycle", phaseCycle, {"frame: cycle of phase constraints"}},
    {"unordered_phases", unorderedPhases, {"frame: ", "have no order between them"}},
    {"duplicate_system_name", duplicateSystemName, {"already registered", "twice"}},
    {"add_system_after_first_frame", addSystemAfterFirstFrame, {"addSystem", "registered after the first frame"}},
    {"write_write_conflict", writeWriteConflict, {"frame: systems", "have no order", "component", "writes"}},
    {"while_paused_conflict", whilePausedConflict, {"frame: systems", "have no order", "component"}},
    {"restriction_change_conflict", restrictionChangeConflict, {"frame: systems", "healA", "healB", "have no order", "a state restriction changed"}},
    {"restriction_from_factory_conflict", restrictionFromFactoryConflict, {"frame: systems", "healA", "healB", "have no order"}},
    {"every_conflict_is_listed", manyConflicts, {"frame: systems", "healSystemWithALongName6", "healSystemWithALongName7"}},
    {"read_write_conflict", readWriteConflict, {"frame: systems", "have no order", "component", "reads"}},
    {"resource_conflict", resourceConflict, {"frame: systems", "have no order", "resource"}},
    {"missing_constraint_target", missingConstraintTarget, {"which is not registered"}},
    {"contradicting_cross_phase_constraint", contradictingCrossPhaseConstraint, {"runs before"}},
    {"context_missing_resource", contextMissingResource, {"resource type=", "not inserted"}},
    {"missing_resource", missingResource, {"frame: system \"needy\" needs resource"}},
    {"undeclared_event", undeclaredEvent, {"frame: system \"announcer\" emits event"}},
    {"frame_time_backwards", frameTimeBackwards, {"frame", "time"}},
    {"emit_undeclared_event", emitUndeclaredEvent, {"emit", "not declared"}},
    {"block_emit_undeclared", blockEmitUndeclared, {"emit", "Ping", "not declared"}},
    {"nested_parallel_query", nestedParallelQuery, {"eachParallel", "nested", "parallel loop"}},
    {"parallel_lookup_get_written", readInsideWritingLoop<&getsWritten>, {"get e=", "BlockCell", "the running parallel loop writes"}},
    {"parallel_lookup_try_get_written", readInsideWritingLoop<&triesToGetWritten>, {"tryGet e=", "BlockCell", "the running parallel loop writes"}},
    {"parallel_lookup_changed_written", readInsideWritingLoop<&asksChangedOfWritten>, {"changed e=", "BlockCell", "the running parallel loop writes"}},
    {"parallel_block_lookup_get_written", readInsideWritingLoop<&getsWrittenByBlockLoop>, {"get e=", "BlockCell", "the running parallel loop writes"}},
    {"parallel_query_each_written", readInsideWritingLoop<&iteratesWritten>, {"each: ", "BlockCell", "the running parallel loop writes"}},
    {"parallel_query_each_block_written", readInsideWritingLoop<&iteratesBlocksOfWritten>, {"eachBlock: ", "BlockCell", "the running parallel loop writes"}},
    {"parallel_query_single_written", readInsideWritingLoop<&takesSingleWritten>, {"single: ", "BlockCell", "the running parallel loop writes"}},
    {"parallel_query_try_single_written", readInsideWritingLoop<&triesToTakeSingleWritten>, {"trySingle: ", "BlockCell", "the running parallel loop writes"}},
    {"parallel_query_changed_written", readInsideWritingLoop<&filtersByChangedWritten>, {"each: ", "BlockCell", "the running parallel loop writes"}},
    {"lookup_changed_dead_entity", lookupChangedDeadEntity, {"changeTickOf", "e=", "Vitality"}},
    {"on_undeclared_event", onUndeclaredEvent, {"on", "not declared"}},
    {"declare_event_twice", declareEventTwice, {"declareEvent", "already declared"}},
    {"on_during_frame", onDuringFrame, {"on", "during frame"}},
    {"declare_event_during_frame", declareEventDuringFrame, {"declareEvent", "during frame"}},
    {"declare_action_during_frame", declareActionDuringFrame, {"declare", "during frame"}},
    {"action_of_another_engine", actionOfAnotherEngine, {"button", "death::first_only", "is not declared in this Engine"}},
    {"event_round_limit", eventRoundLimit, {"dispatchEvents", "rounds", "Echo"}},
    {"events_wrong_type", eventsWrongType, {"events", "type"}},
    {"schedule_negative_delay", scheduleNegativeDelay, {"schedule", "delay"}},
    {"schedule_not_finite_delay", scheduleNotFiniteDelay, {"schedule", "delay"}},
    {"every_zero_interval", everyZeroInterval, {"every", "interval"}},
    {"schedule_null_function", scheduleNullFunction, {"schedule", "null function"}},
    {"task_payload_wrong_type", taskPayloadWrongType, {"payload", "Other"}},
    {"cancel_slot_out_of_range", cancelSlotOutOfRange, {"cancel", "out of range"}},
    {"declare_machine_during_frame", declareMachineDuringFrame, {"declareMachine", "during frame"}},
    {"declare_machine_twice", declareMachineTwice, {"declareMachine", "already declared"}},
    {"request_state_out_of_range", requestStateOutOfRange, {"requestState", "out of range"}},
    {"state_request_conflict", stateRequestConflict, {"frame: systems", "have no order", "resource", "StateRequest"}},
    {"machine_unresolved", machineUnresolved, {"requestState", "machine id 0 is unresolved"}},
    {"machine_undeclared", machineUndeclared, {"requestState", "machines::waves", "is not declared in this Engine"}},
    {"request_other_machine", requestOtherMachine, {"request", "machines::assault", "machines::waves", "machines::game"}},
    {"machine_second_parent", machineSecondParent, {"frame", "machines::waves", "is bound under two parents", "machines::game", "machines::boss"}},
    {"machine_cycle", machineCycle, {"frame", "machines bound in a cycle", "machines::game", "machines::waves"}},
    {"on_enter_during_frame", onEnterDuringFrame, {"onEnter", "during frame"}},
    {"system_states_during_frame", systemStatesDuringFrame, {"setSystemStates", "during frame"}},
    {"system_state_mask_undeclared", systemStateMaskUndeclared, {"setSystemStates", "does not declare"}},
    {"system_states_unknown_system", systemStatesUnknownSystem, {"setSystemStates", "out of range"}},
    {"handler_states_unknown_handler", handlerStatesUnknownHandler, {"setHandlerStates", "out of range"}},
    {"scope_dead_entity", scopeDeadEntity, {"add", "e=0:0", "machines::Game"}},
    {"scope_inactive_machine", scopeInactiveMachine, {"scopeTo", "machines::waves", "is not active"}},
    {"scope_undeclared_machine", scopeUndeclaredMachine, {"scopeTo", "machines::waves", "is not declared in this Engine"}},
    {"install_plugin_twice", installPluginTwice, {"installPlugin", "ProbePlugin", "already installed"}},
    {"install_plugin_after_first_frame", installPluginAfterFirstFrame, {"installPlugin", "ProbePlugin", "frame"}},
    {"declare_reflection_twice", declareReflectionTwice, {"declareReflection", "already declared"}},
    {"declare_reflection_after_first_frame", declareReflectionAfterFirstFrame, {"declareReflection", "after the first frame call"}},
    {"config_left_over", configLeftOver, {"setUpGame", "config set for plugin", "ConfiguredPlugin"}},
    {"plugin_not_installed", pluginNotInstalled, {"plugin", "MissingPlugin", "not installed"}},
    {"save_inside_system", saveInsideSystem, {"save", "inside a frame"}},
    {"save_without_reflection", saveWithoutReflection, {"save", "no reflection table"}},
    {"save_with_pending_task", saveWithPendingTask, {"save", "1 scheduled tasks pending"}},
    {"save_with_pending_state_request", saveWithPendingStateRequest, {"save", "machines::game", "state request pending"}},
    {"save_component_without_stable_id", saveComponentWithoutStableId, {"save", "Unannounced", "no stable id"}},
    {"restore_after_first_frame", restoreAfterFirstFrame, {"restore", "after the first frame call"}},
    {"restore_on_used_world", restoreOnUsedWorld, {"restore", "already held an entity"}},
    {"restore_twice", restoreTwice, {"restore", "already restored"}},
    {"save_resource_after_first_frame", saveResourceAfterFirstFrame, {"saveResource: ", "app_death::Journal", "after the first frame call"}},
    {"save_resource_after_restore", saveResourceAfterRestore, {"saveResource: ", "app_death::Journal", "after restore"}},
    {"save_resource_type_twice", saveResourceTypeTwice, {"saveResource: ", "app_death::Other", "Journal is already saved as \"app_death::Journal\""}},
    {"save_resource_name_twice", saveResourceNameTwice, {"saveResource: ", "app_death::Journal", "name is already registered"}},
    {"save_resource_named_as_schema_type", saveResourceNamedAsSchemaType, {"saveResource: ", "app::Clock", "names a schema type"}},
    {"schema_type_named_as_saved_resource", schemaTypeNamedAsSavedResource, {"saveResource: ", "app::Clock", "names a schema type"}},
    {"save_without_saved_resource", saveWithoutSavedResource, {"save: ", "app_death::Journal", "not in the World"}},
    {"restore_without_saved_resource", restoreWithoutSavedResource, {"restore: ", "app_death::Journal", "not in the World"}},
    {"two_providers_without_choice", twoProvidersWithoutChoice, {"service", "Greeter", "loud", "plain"}},
    {"two_frame_providers_without_choice", twoFrameProvidersWithoutChoice, {"frameService", "GpuDevice", "first", "second", "chose none"}},
    {"choose_absent_frame_provider", chooseAbsentFrameProvider, {"frameService", "GpuDevice", "ghost", "no provider"}},
    {"provide_frame_service_twice", provideFrameServiceTwice, {"provideFrameService", "GpuDevice", "already provided"}},
    {"provide_frame_service_after_resolution", provideFrameServiceAfterResolution, {"provideFrameService", "after the role was resolved"}},
    {"frame_service_cycle", frameServiceCycle, {"frameService", "cycle", "GpuDevice", "HostWindow"}},
    {"choose_absent_provider", chooseAbsentProvider, {"service", "Greeter", "ghost", "no provider"}},
    {"provide_service_twice", provideServiceTwice, {"provideService", "Greeter", "plain", "already provided"}},
    {"provide_service_after_resolution", provideServiceAfterResolution, {"provideService", "Greeter", "loud", "resolved"}},
    {"choose_service_after_resolution", chooseServiceAfterResolution, {"chooseService", "Greeter", "plain", "resolved"}},
    {"two_asset_sources_without_choice", twoAssetSourcesWithoutChoice, {"service", "AssetSource", "file", "memory", "chose none"}},
    {"provide_asset_source_after_load", provideAssetSourceAfterLoad, {"provideService", "AssetSource", "other", "resolved"}},
    {"asset_server_unordered", assetServerUnordered, {"loadA", "loadB", "have no order", "resource", "AssetServer"}},
    {"snapshot_added_twice", snapshotAddedTwice, {"addSnapshot", "DeathSnapshot", "already added"}},
    {"snapshot_not_added", snapshotNotAdded, {"system \"fill\"", "needs snapshot", "DeathSnapshot"}},
    {"extract_while_paused", extractWhilePaused, {"extraction system \"extractIdle\"", "cannot be whilePaused"}},
    {"frame_resource_conflict", frameResourceConflict, {"bumpA", "bumpB", "have no order", "FrameResourceKey"}},
    {"query_in_render", queryInRender, {"system \"draw\"", "Query", "reaches the World"}},
    {"resource_in_render", resourceInRender, {"system \"draw\"", "ActionMap", "reaches the World"}},
    {"commands_in_render", commandsInRender, {"system \"draw\"", "Commands", "reaches the World"}},
    {"back_snapshot_in_render", backSnapshotInRender, {"system \"draw\"", "ExtractInto", "only an extraction phase may write"}},
    {"frame_parameter_in_plugin_fixed_phase", frameParameterInPluginFixedPhase, {"LatePhase", "FrameRes"}},
    {"frame_resource_in_fixed_step", frameResourceInFixedStep, {"system \"readSurface\"", "FrameRes", "fixed step"}},
  };

  if (argumentCount != 2) {
    std::fprintf(stderr, "usage: app_contract_death <case>\n");
    return 64;
  }

  for (const Case& testCase : cases) {
    if (std::strcmp(testCase.name, arguments[1]) != 0) {
      continue;
    }

    g_required = &testCase.required;
    oly::core::setAssertHandler(&handler);

    testCase.run();

    std::fprintf(stderr, "assert did not fire\n");

    return 1;
  }

  std::fprintf(stderr, "unknown case: %s\n", arguments[1]);
  return 64;
}
