#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "oly/ecs/component.hpp"
#include "oly/ecs/entity.hpp"

namespace oly::ecs {
  struct ColumnImage {
    ComponentId component;
    const std::byte* data; // rowCount * typeInfo(component).size bytes, row order; may be null when there are no rows
  };

  struct ArchetypeImage {
    std::vector<ComponentId> signature; // sorted, tags included
    std::span<const Entity> entities; // row order
    std::vector<ColumnImage> columns; // the data components of the signature, in ComponentId order
  };

  // The storage of a World as tables, the boundary between the ecs and the save format. It describes tables only.
  struct WorldImage {
    // Copied from the records, which keep it beside the row and the archetype.
    std::vector<uint32_t> generations; // [entity index]; UINT32_MAX marks a retired slot
    std::span<const uint32_t> freeList; // the EntityStore's order: the next allocate takes the back
    std::vector<ArchetypeImage> archetypes; // creation order; [0] is the empty archetype
  };
}
