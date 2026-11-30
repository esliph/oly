#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include "oly/core/stable_id.hpp"
#include "oly/ecs/component.hpp"
#include "oly/input/action_map.hpp"

namespace oly::capi {
  // Each entry carries the stable id of its qualified name: it is what a client resolves.
  struct SchemaEvent {
    std::string_view name;
    oly::core::StableId stableId;
    uint32_t size;
    uint32_t alignment;
  };

  struct SchemaAction {
    std::string_view name;
    oly::core::StableId stableId;
    oly::input::ActionKind kind;
  };

  struct SchemaState {
    std::string_view name;
    oly::core::StableId stableId;
  };

  // Defined by the game's generated code (or, in tests, by a hand-written registry).
  std::span<const oly::ecs::ComponentId> schemaComponentIds();
  // In schema order, which is the declaration (and dispatch) order of the events in the Engine.
  std::span<const SchemaEvent> schemaEvents();
  // In schema order; olyResolveAction gives each its per-process ActionId.
  std::span<const SchemaAction> schemaActions();
  // In schema order; the index is the StateId in the Engine.
  std::span<const SchemaState> schemaStates();
}
