// Death cases: each contract violation must fire OLY_ASSERT, so this only exists with asserts enabled.
// Usage: contract_death <case>. Exits with 0 only if the assert fires with all the required substrings.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "components.hpp"
#include "oly/core/assert.hpp"
#include "oly/core/identity.hpp"
#include "oly/ecs/component.hpp"
#include "oly/ecs/query_by_id.hpp"
#include "oly/ecs/resource.hpp"
#include "oly/ecs/world.hpp"

namespace identity_death {

  struct FirstBody {
    float mass;
  };

  struct SecondBody {
    float mass;
  };

  struct FirstPurse {
    int coins;
  };

  struct SecondPurse {
    int coins;
  };

}

namespace oly::core {

  template <>
  struct Identity<identity_death::FirstBody> {
    static constexpr std::string_view qualifiedName = "test::Body";
  };

  template <>
  struct Identity<identity_death::SecondBody> {
    static constexpr std::string_view qualifiedName = "test::Body";
  };

  template <>
  struct Identity<identity_death::FirstPurse> {
    static constexpr std::string_view qualifiedName = "test::Purse";
  };

  template <>
  struct Identity<identity_death::SecondPurse> {
    static constexpr std::string_view qualifiedName = "test::Purse";
  };

}

namespace snapshot_death {

  struct Wallet {
    uint64_t coins;
  };

  struct HeavyBox {
    std::vector<int> values;
  };

}

template <>
struct oly::core::Identity<snapshot_death::Wallet> {
  static constexpr std::string_view qualifiedName = "death::Wallet";
};

template <>
struct oly::core::Identity<snapshot_death::HeavyBox> {
  static constexpr std::string_view qualifiedName = "death::HeavyBox";
};

namespace {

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

  void addDuringEach() {
    oly::ecs::World world;
    const auto entity = world.spawn(A{1});

    world.query<A>().each([&](A&) { world.add(entity, B{}); });
  }

  void getDeadEntity() {
    struct Position {
      float x;
    };

    oly::ecs::World world;
    const auto entity = world.spawn(Position{1.f});

    world.destroy(entity);

    (void)world.get<Position>(entity);
  }

  void flushDuringEach() {
    oly::ecs::World world;

    world.spawn(A{1});

    auto commandBuffer = world.commands();

    world.query<A>().each([&](A&) { world.flush(commandBuffer); });
  }

  void collectInObserver(oly::ecs::ObserverContext& context) {
    context.world().collectArchetypes(1);
  }

  void collectDuringEach() {
    oly::ecs::World world;

    world.spawn(A{1});

    world.query<A>().each([&](A&) { world.collectArchetypes(1); });
  }

  // The observer holds an iteration guard, so this trips the iteration clause; the flush clause alone is not reachable from outside.
  void collectDuringFlush() {
    oly::ecs::World world;

    world.onAdd<A>(&collectInObserver);

    auto commandBuffer = world.commands();

    commandBuffer.add(commandBuffer.spawn(), A{1});

    world.flush(commandBuffer);
  }

  void commandAfterDestroy() {
    oly::ecs::World world;
    const auto entity = world.spawn(A{1});
    auto commandBuffer = world.commands();

    commandBuffer.destroy(entity);
    commandBuffer.add(entity, A{});

    world.flush(commandBuffer);
  }

  void removeAfterDestroy() {
    oly::ecs::World world;
    const auto entity = world.spawn(A{1});
    auto commandBuffer = world.commands();

    commandBuffer.destroy(entity);
    commandBuffer.remove<A>(entity);

    world.flush(commandBuffer);
  }

  void destroyDuringEachBlock() {
    oly::ecs::World world;
    const auto entity = world.spawn(A{1});

    world.query<A>().eachBlock([&](std::span<A>) { world.destroy(entity); });
  }

  void queryByIdTagInRead() {
    oly::ecs::World world;

    world.queryById({.read = {oly::ecs::componentId<Tag>()}});
  }

  void queryByIdRepeatedComponent() {
    oly::ecs::World world;

    world.queryById({.read = {oly::ecs::componentId<A>()}, .write = {oly::ecs::componentId<A>()}});
  }

  void queryByIdUnknownComponent() {
    oly::ecs::World world;

    world.queryById({.read = {oly::ecs::registeredTypeCount() + 5}});
  }

