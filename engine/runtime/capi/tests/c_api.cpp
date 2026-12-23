#include "oly/capi/c_api.h"

#include <doctest/doctest.h>

#include <cstring>
#include <string_view>
#include <vector>

#include "components.hpp"
#include "oly/capi/world.hpp"
#include "test_actions.hpp"
#include "test_events.hpp"
#include "test_ids.h"
#include "test_machines.hpp"

namespace {

  uint32_t low(uint64_t stableId) {
    return static_cast<uint32_t>(stableId & 0xffffffffu);
  }

  uint32_t high(uint64_t stableId) {
    return static_cast<uint32_t>(stableId >> 32);
  }

  // 2 + readCount + writeCount for the query read A, write B: [count, entities, column A, column B].
  constexpr uint32_t DescriptorStrideReadAWriteB = 4;

  struct WorldFixture {
    OlyWorld* world = olyWorldCreate();

    ~WorldFixture() {
      olyWorldDestroy(world);
    }

    bool invariantsHold() {
      char message[256];
      const bool ok = olyWorldCheckInvariants(world, message, sizeof(message)) == 1;

      CHECK_MESSAGE(ok, message);

      return ok;
    }

    OlyEntity spawn() {
      OlyEntity entity{};

      olyEntitySpawn(world, &entity);

      return entity;
    }

    oly::ecs::World& ecs() {
      return oly::capi::worldOf(world);
    }
  };

}

TEST_CASE("resolve finds each schema declaration and returns OLY_UNRESOLVED for an unknown id") {
  const uint32_t identified = olyResolveComponent(low(CAPI_TEST_COMPONENT_IDENTIFIED), high(CAPI_TEST_COMPONENT_IDENTIFIED));

  CHECK(identified == oly::ecs::componentId<CapiIdentified>());
  CHECK(olyResolveComponent(low(CAPI_TEST_UNKNOWN), high(CAPI_TEST_UNKNOWN)) == OLY_UNRESOLVED);

  CHECK(olyResolveEvent(low(CAPI_TEST_EVENT), high(CAPI_TEST_EVENT)) == 0);
  CHECK(olyResolveEvent(low(CAPI_TEST_UNKNOWN), high(CAPI_TEST_UNKNOWN)) == OLY_UNRESOLVED);

  CHECK(olyResolveAction(low(CAPI_TEST_ACTION_JUMP), high(CAPI_TEST_ACTION_JUMP)) == capiJump().id);
  CHECK(olyResolveAction(low(CAPI_TEST_ACTION_AIM), high(CAPI_TEST_ACTION_AIM)) == capiAim().id);
  CHECK(olyResolveAction(low(CAPI_TEST_UNKNOWN), high(CAPI_TEST_UNKNOWN)) == OLY_UNRESOLVED);

  uint32_t machine = 0;

  CHECK(olyResolveMachine(low(CAPI_TEST_MACHINE_GAME), high(CAPI_TEST_MACHINE_GAME)) == capiGame().id);
  CHECK(olyResolveMachine(low(CAPI_TEST_UNKNOWN), high(CAPI_TEST_UNKNOWN)) == OLY_UNRESOLVED);

  CHECK(olyResolveState(low(CAPI_TEST_STATE_PLAYING), high(CAPI_TEST_STATE_PLAYING), &machine) == 1);
  CHECK(machine == capiGame().id);
  CHECK(olyMachineStateCount(machine) == 2);
  CHECK(olyResolveState(low(CAPI_TEST_UNKNOWN), high(CAPI_TEST_UNKNOWN), &machine) == OLY_UNRESOLVED);

  CHECK(olyActionKind(capiMove().id) == OLY_ACTION_AXIS2D);

  CHECK(olyComponentSize(identified) == sizeof(CapiIdentified));
}

TEST_CASE("a component with no identity never resolves, even for the id 0") {
  CHECK(olyResolveComponent(0, 0) == OLY_UNRESOLVED);
}

TEST_CASE("component size and alignment by ComponentId") {
  CHECK(olyComponentSize(oly::ecs::componentId<A>()) == sizeof(A));
  CHECK(olyComponentAlignment(oly::ecs::componentId<A>()) == alignof(A));
  CHECK(olyComponentSize(oly::ecs::componentId<Tag>()) == 0);
}

