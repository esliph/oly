// Each case violates a C API contract and must trigger OLY_ASSERT with the required substrings; only compiled
// with asserts enabled. Same protocol as the ecs contract_death.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/app/schema.hpp"
#include "oly/capi/c_api.h"
#include "oly/capi/engine_api.h"
#include "oly/capi/schema_registry.hpp"
#include "oly/core/assert.hpp"
#include "oly/ecs/component.hpp"
#include "test_machines.hpp"

namespace oly::app {

  void setUpGame(Engine& engine, PluginConfigs) {
    engine.declareAction(oly::input::buttonAction("jump").id);
    engine.declareAction(oly::input::axis2dAction("move").id);
    engine.declareMachine(capiGame());
  }

  std::span<const core::TypeDescriptor> reflectionTable() {
    return {};
  }

}

namespace oly::capi {

  std::span<const oly::ecs::ComponentId> schemaComponentIds() {
    return {};
  }

  std::span<const SchemaEvent> schemaEvents() {
    return {};
  }

  std::span<const SchemaAction> schemaActions() {
    static const SchemaAction actions[] = {
      {"jump", 1, oly::input::ActionKind::Button},
      {"move", 2, oly::input::ActionKind::Axis2d},
    };
    return actions;
  }

  std::span<const oly::app::Machine> schemaMachines() {
    static const oly::app::Machine machines[] = {capiGame()};
    return machines;
  }

}

namespace {

  struct Counter {
    uint64_t value;
  };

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

  void queryEndOutOfOrder() {
    OlyWorld* world = olyWorldCreate();
    const uint32_t ids[] = {oly::ecs::componentId<Counter>()};
    OlyQuery* query = olyQueryCreate(world, ids, 1, 0, 0, 0);

    uint32_t blockCount = 0;
    const uintptr_t* descriptors = nullptr;
    OlyIteration* outer = olyQueryBegin(world, query, &blockCount, &descriptors);

    olyQueryBegin(world, query, &blockCount, &descriptors);
    olyQueryEnd(world, outer);
  }

  void systemSpawnOutsideSystem() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);
    OlyEntity entity{};

    olySystemSpawn(engine, &entity);
  }

  void enginePhaseOutOfRange() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);

    olyEngineAddScriptSystem(engine, 6, "x");
  }

  void scriptSystemInRender() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);

    olyEngineAddScriptSystem(engine, 3, "draw");

    olyEngineFrame(engine, 0.0);
  }

  void loadReportListOutOfRange() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);

    olyEngineLoadReportCount(engine, 5);
  }

  void engineEmitOutOfRange() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);
    const uint32_t value = 0;

    olyEngineEmit(engine, 5, &value);
  }

  void scheduleScriptTaskNegativeInterval() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);
    OlyTaskHandle task{};

    olyEngineScheduleScriptTask(engine, 0.0, -1.0, 1, &task);
  }

  void bindButtonWrongKind() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);

    olyEngineBindButton(engine, oly::input::axis2dAction("move").id, 0x0007002Cu);
  }

  void actionUndeclared() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);

    olyEngineClearBindings(engine, 9);
  }

  void directSpawnOutsideContext() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);
    OlyEntity entity{};

    olyDirectSpawn(engine, &entity);
  }

  void contextScopeOutsideContext() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);

    olyContextScopeTo(engine, 0, 0, 1);
  }

  void stateHookInvalidWhen() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);

    olyEngineAddScriptStateHook(engine, 2, capiGame().id, 0, "x");
  }

  void requestStateOutOfRangeC() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);

    olyEngineRequestState(engine, capiGame().id, 9);
  }

  void setScriptInvokerNull() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);

    olyEngineSetScriptInvoker(engine, nullptr, nullptr);
  }

  void scriptWithoutInvoker() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);

    olyEngineAddScriptSystem(engine, 1, "x");

    olyEngineFrame(engine, 0.0);
    olyEngineFrame(engine, 1.0 / 60);
  }

  void orderSystemsCycle() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);
    const uint32_t first = olyEngineAddScriptSystem(engine, 1, "first");
    const uint32_t second = olyEngineAddScriptSystem(engine, 1, "second");

    olyEngineOrderSystems(engine, first, second);
    olyEngineOrderSystems(engine, second, first);

    olyEngineFrame(engine, 0.0);
  }

  void orderSystemByNameOutOfRange() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);

    olyEngineAddScriptSystem(engine, 1, "only");

    olyEngineOrderSystemByName(engine, 7, 1, "only");
  }

  void orderSystemByUnknownName() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);
    const uint32_t script = olyEngineAddScriptSystem(engine, 1, "script");

    olyEngineOrderSystemByName(engine, script, 0, "typo");

    olyEngineFrame(engine, 0.0);
  }

  void orderSystemByNullName() {
    OlyEngine* engine = olyEngineCreate(60.0, 5, 16, 1, 60, 0);
    const uint32_t script = olyEngineAddScriptSystem(engine, 1, "script");

    olyEngineOrderSystemByName(engine, script, 1, nullptr);
  }

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };

}

int main(int argumentCount, char** arguments) {
  static const std::vector<Case> cases = {
    {"query_end_out_of_order", queryEndOutOfOrder, {"olyQueryEnd", "out of order"}},
    {"direct_spawn_outside_context", directSpawnOutsideContext, {"olyDirectSpawn", "outside"}},
    {"context_scope_outside_context", contextScopeOutsideContext, {"olyContextScopeTo", "outside"}},
    {"state_hook_invalid_when", stateHookInvalidWhen, {"when", "invalid"}},
    {"request_state_out_of_range_c", requestStateOutOfRangeC, {"requestState", "out of range"}},
    {"system_spawn_outside_system", systemSpawnOutsideSystem, {"olySystemSpawn", "outside a system"}},
    {"engine_phase_out_of_range", enginePhaseOutOfRange, {"phase"}},
    {"script_system_in_render", scriptSystemInRender, {"Render", "reaches the World"}},
    {"load_report_list_out_of_range", loadReportListOutOfRange, {"olyEngineLoadReportCount", "list=5"}},
    {"bind_button_wrong_kind", bindButtonWrongKind, {"olyEngineBindButton", "kind"}},
    {"action_undeclared", actionUndeclared, {"olyEngineClearBindings", "is not declared in this Engine"}},
    {"engine_emit_out_of_range", engineEmitOutOfRange, {"olyEngineEmit", "eventType"}},
    {"schedule_script_task_negative_interval", scheduleScriptTaskNegativeInterval, {"schedule", "interval"}},
    {"set_script_invoker_null", setScriptInvokerNull, {"olyEngineSetScriptInvoker", "null"}},
    {"script_without_invoker", scriptWithoutInvoker, {"no invoker", "kind=0"}},
    {"order_systems_cycle", orderSystemsCycle, {"frame: cycle of system constraints"}},
    {"order_system_by_name_out_of_range", orderSystemByNameOutOfRange, {"before/after", "system=7", "out of range"}},
    {"order_system_by_unknown_name", orderSystemByUnknownName, {"frame: constraint names system \"typo\", which is not registered"}},
    {"order_system_by_null_name", orderSystemByNullName, {"olyEngineOrderSystemByName", "system=0", "null"}},
  };

  if (argumentCount != 2) {
    std::fprintf(stderr, "usage: capi_contract_death <case>\n");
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
