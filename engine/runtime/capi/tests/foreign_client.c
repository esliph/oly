#include <stdint.h>
#include <stdio.h>

#include "oly/capi/c_api.h"
#include "oly/capi/engine_api.h"
#include "test_ids.h"

struct ClientEvent {
  uint32_t value;
  float amount;
};

struct ClientComponent {
  uint64_t value;
};

struct Record {
  uint32_t componentId;
  uint32_t eventSum;
  uint32_t handlerCalls;
  uint32_t taskRuns;
  uint32_t taskId;
  uint32_t taskEventCount;
  uint32_t enteredFrom;
  uint32_t enteredCalls;
};

static int failed = 0;

static void check(int condition, int line) {
  if (!condition) {
    printf("foreign_client.c:%d\n", line);
    failed = 1;
  }
}

#define CHECK(condition) check((condition) != 0, __LINE__)

static uint32_t low(unsigned long long stableId) {
  return (uint32_t)(stableId & 0xffffffffull);
}

static uint32_t high(unsigned long long stableId) {
  return (uint32_t)(stableId >> 32);
}

_Static_assert(sizeof(OlyEntity) == 8, "OlyEntity is two uint32_t");
_Static_assert(sizeof(OlyTaskHandle) == 8, "OlyTaskHandle is two uint32_t");
_Static_assert(sizeof(OlyActionState) == 12, "OlyActionState is two floats and a uint32_t");

static void addOneToEveryValue(struct Record* record, OlyEngine* engine) {
  OlyWorld* world = olyEngineWorld(engine);
  const uint32_t componentIds[] = {record->componentId};
  OlyQuery* query = olyQueryCreate(world, componentIds, 0, 1, 0, 0);

  uint32_t blockCount = 0;
  const uintptr_t* descriptors = NULL;
  OlyIteration* iteration = olyQueryBegin(world, query, &blockCount, &descriptors);

  for (uint32_t block = 0; block < blockCount; ++block) {
    const uintptr_t* descriptor = descriptors + block * 3;
    const uintptr_t count = descriptor[0];
    struct ClientComponent* values = (struct ClientComponent*)descriptor[2];

    for (uintptr_t row = 0; row < count; ++row) {
      values[row].value += 1;
    }
  }

  olyQueryEnd(world, iteration);
}

static void invoke(void* userData, OlyEngine* engine, uint32_t kind, uint32_t id, const void* events, uint32_t eventCount) {
  struct Record* record = (struct Record*)userData;

  if (kind == OLY_SCRIPT_SYSTEM) {
    addOneToEveryValue(record, engine);
  } else if (kind == OLY_SCRIPT_HANDLER) {
    const struct ClientEvent* batch = (const struct ClientEvent*)events;

    for (uint32_t index = 0; index < eventCount; ++index) {
      record->eventSum += batch[index].value;
    }

    record->handlerCalls += 1;
  } else if (kind == OLY_SCRIPT_TASK) {
    record->taskRuns += 1;
    record->taskId = id;
    record->taskEventCount = eventCount;
  } else if (kind == OLY_SCRIPT_STATE_HOOK) {
    record->enteredFrom = eventCount;
    record->enteredCalls += 1;
  }
}

int main(void) {
  struct Record record = {0};
  OlyTaskHandle handle = {0, 0};
  OlyEntity entity = {0, 0};
  const struct ClientEvent event = {7, 1.5f};
  struct ClientComponent initial = {41};

  record.componentId = olyResolveComponent(low(CAPI_TEST_COMPONENT_IDENTIFIED), high(CAPI_TEST_COMPONENT_IDENTIFIED));

  CHECK(record.componentId != OLY_UNRESOLVED);
  CHECK(olyComponentSize(record.componentId) == 8);

  CHECK(olyReflectionCount() > 0);

  CHECK(olyResolveComponent(low(CAPI_TEST_UNKNOWN), high(CAPI_TEST_UNKNOWN)) == OLY_UNRESOLVED);

  CHECK(olyResolveEvent(low(CAPI_TEST_EVENT), high(CAPI_TEST_EVENT)) == 0);
  CHECK(olySchemaEventSize(0) == 8);

  const uint32_t moveAction = olyResolveAction(low(CAPI_TEST_ACTION_MOVE), high(CAPI_TEST_ACTION_MOVE));

  CHECK(olyActionKind(moveAction) == OLY_ACTION_AXIS2D);

  uint32_t machine = 0;

  CHECK(olyResolveState(low(CAPI_TEST_STATE_PLAYING), high(CAPI_TEST_STATE_PLAYING), &machine) == 1);
  CHECK(machine == olyResolveMachine(low(CAPI_TEST_MACHINE_GAME), high(CAPI_TEST_MACHINE_GAME)));

  OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);

  olyEngineSetScriptInvoker(engine, invoke, &record);

  olyEntitySpawn(olyEngineWorld(engine), &entity);
  olyComponentAdd(olyEngineWorld(engine), entity.index, entity.generation, record.componentId, &initial);

  olyEngineAddScriptSystem(engine, 1, "addOne");
  olyEngineAddScriptHandler(engine, 0, "sum");
  olyEngineScheduleScriptTask(engine, 0.5, 0.0, 9, &handle);
  olyEngineAddScriptStateHook(engine, OLY_STATE_ENTER, machine, 1, "entered");

  olyEngineRequestState(engine, machine, 1);
  olyEngineEmit(engine, 0, &event);

  olyEngineFrame(engine, 0.0);

  for (int step = 1; step <= 60; ++step) {
    olyEngineFrame(engine, step / 60.0);
  }

  const struct ClientComponent* value = (const struct ClientComponent*)olyComponentGet(olyEngineWorld(engine), entity.index, entity.generation, record.componentId);

  CHECK(value != NULL);
  CHECK(value != NULL && value->value == 101);

  CHECK(record.eventSum == 7);
  CHECK(record.handlerCalls == 1);
  CHECK(record.taskRuns == 1);
  CHECK(record.taskEventCount == 1);
  CHECK(record.taskId == 9);
  CHECK(record.enteredCalls == 1);
  CHECK(record.enteredFrom == 0);

  CHECK(olyEngineState(engine, machine) == 1);
  CHECK(olyEngineIsTaskPending(engine, handle.slot, handle.generation) == 0);

  olyEngineDestroy(engine);

  return failed;
}