TEST_CASE("olyComponentAdd by ID and olyComponentGet returns the value") {
  WorldFixture fixture;
  const OlyEntity entity = fixture.spawn();
  const uint32_t idA = oly::ecs::componentId<A>();
  A value{5};

  olyComponentAdd(fixture.world, entity.index, entity.generation, idA, &value);

  CHECK(static_cast<A*>(olyComponentGet(fixture.world, entity.index, entity.generation, idA))->value == 5);
  CHECK(olyComponentHas(fixture.world, entity.index, entity.generation, idA) == 1);
  CHECK(fixture.invariantsHold());
}

TEST_CASE("olyComponentGet marks the component") {
  WorldFixture fixture;
  const oly::ecs::Entity entity = fixture.ecs().spawn(A{1}, B{0, 0});

  fixture.ecs().advanceChangeTick(1);

  olyComponentGet(fixture.world, entity.index, entity.generation, oly::ecs::componentId<A>());

  CHECK(fixture.ecs().changeTickOf<A>(entity) == 2);
  CHECK(fixture.ecs().changeTickOf<B>(entity) == 1);
}

TEST_CASE("olyComponentGetConst returns the value without marking the component") {
  WorldFixture fixture;
  const oly::ecs::Entity entity = fixture.ecs().spawn(A{7}, B{0, 0});

  fixture.ecs().advanceChangeTick(1);

  const A* value = static_cast<const A*>(olyComponentGetConst(fixture.world, entity.index, entity.generation, oly::ecs::componentId<A>()));

  REQUIRE(value != nullptr);
  CHECK(value->value == 7);

  CHECK(fixture.ecs().changeTickOf<A>(entity) == 1);
  CHECK(fixture.ecs().changeTickOf<B>(entity) == 1);
}

TEST_CASE("olyQueryBegin marks its write columns, not its read columns") {
  WorldFixture fixture;
  const oly::ecs::Entity entity = fixture.ecs().spawn(A{1}, B{0, 0});

  fixture.ecs().advanceChangeTick(1);

  const uint32_t ids[] = {oly::ecs::componentId<A>(), oly::ecs::componentId<B>()};
  OlyQuery* query = olyQueryCreate(fixture.world, ids, 1, 1, 0, 0);
  uint32_t blockCount = 0;
  const uintptr_t* descriptors = nullptr;

  OlyIteration* iteration = olyQueryBegin(fixture.world, query, &blockCount, &descriptors);

  olyQueryEnd(fixture.world, iteration);

  CHECK(fixture.ecs().changeTickOf<A>(entity) == 1);
  CHECK(fixture.ecs().changeTickOf<B>(entity) == 2);
}

TEST_CASE("olyComponentRemove by ID removes the component") {
  WorldFixture fixture;
  const OlyEntity entity = fixture.spawn();
  const uint32_t idA = oly::ecs::componentId<A>();
  A value{5};

  olyComponentAdd(fixture.world, entity.index, entity.generation, idA, &value);

  olyComponentRemove(fixture.world, entity.index, entity.generation, idA);

  CHECK(olyComponentHas(fixture.world, entity.index, entity.generation, idA) == 0);
  CHECK(olyComponentGet(fixture.world, entity.index, entity.generation, idA) == nullptr);
  CHECK(fixture.invariantsHold());
}

TEST_CASE("tag added by ID exists but has no data") {
  WorldFixture fixture;
  const OlyEntity entity = fixture.spawn();
  const uint32_t idTag = oly::ecs::componentId<Tag>();

  olyComponentAdd(fixture.world, entity.index, entity.generation, idTag, nullptr);

  CHECK(olyComponentHas(fixture.world, entity.index, entity.generation, idTag) == 1);
  CHECK(olyComponentGet(fixture.world, entity.index, entity.generation, idTag) == nullptr);
  CHECK(fixture.invariantsHold());
}

TEST_CASE("olyEntityDestroy kills the entity and its components stop being accessible") {
  WorldFixture fixture;
  const OlyEntity entity = fixture.spawn();
  const uint32_t idA = oly::ecs::componentId<A>();
  A value{5};

  olyComponentAdd(fixture.world, entity.index, entity.generation, idA, &value);

  olyEntityDestroy(fixture.world, entity.index, entity.generation);

  CHECK(olyEntityIsAlive(fixture.world, entity.index, entity.generation) == 0);
  CHECK(olyComponentGet(fixture.world, entity.index, entity.generation, idA) == nullptr);
  CHECK(fixture.invariantsHold());
}

