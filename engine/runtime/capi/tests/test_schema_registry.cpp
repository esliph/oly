#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/capi/schema_registry.hpp"
#include "oly/core/stable_id.hpp"
#include "test_events.hpp"
#include "test_ids.h"

static_assert(oly::core::stableIdOf("capitest::CapiIdentified") == CAPI_TEST_COMPONENT_IDENTIFIED);
static_assert(oly::core::stableIdOf("capitest::CapiTestEvent") == CAPI_TEST_EVENT);
static_assert(oly::core::stableIdOf("capitest::capiJump") == CAPI_TEST_ACTION_JUMP);
static_assert(oly::core::stableIdOf("capitest::capiMove") == CAPI_TEST_ACTION_MOVE);
static_assert(oly::core::stableIdOf("capitest::capiAim") == CAPI_TEST_ACTION_AIM);
static_assert(oly::core::stableIdOf("capitest::capiMenu") == CAPI_TEST_STATE_MENU);
static_assert(oly::core::stableIdOf("capitest::capiPlaying") == CAPI_TEST_STATE_PLAYING);
static_assert(oly::core::stableIdOf("capitest::Unknown") == CAPI_TEST_UNKNOWN);

namespace oly::app {
  void setUpGame(Engine& engine) {
    engine.declareEvent<CapiTestEvent>("CapiTestEvent");
    engine.actions().declare(oly::input::ActionKind::Button, "capiJump");
    engine.actions().declare(oly::input::ActionKind::Axis2d, "capiMove");
    engine.actions().declare(oly::input::ActionKind::Pointer, "capiAim");
    engine.declareState("capiMenu");
    engine.declareState("capiPlaying");
  }
}

namespace oly::capi {
  std::span<const oly::ecs::ComponentId> schemaComponentIds() {
    static const oly::ecs::ComponentId ids[] = {oly::ecs::componentId<A>(), oly::ecs::componentId<B>(), oly::ecs::componentId<Tag>(), oly::ecs::componentId<CapiIdentified>()};
    return ids;
  }

  std::span<const SchemaEvent> schemaEvents() {
    static const SchemaEvent events[] = {
      {"capitest::CapiTestEvent", CAPI_TEST_EVENT, sizeof(CapiTestEvent), alignof(CapiTestEvent)},
    };
    return events;
  }

  std::span<const SchemaAction> schemaActions() {
    static const SchemaAction actions[] = {
      {"capiJump", CAPI_TEST_ACTION_JUMP, oly::input::ActionKind::Button},
      {"capiMove", CAPI_TEST_ACTION_MOVE, oly::input::ActionKind::Axis2d},
      {"capiAim", CAPI_TEST_ACTION_AIM, oly::input::ActionKind::Pointer},
    };
    return actions;
  }

  std::span<const SchemaState> schemaStates() {
    static const SchemaState states[] = {
      {"capiMenu", CAPI_TEST_STATE_MENU},
      {"capiPlaying", CAPI_TEST_STATE_PLAYING},
    };
    return states;
  }
}