  void queryByIdIterationOutOfOrder() {
    oly::ecs::World world;
    auto& query = world.queryById({.read = {oly::ecs::componentId<A>()}});
    std::optional<oly::ecs::QueryIteration> first(query.iterate());
    const std::optional<oly::ecs::QueryIteration> second(query.iterate());

    first.reset();
  }

  void addDuringQueryByIdIteration() {
    oly::ecs::World world;
    const auto entity = world.spawn(A{1});
    const auto iteration = world.queryById({.read = {oly::ecs::componentId<A>()}}).iterate();

    world.add(entity, B{});
  }

  void getByIdMissing() {
    oly::ecs::World world;
    const auto entity = world.spawn(A{1});

    world.getById(entity, oly::ecs::componentId<B>());
  }

  void spawnDuringEach() {
    oly::ecs::World world;

    world.spawn(A{1});

    world.query<A>().each([&](A&) { world.spawn(); });
  }

  struct Velocity {
    float x;
  };

  void ignoreChange(oly::ecs::ObserverContext&) {}

  void addVelocityToEntity(oly::ecs::ObserverContext& context) {
    context.world().add(context.entity(), Velocity{1.f});
  }

  void observeBInObserver(oly::ecs::ObserverContext& context) {
    context.world().onAdd<B>(&ignoreChange);
  }

  void structuralChangeInObserver() {
    oly::ecs::World world;

    world.onAdd<A>(&addVelocityToEntity);

    world.spawn(A{1});
  }

  void observeDuringEach() {
    oly::ecs::World world;

    world.spawn(A{1});

    world.query<A>().each([&](A&) { world.onAdd<A>(&ignoreChange); });
  }

  void observeInObserver() {
    oly::ecs::World world;

    world.onAdd<A>(&observeBInObserver);

    world.spawn(A{1});
  }

  void removeUnknownObserver() {
    oly::ecs::World world;

    world.removeObserver(12345);
  }

  void removeSelfInObserver(oly::ecs::ObserverContext& context) {
    context.world().removeObserver(*static_cast<oly::ecs::ObserverId*>(context.userData()));
  }

  void removeObserverInObserver() {
    oly::ecs::World world;
    oly::ecs::ObserverId observer = 0;

    observer = world.onAdd<A>(&removeSelfInObserver, &observer);

    world.spawn(A{1});
  }

  void observeBByIdInObserver(oly::ecs::ObserverContext& context) {
    context.world().observeById(oly::ecs::ObserverKind::OnAdd, oly::ecs::componentId<B>(), &ignoreChange);
  }

  void observeByIdInObserver() {
    oly::ecs::World world;

    world.onAdd<A>(&observeBByIdInObserver);

    world.spawn(A{1});
  }

  void observeByIdUnknownComponent() {
    oly::ecs::World world;

    world.observeById(oly::ecs::ObserverKind::OnAdd, oly::ecs::registeredTypeCount() + 5, &ignoreChange);
  }

  struct Mark {
    uint32_t value = 0;
  };

  struct Derived {
    float value = 0.f;
  };

  void implyAfterArchetype() {
    oly::ecs::World world;

    world.spawn(Mark{1});

    world.imply<Mark, Derived>();
  }

  void removeImpliedComponent() {
    oly::ecs::World world;

    world.imply<Mark, Derived>();

    const auto entity = world.spawn(Mark{1});

    world.remove<Derived>(entity);
  }

  struct Score {
    int value;
  };

  void restoreOnUsedWorld() {
    const oly::ecs::World source;
    oly::ecs::World target;

    target.spawn(A{1});

    target.restore(source.image());
  }

  void restoreNonTrivialComponent() {
    oly::ecs::World source;
    oly::ecs::World target;

    source.spawn(LifeCounter{1});

    target.restore(source.image());
  }

  void restoreDuplicateSignature() {
    oly::ecs::World target;
    const oly::ecs::ComponentId component = oly::ecs::componentId<A>();
    oly::ecs::WorldImage image;
    image.archetypeSlots = 3;
    image.archetypes.push_back({});
    image.archetypes.push_back({1, 0, {component}, {}, {{component, nullptr}}});
    image.archetypes.push_back({2, 0, {component}, {}, {{component, nullptr}}});

    target.restore(image);
  }