TEST_CASE("olyQueryBegin delivers descriptors per block") {
  WorldFixture fixture;

  for (uint64_t value = 1; value <= 3; ++value) {
    fixture.ecs().spawn(A{value}, B{0, 0});
  }

  for (uint64_t value = 10; value <= 20; value += 10) {
    fixture.ecs().spawn(A{value}, B{0, 0}, Tag{});
  }

  const uint32_t ids[] = {oly::ecs::componentId<A>(), oly::ecs::componentId<B>()};
  OlyQuery* query = olyQueryCreate(fixture.world, ids, 1, 1, 0, 0);
  uint32_t blockCount = 0;
  const uintptr_t* descriptors = nullptr;

  OlyIteration* iteration = olyQueryBegin(fixture.world, query, &blockCount, &descriptors);

  CHECK(blockCount == 2);
  CHECK(fixture.ecs().isIterating());

  uint64_t sum = 0;
  uint32_t rows = 0;

  for (uint32_t block = 0; block < blockCount; ++block) {
    const uintptr_t* descriptor = descriptors + block * DescriptorStrideReadAWriteB;
    const auto* entities = reinterpret_cast<const oly::ecs::Entity*>(descriptor[1]);
    const auto* columnA = reinterpret_cast<const A*>(descriptor[2]);

    CHECK(descriptor[3] != 0);

    for (uint32_t row = 0; row < descriptor[0]; ++row) {
      sum += columnA[row].value;

      CHECK(fixture.ecs().isAlive(entities[row]));

      ++rows;
    }
  }

  CHECK(rows == 5);
  CHECK(sum == 36);

  olyQueryEnd(fixture.world, iteration);
}

TEST_CASE("olyQueryEnd ends the iteration") {
  WorldFixture fixture;

  fixture.ecs().spawn(A{1}, B{0, 0});

  const uint32_t ids[] = {oly::ecs::componentId<A>(), oly::ecs::componentId<B>()};
  OlyQuery* query = olyQueryCreate(fixture.world, ids, 1, 1, 0, 0);

  uint32_t blockCount = 0;
  const uintptr_t* descriptors = nullptr;
  OlyIteration* iteration = olyQueryBegin(fixture.world, query, &blockCount, &descriptors);

  olyQueryEnd(fixture.world, iteration);

  CHECK_FALSE(fixture.ecs().isIterating());
  CHECK(fixture.invariantsHold());
}

TEST_CASE("olyQueryCreate is cached") {
  WorldFixture fixture;
  const uint32_t ids[] = {oly::ecs::componentId<A>(), oly::ecs::componentId<B>()};
  const uint32_t withTag[] = {oly::ecs::componentId<A>(), oly::ecs::componentId<B>(), oly::ecs::componentId<Tag>()};

  CHECK(olyQueryCreate(fixture.world, ids, 1, 1, 0, 0) == olyQueryCreate(fixture.world, ids, 1, 1, 0, 0));
  CHECK(olyQueryCreate(fixture.world, withTag, 1, 1, 1, 0) != olyQueryCreate(fixture.world, ids, 1, 1, 0, 0));
}

TEST_CASE("nested olyQueryBegin preserves the outer descriptors") {
  WorldFixture fixture;

  for (uint64_t value = 0; value < 4; ++value) {
    fixture.ecs().spawn(A{value}, B{0, 0});
  }

  fixture.ecs().spawn(A{9}, B{0, 0}, Tag{});

  const uint32_t ids[] = {oly::ecs::componentId<A>(), oly::ecs::componentId<B>()};
  OlyQuery* query = olyQueryCreate(fixture.world, ids, 1, 1, 0, 0);

  uint32_t outerBlocks = 0;
  const uintptr_t* outer = nullptr;
  OlyIteration* outerIteration = olyQueryBegin(fixture.world, query, &outerBlocks, &outer);

  const std::vector<uintptr_t> outerCopy(outer, outer + outerBlocks * DescriptorStrideReadAWriteB);

  uint32_t innerBlocks = 0;
  const uintptr_t* inner = nullptr;

  OlyIteration* innerIteration = olyQueryBegin(fixture.world, query, &innerBlocks, &inner);

  olyQueryEnd(fixture.world, innerIteration);

  CHECK(innerBlocks == outerBlocks);
  CHECK(inner != outer);
  CHECK(fixture.ecs().isIterating());
  CHECK(std::memcmp(outer, outerCopy.data(), outerCopy.size() * sizeof(uintptr_t)) == 0);

  olyQueryEnd(fixture.world, outerIteration);

  CHECK_FALSE(fixture.ecs().isIterating());
  CHECK(fixture.invariantsHold());
}

