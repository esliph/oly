#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

#include "oly/app/detail/event_queues.hpp"
#include "oly/app/timing.hpp"
#include "oly/ecs/command_buffer.hpp"
#include "oly/ecs/component.hpp"
#include "oly/ecs/query.hpp"

namespace oly::app::detail {

  // What one system keeps between its parallel queries so a warm step allocates nothing. The Engine owns one per SystemId.
  // Each block records into its own commands, events and outputs, which the driver appends in block order after the join.
  struct ParallelScratch {
    std::vector<ecs::RowBlock> blocks;
    std::vector<ecs::CommandBuffer> commands; // [block]
    std::vector<EventStaging> events; // [block]
    std::vector<std::vector<std::byte>> outputs; // [block]
    std::vector<BlockTiming> busy; // [thread], while timing is on: what each thread did in the query being run
    bool running = false; // set by the parallel loop in progress, so a loop nested in a block is refused
    std::vector<ecs::ComponentId> written; // what that loop iterates mutably: complete before its blocks start, and stale once running is false

    bool isWriting(ecs::ComponentId componentId) const noexcept {
      return running && std::find(written.begin(), written.end(), componentId) != written.end();
    }
  };

}
