#pragma once

#include <cstdint>
#include <utility>

#include "oly/ecs/command_buffer.hpp"
#include "oly/ecs/detail/entity_store.hpp"
#include "oly/ecs/world.hpp"

namespace oly::ecs::detail {

  // Hooks only for the module's tests and benchmarks; production code does not use them.
  struct WorldTestAccess {
    static void flushSequential(World& world, CommandBuffer& commandBuffer) {
      world.flushSequential(commandBuffer);
    }

    static EntityStore& store(World& world) {
      return world.store_;
    }

    // Writes the row tick and leaves the column's largest tick alone, to build a state that breaks I-15 on purpose.
    static void setRowTick(World& world, Entity entity, ComponentId componentId, Tick tick) {
      uint32_t row = 0;

      world.locate(entity, componentId, row)->ticks[row] = tick;
    }

    static void setLargestTick(World& world, Entity entity, ComponentId componentId, Tick tick) {
      uint32_t row = 0;

      world.locate(entity, componentId, row)->largestTick = tick;
    }
  };

  struct CommandBufferTestAccess {
    template <class F>
    static void forEach(const CommandBuffer& commandBuffer, F&& callback) {
      commandBuffer.forEach(std::forward<F>(callback));
    }
  };

  struct EntityStoreTestAccess {
    static void setGeneration(EntityStore& store, uint32_t index, uint32_t generation) noexcept {
      store.records_[index].generation = generation;
    }
  };

}