  void restoreFirstArchetypeNotEmpty() {
    oly::ecs::World target;
    const oly::ecs::ComponentId component = oly::ecs::componentId<A>();
    oly::ecs::WorldImage image;
    image.archetypeSlots = 1;
    image.archetypes.push_back({0, 0, {component}, {}, {{component, nullptr}}});

    target.restore(image);
  }

  void restoreDuplicateArchetypeId() {
    oly::ecs::World target;
    const oly::ecs::ComponentId first = oly::ecs::componentId<A>(), second = oly::ecs::componentId<B>();
    oly::ecs::WorldImage image;
    image.archetypeSlots = 3;
    image.archetypes.push_back({});
    image.archetypes.push_back({1, 0, {first}, {}, {{first, nullptr}}});
    image.archetypes.push_back({1, 0, {second}, {}, {{second, nullptr}}});

    target.restore(image);
  }

  void restoreEmptySinceAboveCollections() {
    oly::ecs::World target;
    const oly::ecs::ComponentId component = oly::ecs::componentId<A>();
    oly::ecs::WorldImage image;
    image.archetypeSlots = 2;
    image.collections = 3;
    image.archetypes.push_back({});
    image.archetypes.push_back({1, 4, {component}, {}, {{component, nullptr}}});

    target.restore(image);
  }

  void restoreArchetypeIdOutOfRange() {
    oly::ecs::World target;
    const oly::ecs::ComponentId component = oly::ecs::componentId<A>();
    oly::ecs::WorldImage image;
    image.archetypeSlots = 2;
    image.archetypes.push_back({});
    image.archetypes.push_back({2, 0, {component}, {}, {{component, nullptr}}});

    target.restore(image);
  }

  void restoreFirstArchetypeNotIdZero() {
    oly::ecs::World target;
    oly::ecs::WorldImage image;
    image.archetypeSlots = 6;
    image.archetypes.push_back({5, 0, {}, {}, {}});

    target.restore(image);
  }

  void restoreResourceWrongSize() {
    oly::ecs::World world;
    const uint32_t tooSmall = 4;

    world.restoreResource(oly::ecs::resourceId<snapshot_death::Wallet>(), std::as_bytes(std::span(&tooSmall, 1)));
  }

  void restoreResourceNonTrivial() {
    oly::ecs::World world;
    const std::byte bytes[sizeof(snapshot_death::HeavyBox)] = {};

    world.restoreResource(oly::ecs::resourceId<snapshot_death::HeavyBox>(), bytes);
  }

  void imageWithReservedEntity() {
    oly::ecs::World world;
    oly::ecs::CommandBuffer commands = world.commands();

    commands.spawn();

    world.image();
  }

  void insertResourceTwice() {
    oly::ecs::World world;

    world.insertResource(Score{1});
    world.insertResource(Score{2});
  }

  void resourceNotInserted() {
    oly::ecs::World world;

    world.resource<Score>();
  }

  void stableIdCollision() {
    oly::ecs::componentId<identity_death::FirstBody>();

    oly::ecs::componentId<identity_death::SecondBody>();
  }

  void resourceStableIdCollision() {
    oly::ecs::resourceId<identity_death::FirstPurse>();

    oly::ecs::resourceId<identity_death::SecondPurse>();
  }

  void singleEmpty() {
    oly::ecs::World world;

    world.query<A>().single();
  }

  void singleMany() {
    oly::ecs::World world;

    world.spawn(A{1});
    world.spawn(A{2});

    world.query<A>().single();
  }

  void trySingleMany() {
    oly::ecs::World world;

    world.spawn(A{1});
    world.spawn(A{2});

    world.query<A>().trySingle();
  }

  void appendOtherWorld() {
    oly::ecs::World first;
    oly::ecs::World second;
    auto target = first.commands();
    auto source = second.commands();

    target.append(source);
  }

  void eachInWithoutGuard() {
    oly::ecs::World world;

    world.spawn(A{1});

    auto& query = world.query<A>();
    std::vector<oly::ecs::RowBlock> blocks;

    query.collectBlocks(4, blocks);

    query.eachIn(blocks[0], [](A&) {});
  }

  void eachInStaleBlock() {
    oly::ecs::World world;
    const auto first = world.spawn(A{1});

    world.spawn(A{2});

    auto& query = world.query<A>();
    std::vector<oly::ecs::RowBlock> blocks;

    query.collectBlocks(4, blocks);

    world.destroy(first);

    const auto guard = query.iterationGuard();

    query.eachIn(blocks[0], [](A&) {});
  }

