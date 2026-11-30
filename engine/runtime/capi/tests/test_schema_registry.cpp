#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/capi/schema_registry.hpp"
#include "oly/core/stable_id.hpp"
#include "test_actions.hpp"
#include "test_events.hpp"
#include "test_ids.h"
#include "test_machines.hpp"

static_assert(oly::core::stableIdOf("capitest::CapiIdentified") == CAPI_TEST_COMPONENT_IDENTIFIED);
static_assert(oly::core::stableIdOf("capitest::CapiTestEvent") == CAPI_TEST_EVENT);
static_assert(oly::core::stableIdOf("capitest::capiJump") == CAPI_TEST_ACTION_JUMP);
static_assert(oly::core::stableIdOf("capitest::capiMove") == CAPI_TEST_ACTION_MOVE);
static_assert(oly::core::stableIdOf("capitest::capiAim") == CAPI_TEST_ACTION_AIM);
static_assert(oly::core::stableIdOf("capitest::capiGame") == CAPI_TEST_MACHINE_GAME);
static_assert(oly::core::stableIdOf("capitest::capiMenu") == CAPI_TEST_STATE_MENU);
static_assert(oly::core::stableIdOf("capitest::capiPlaying") == CAPI_TEST_STATE_PLAYING);
static_assert(oly::core::stableIdOf("capitest::Unknown") == CAPI_TEST_UNKNOWN);

namespace oly::app {
  void setUpGame(Engine& engine) {
    engine.declareEvent<CapiTestEvent>("CapiTestEvent");
    engine.declareAction(capiJump().id);
    engine.declareAction(capiMove().id);
    engine.declareAction(capiAim().id);
    engine.declareMachine(capiGame());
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
      {"capitest::capiJump", CAPI_TEST_ACTION_JUMP, oly::input::ActionKind::Button},
      {"capitest::capiMove", CAPI_TEST_ACTION_MOVE, oly::input::ActionKind::Axis2d},
      {"capitest::capiAim", CAPI_TEST_ACTION_AIM, oly::input::ActionKind::Pointer},
    };
    return actions;
  }

  std::span<const oly::app::Machine> schemaMachines() {
    static const oly::app::Machine machines[] = {capiGame()};
    return machines;
  }
}