TEST_CASE("worldOf gives access to the handle's World") {
  WorldFixture fixture;
  const OlyEntity handle = fixture.spawn();

  CHECK(oly::capi::worldOf(fixture.world).isAlive(oly::ecs::Entity{handle.index, handle.generation}));
}

TEST_CASE("repeated iteration reuses the slot") {
  WorldFixture fixture;

  fixture.ecs().spawn(A{1});

  const uint32_t ids[] = {oly::ecs::componentId<A>()};
  OlyQuery* query = olyQueryCreate(fixture.world, ids, 1, 0, 0, 0);
  uint32_t blockCount = 0;
  const uintptr_t* descriptors = nullptr;

  OlyIteration* first = olyQueryBegin(fixture.world, query, &blockCount, &descriptors);

  olyQueryEnd(fixture.world, first);

  OlyIteration* second = olyQueryBegin(fixture.world, query, &blockCount, &descriptors);

  olyQueryEnd(fixture.world, second);

  CHECK(first == second);
}

TEST_CASE("schema events exposed by the C API") {
  CHECK(olySchemaEventSize(0) == sizeof(CapiTestEvent));
  CHECK(olySchemaEventAlignment(0) == alignof(CapiTestEvent));
}

TEST_CASE("action kinds exposed by the C API") {
  CHECK(olyActionKind(capiJump().id) == OLY_ACTION_BUTTON);
  CHECK(olyActionKind(capiMove().id) == OLY_ACTION_AXIS2D);
  CHECK(olyActionKind(capiAim().id) == OLY_ACTION_POINTER);
}

TEST_CASE("olyReflectionFind gives the index of a type, and the calls read its descriptor") {
  const uint32_t pair = olyReflectionFind(low(CAPI_TEST_STRUCT_PAIR), high(CAPI_TEST_STRUCT_PAIR));

  REQUIRE(pair != OLY_UNRESOLVED);
  CHECK(std::string_view(olyReflectionName(pair)) == "capitest::CapiPair");
  CHECK(olyReflectionKind(pair) == OLY_DESCRIPTOR_STRUCT);
  CHECK(olyReflectionSize(pair) == 8);
  CHECK(olyReflectionAlignment(pair) == 4);
  CHECK(olyReflectionHasPadding(pair) == 1);

  REQUIRE(olyReflectionFieldCount(pair) == 2);
  CHECK(std::string_view(olyReflectionFieldName(pair, 1)) == "large");

  OlyFieldDescriptor large{};
  olyReflectionField(pair, 1, &large);

  CHECK(large.type == OLY_FIELD_U32);
  CHECK(large.offset == 4);
  CHECK(large.arrayLength == 0);
  CHECK(large.typeIdLow == 0);
  CHECK(large.typeIdHigh == 0);
}

TEST_CASE("olyReflectionHasPadding is 0 for a type whose fields fill its size") {
  const uint32_t identified = olyReflectionFind(low(CAPI_TEST_COMPONENT_IDENTIFIED), high(CAPI_TEST_COMPONENT_IDENTIFIED));

  REQUIRE(identified != OLY_UNRESOLVED);
  CHECK(olyReflectionHasPadding(identified) == 0);
}

TEST_CASE("an enum's value names are read in order, and an unknown stable id is unresolved") {
  const uint32_t mode = olyReflectionFind(low(CAPI_TEST_ENUM_MODE), high(CAPI_TEST_ENUM_MODE));

  REQUIRE(olyReflectionEnumValueCount(mode) == 2);
  CHECK(std::string_view(olyReflectionEnumValueName(mode, 0)) == "calm");
  CHECK(std::string_view(olyReflectionEnumValueName(mode, 1)) == "angry");
  CHECK(olyReflectionFind(low(CAPI_TEST_UNKNOWN), high(CAPI_TEST_UNKNOWN)) == OLY_UNRESOLVED);
}