  void changeTickOfDeadEntity() {
    struct Stamp {
      float value;
    };

    oly::ecs::World world;
    const auto entity = world.spawn(Stamp{1.f});

    world.destroy(entity);

    (void)world.changeTickOf<Stamp>(entity);
  }

  void changeTickOfMissingComponent() {
    struct Stamp {
      float value;
    };

    oly::ecs::World world;
    const auto entity = world.spawn(A{1});

    (void)world.changeTickOf<Stamp>(entity);
  }

  void getWithFutureTick() {
    struct Stamp {
      float value;
    };

    oly::ecs::World world;
    const auto entity = world.spawn(Stamp{1.f});

    (void)world.get<Stamp>(entity, world.changeTick() + 1);
  }

  void eachBlockWithChanged() {
    oly::ecs::World world;

    world.spawn(A{1});

    world.query<A>(oly::ecs::Changed<A>{}).eachBlock([](std::span<A>) {});
  }

  void singleWithChanged() {
    oly::ecs::World world;

    world.spawn(A{1});

    (void)world.query<A>(oly::ecs::Changed<A>{}).single();
  }

  void trySingleWithChanged() {
    oly::ecs::World world;

    world.spawn(A{1});

    (void)world.query<A>(oly::ecs::Changed<A>{}).trySingle();
  }

  void eachWithFutureTick() {
    oly::ecs::World world;

    world.spawn(A{1});

    world.query<A>().each(oly::ecs::ChangeTicks{world.changeTick() + 1, 0}, [](A&) {});
  }

  void eachBlockInWithChanged() {
    oly::ecs::World world;

    world.spawn(A{1});

    auto& query = world.query<A>(oly::ecs::Changed<A>{});
    std::vector<oly::ecs::RowBlock> blocks;

    query.collectBlocks(4, oly::ecs::ChangeTicks{world.changeTick(), 0}, blocks);

    const auto guard = query.iterationGuard();

    query.eachBlockIn(blocks[0], [](std::span<A>) {});
  }

  void eachInAfterTickAdvance() {
    oly::ecs::World world;

    world.spawn(A{1});

    auto& query = world.query<A>();
    std::vector<oly::ecs::RowBlock> blocks;

    query.collectBlocks(4, blocks);

    world.advanceChangeTick(1);

    const auto guard = query.iterationGuard();

    query.eachIn(blocks[0], [](A&) {});
  }

  void eachBlockInAfterTickAdvance() {
    oly::ecs::World world;

    world.spawn(A{1});

    auto& query = world.query<A>();
    std::vector<oly::ecs::RowBlock> blocks;

    query.collectBlocks(4, blocks);

    world.advanceChangeTick(1);

    const auto guard = query.iterationGuard();

    query.eachBlockIn(blocks[0], [](std::span<A>) {});
  }

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };

}

