#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "oly/app/detail/event_queues.hpp"
#include "oly/app/detail/parallel_scratch.hpp"
#include "oly/app/event.hpp"
#include "oly/core/assert.hpp"
#include "oly/core/job_pool.hpp"
#include "oly/core/type_name.hpp"
#include "oly/ecs/world.hpp"

namespace oly::app {
  // Rows per block, the same on any thread count, so the order of everything a block records never depends on the pool.
  // Initial value, not measured; Task 8 of the phase 3a plan measures it.
  inline constexpr uint32_t ParallelBlockRows = 1024;

  struct NoOutput {};

  // Deferred like Commands, on entities that exist: a block cannot spawn, because reserving an index would write the entity store.
  class BlockCommands {
   private:
    ecs::CommandBuffer* commands_;

   public:
    explicit BlockCommands(ecs::CommandBuffer& commands) noexcept
      : commands_(&commands) {}

    template <class T>
    void add(ecs::Entity entity, T&& value) {
      commands_->add(entity, std::forward<T>(value));
    }
    template <class T>
    void remove(ecs::Entity entity) {
      commands_->template remove<T>(entity);
    }
    void destroy(ecs::Entity entity) {
      commands_->destroy(entity);
    }
    void addById(ecs::Entity entity, ecs::ComponentId componentId, void* value) {
      commands_->addById(entity, componentId, value);
    }
    void removeById(ecs::Entity entity, ecs::ComponentId componentId) {
      commands_->removeById(entity, componentId);
    }
  };

  // What one block of a parallel query sees. Everything it records lands in the block's own buffers.
  template <class Output>
  class BlockContext {
   private:
    std::span<const ecs::Entity> entities_;
    uint32_t index_;
    ecs::CommandBuffer* commands_;
    detail::EventStaging* events_;
    const detail::EventQueues* queues_;
    std::vector<std::byte>* outputs_;

   public:
    BlockContext(std::span<const ecs::Entity> entities, uint32_t index, ecs::CommandBuffer& commands, detail::EventStaging& events, const detail::EventQueues& queues, std::vector<std::byte>& outputs) noexcept
      : entities_(entities),
        index_(index),
        commands_(&commands),
        events_(&events),
        queues_(&queues),
        outputs_(&outputs) {}

    // The entities of the block's rows, in row order.
    std::span<const ecs::Entity> entities() const noexcept {
      return entities_;
    }
    uint32_t index() const noexcept {
      return index_;
    }
    BlockCommands commands() noexcept {
      return BlockCommands(*commands_);
    }
    // E must be declared in the Engine.
    template <class E>
    void emit(const E& event) {
      static_assert(std::is_trivially_copyable_v<E>, "BlockContext::emit: the event must be trivially copyable");
      const EventTypeId type = queues_->typeOf(eventKey<E>());
      [[maybe_unused]] constexpr std::string_view typeName = oly::core::typeName<E>();
      OLY_ASSERT(type != InvalidEventType, "emit: event \"%.*s\" not declared", static_cast<int>(typeName.size()), typeName.data());

      events_->push(type, &event, static_cast<uint32_t>(sizeof(E)));
    }
    void output(const Output& value)
      requires(!std::is_same_v<Output, NoOutput>)
    {
      const std::size_t offset = outputs_->size();

      outputs_->resize(offset + sizeof(Output));
      std::memcpy(outputs_->data() + offset, &value, sizeof(Output));
    }
  };

  // What the blocks of one parallel query output, in block order. Valid until the system's next eachParallel or eachBlockParallel.
  template <class Output>
  class BlockOutputs {
   private:
    const std::vector<std::byte>* outputs_;
    uint32_t blockCount_;

   public:
    BlockOutputs(const std::vector<std::byte>* outputs, uint32_t blockCount) noexcept
      : outputs_(outputs),
        blockCount_(blockCount) {}

    uint32_t count() const noexcept {
      uint32_t total = 0;

      for (uint32_t block = 0; block < blockCount_; ++block) {
        total += static_cast<uint32_t>(outputs_[block].size() / sizeof(Output));
      }

      return total;
    }
    // callback(const Output&): blocks in block order, each block in the order of its output calls.
    template <class F>
    void each(F&& callback) const {
      for (uint32_t block = 0; block < blockCount_; ++block) {
        const std::vector<std::byte>& bytes = outputs_[block];

        for (std::size_t offset = 0; offset < bytes.size(); offset += sizeof(Output)) {
          Output value;

          std::memcpy(&value, bytes.data() + offset, sizeof(Output));
          callback(static_cast<const Output&>(value));
        }
      }
    }
  };

  namespace detail {
    // The callback of eachParallel takes the block first; the ecs query takes it as (Ts&...) or (Entity, Ts&...) and picks
    // by what is invocable, so this keeps exactly the signature the callback has.
    template <class Output, class F, class... Components>
    struct RowAdapter {
      F& callback;
      BlockContext<Output>& block;

      void operator()(Components&... components) const
        requires(!std::is_invocable_v<F&, BlockContext<Output>&, ecs::Entity, Components&...>)
      {
        callback(block, components...);
      }
      void operator()(ecs::Entity entity, Components&... components) const
        requires(std::is_invocable_v<F&, BlockContext<Output>&, ecs::Entity, Components&...>)
      {
        callback(block, entity, components...);
      }
    };

    // Runs body(block, rows) for every block of the query: through the pool when it has threads and there is more than one
    // block, otherwise inline in block order. After the join, the blocks' commands and events join the system's, in block order.
    template <class Output, class EcsQuery, class Body>
    BlockOutputs<Output> runBlocks(EcsQuery& query, ecs::World& world, core::JobPool* pool, const EventQueues& queues, ecs::CommandBuffer& commands, EventStaging& events, ParallelScratch& scratch, Body&& body) {
      static_assert(std::is_trivially_copyable_v<Output>, "eachParallel: the Output must be trivially copyable");

      const auto guard = query.iterationGuard();

      query.collectBlocks(ParallelBlockRows, scratch.blocks);

      const uint32_t blockCount = static_cast<uint32_t>(scratch.blocks.size());

      while (scratch.commands.size() < blockCount) {
        scratch.commands.push_back(world.commands());
      }

      if (scratch.events.size() < blockCount) {
        scratch.events.resize(blockCount);
        scratch.outputs.resize(blockCount);
      }

      for (uint32_t block = 0; block < blockCount; ++block) {
        scratch.commands[block].clear();
        scratch.events[block].clear();
        scratch.outputs[block].clear();
      }

      const auto runBlock = [&](uint32_t block) {
        BlockContext<Output> context(query.entitiesOf(scratch.blocks[block]), block, scratch.commands[block], scratch.events[block], queues, scratch.outputs[block]);

        body(context, scratch.blocks[block]);
      };

      if (pool != nullptr && pool->threadCount() > 1 && blockCount > 1) {
        core::parallelFor(*pool, blockCount, [&](uint32_t block, uint32_t) { runBlock(block); });
      } else {
        for (uint32_t block = 0; block < blockCount; ++block) {
          runBlock(block);
        }
      }

      for (uint32_t block = 0; block < blockCount; ++block) {
        commands.append(scratch.commands[block]);
        events.append(scratch.events[block]);
      }

      return BlockOutputs<Output>(scratch.outputs.data(), blockCount);
    }
  }
}