int main(int argumentCount, char** arguments) {
  static const std::vector<Case> cases = {
    {"add_during_each", addDuringEach, {"add", "e="}},
    {"each_in_without_guard", eachInWithoutGuard, {"eachIn", "iterationGuard"}},
    {"each_in_stale_block", eachInStaleBlock, {"eachIn", "block"}},
    {"append_other_world", appendOtherWorld, {"append", "different Worlds"}},
    {"get_dead_entity", getDeadEntity, {"get", "e=", "Position"}},
    {"flush_during_each", flushDuringEach, {"flush"}},
    {"collect_during_each", collectDuringEach, {"collectArchetypes", "iteration"}},
    {"collect_in_observer_during_flush", collectDuringFlush, {"collectArchetypes", "iteration"}},
    {"command_after_destroy", commandAfterDestroy, {"after destroy"}},
    {"remove_after_destroy", removeAfterDestroy, {"command after destroy", "e="}},
    {"destroy_during_each_block", destroyDuringEachBlock, {"destroy"}},
    {"each_block_with_changed", eachBlockWithChanged, {"eachBlock", "Changed"}},
    {"single_with_changed", singleWithChanged, {"single", "Changed"}},
    {"try_single_with_changed", trySingleWithChanged, {"trySingle", "Changed"}},
    {"each_with_future_tick", eachWithFutureTick, {"each", "ticks.current", "change tick"}},
    {"each_block_in_with_changed", eachBlockInWithChanged, {"eachBlockIn", "Changed"}},
    {"each_in_after_tick_advance", eachInAfterTickAdvance, {"eachIn", "ticks.current", "largest tick"}},
    {"each_block_in_after_tick_advance", eachBlockInAfterTickAdvance, {"eachBlockIn", "ticks.current", "largest tick"}},
    {"change_tick_of_dead_entity", changeTickOfDeadEntity, {"changeTickOf", "e=", "Stamp"}},
    {"change_tick_of_missing_component", changeTickOfMissingComponent, {"changeTickOf", "e=", "Stamp"}},
    {"get_with_future_tick", getWithFutureTick, {"get", "e=", "Stamp", "tick"}},
    {"query_by_id_tag_in_read", queryByIdTagInRead, {"queryById", "tag"}},
    {"query_by_id_repeated_component", queryByIdRepeatedComponent, {"queryById", "repeated"}},
    {"query_by_id_unknown_component", queryByIdUnknownComponent, {"queryById", "unknown"}},
    {"query_by_id_iteration_out_of_order", queryByIdIterationOutOfOrder, {"iterate", "out of order"}},
    {"add_during_query_by_id_iteration", addDuringQueryByIdIteration, {"add"}},
    {"get_by_id_missing", getByIdMissing, {"getById", "e="}},
    {"spawn_during_each", spawnDuringEach, {"spawn", "iteration"}},
    {"single_empty", singleEmpty, {"single:", "0 rows"}},
    {"single_many", singleMany, {"single:", "2 rows"}},
    {"try_single_many", trySingleMany, {"trySingle:", "2 rows"}},
    {"structural_change_in_observer", structuralChangeInObserver, {"add e=", "Velocity"}},
    {"observe_during_each", observeDuringEach, {"onAdd", "iteration"}},
    {"observe_in_observer", observeInObserver, {"onAdd", "iteration"}},
    {"remove_unknown_observer", removeUnknownObserver, {"removeObserver", "12345"}},
    {"remove_observer_in_observer", removeObserverInObserver, {"removeObserver", "iteration"}},
    {"observe_by_id_in_observer", observeByIdInObserver, {"observeById", "iteration"}},
    {"observe_by_id_unknown_component", observeByIdUnknownComponent, {"observeById", "unknown"}},
    {"imply_after_archetype", implyAfterArchetype, {"imply", "Mark"}},
    {"remove_implied_component", removeImpliedComponent, {"remove e=", "Derived", "implied by"}},
    {"restore_on_used_world", restoreOnUsedWorld, {"restore", "held an entity"}},
    {"restore_non_trivial_component", restoreNonTrivialComponent, {"restore", "LifeCounter", "trivially copyable"}},
    {"restore_resource_wrong_size", restoreResourceWrongSize, {"restoreResource", "death::Wallet", "bytes"}},
    {"restore_resource_non_trivial", restoreResourceNonTrivial, {"restoreResource", "death::HeavyBox", "trivially copyable"}},
    {"restore_duplicate_signature", restoreDuplicateSignature, {"restore", "same signature"}},
    {"restore_first_archetype_not_empty", restoreFirstArchetypeNotEmpty, {"restore", "first archetype"}},
    {"restore_duplicate_archetype_id", restoreDuplicateArchetypeId, {"restore", "ascending"}},
    {"restore_empty_since_above_collections", restoreEmptySinceAboveCollections, {"restore", "emptySince"}},
    {"restore_archetype_id_out_of_range", restoreArchetypeIdOutOfRange, {"restore", "archetypeSlots"}},
    {"restore_first_archetype_not_id_zero", restoreFirstArchetypeNotIdZero, {"restore", "id 0"}},
    {"image_with_reserved_entity", imageWithReservedEntity, {"image", "reserved"}},
    {"insert_resource_twice", insertResourceTwice, {"insertResource", "Score", "already inserted"}},
    {"resource_not_inserted", resourceNotInserted, {"resource", "Score", "not inserted"}},
    {"stable_id_collision", stableIdCollision, {"registerType", "test::Body", "identity_death::FirstBody", "identity_death::SecondBody"}},
    {"resource_stable_id_collision", resourceStableIdCollision, {"registerResource", "test::Purse", "identity_death::FirstPurse", "identity_death::SecondPurse"}},
  };

  if (argumentCount != 2) {
    std::fprintf(stderr, "usage: contract_death <case>\n");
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
