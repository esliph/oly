#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "oly/app/access.hpp"
#include "oly/app/controls.hpp"
#include "oly/app/detail/event_queues.hpp"
#include "oly/app/detail/parallel_scratch.hpp"
#include "oly/app/detail/snapshot_store.hpp"
#include "oly/app/event.hpp"
#include "oly/app/machine.hpp"
#include "oly/app/parallel.hpp"
#include "oly/app/phase.hpp"
#include "oly/app/scheduler.hpp"
#include "oly/app/state.hpp"
#include "oly/app/system.hpp"
#include "oly/app/timing.hpp"
#include "oly/assets/handle.hpp"
#include "oly/assets/lease.hpp"
#include "oly/core/assert.hpp"
#include "oly/core/job_pool.hpp"
#include "oly/core/type_name.hpp"
#include "oly/ecs/world.hpp"

namespace oly::app {
  namespace detail {
    // The current state index of every machine, by MachineId, which the Engine updates in stage 5.
    struct MachineStates {
      std::vector<uint32_t> current;
    };
  }

  // Constant for a whole phase run: `paused` is the pause request read when the phase starts.
  struct StepInfo {
    double time;
    float fixedDeltaTime;
    float interpolation;
    bool paused;
    const detail::MachineStates* machines;
    // The fixed steps the simulation launched for this frame; the first render of a frame reads it to tell a frame that stepped from one that did not.
    uint32_t launchedSteps = 0;

    // index is NoStateIndex when the machine is not active.
    State state(Machine machine) const noexcept {
      const bool known = machines != nullptr && machine.id < machines->current.size();

      return State{machine.id, known ? machines->current[machine.id] : NoStateIndex};
    }
  };

  struct SystemInfo {
    SystemId id;
    std::string_view name;
    PhaseId phase;
    ScheduleKind schedule;
  };

  namespace detail {
    template <class...>
    struct TypeList {};

    template <class T>
    struct IsFilter : std::false_type {};
    template <class... Us>
    struct IsFilter<ecs::With<Us...>> : std::true_type {};
    template <class... Us>
    struct IsFilter<ecs::Without<Us...>> : std::true_type {};
    template <class T>
    struct IsFilter<ecs::Changed<T>> : std::true_type {};

    template <class T>
    inline constexpr bool IsChanged = false;
    template <class T>
    inline constexpr bool IsChanged<ecs::Changed<T>> = true;

    // The component whose rows or ticks a parameter of Query<Ts...> reads; void for a filter that only matches archetypes.
    template <class T>
    struct ReadOf {
      using Component = std::conditional_t<IsFilter<T>::value, void, std::remove_const_t<T>>;
    };
    template <class T>
    struct ReadOf<ecs::Changed<T>> {
      using Component = T;
    };

    // Splits the parameters of Query<Ts...> into the components it iterates and the filters it only matches.
    template <class Components, class Filters, class... Rest>
    struct SplitQuery;
    template <class... Components, class... Filters>
    struct SplitQuery<TypeList<Components...>, TypeList<Filters...>> {
      using ComponentList = TypeList<Components...>;
      using FilterList = TypeList<Filters...>;
      using EcsQuery = ecs::Query<Components...>;
    };
    template <class... Components, class... Filters, class T, class... Rest>
    struct SplitQuery<TypeList<Components...>, TypeList<Filters...>, T, Rest...>
      : std::conditional_t<IsFilter<T>::value, SplitQuery<TypeList<Components...>, TypeList<Filters..., T>, Rest...>, SplitQuery<TypeList<Components..., T>, TypeList<Filters...>, Rest...>> {};

    struct RunContext;

    // The conflict id of a frame resource, apart from the World resource of the same type.
    template <class T>
    struct FrameResourceKey {};

    // The conflict ids of a snapshot's two instances: a write of the back one never conflicts with a read of the front one.
    template <class T>
    struct SnapshotBack {};
    template <class T>
    struct SnapshotFront {};

    template <class T>
    inline constexpr bool IsTag = std::is_empty_v<std::remove_cv_t<T>>;
  }

  // Ts: T or const T, plus ecs::With<...> and ecs::Without<...> in any position.
  template <class... Ts>
  class Query {
   private:
    using Split = detail::SplitQuery<detail::TypeList<>, detail::TypeList<>, Ts...>;

    typename Split::EcsQuery* query_;
    detail::RunContext* context_;

    // A Changed<T> filter keeps rows, not spans: eachBlock, eachBlockParallel, single and trySingle do not compile with one.
    static constexpr bool HasChanged = (detail::IsChanged<Ts> || ...);

   public:
    explicit Query(typename Split::EcsQuery& query, detail::RunContext* context = nullptr) noexcept
      : query_(&query),
        context_(context) {}

    size_t matchedCount() const noexcept {
      return query_->matchedCount();
    }
    // Inside a system, every iteration marks with the system's tick and `Changed<T>` compares with its last run.
    template <class F>
    void each(F&& callback) {
      assertNotWritten("each");

      if (const ecs::ChangeTicks* ticks = ticksOrNull()) {
        query_->each(*ticks, std::forward<F>(callback));
      } else {
        query_->each(std::forward<F>(callback));
      }
    }
    template <class F>
    void eachBlock(F&& callback)
      requires(!HasChanged)
    {
      assertNotWritten("eachBlock");

      if (const ecs::ChangeTicks* ticks = ticksOrNull()) {
        query_->eachBlock(*ticks, std::forward<F>(callback));
      } else {
        query_->eachBlock(std::forward<F>(callback));
      }
    }
    auto single()
      requires(!HasChanged)
    {
      assertNotWritten("single");

      if (const ecs::ChangeTicks* ticks = ticksOrNull()) {
        return query_->single(*ticks);
      }

      return query_->single();
    }
    auto trySingle()
      requires(!HasChanged)
    {
      assertNotWritten("trySingle");

      if (const ecs::ChangeTicks* ticks = ticksOrNull()) {
        return query_->trySingle(*ticks);
      }

      return query_->trySingle();
    }

    // callback(BlockContext<Output>&, Ts&...) or callback(BlockContext<Output>&, ecs::Entity, Ts&...), once per row, with the
    // blocks of ParallelBlockRows rows spread over the pool. Only valid on a Query parameter of a system.
    template <class Output = NoOutput, class F>
    BlockOutputs<Output> eachParallel(F&& callback);
    // callback(BlockContext<Output>&, std::span<Ts>...), once per block.
    template <class Output = NoOutput, class F>
    BlockOutputs<Output> eachBlockParallel(F&& callback)
      requires(!HasChanged);

   private:
    const ecs::ChangeTicks* ticksOrNull() const noexcept;
    void assertNotWritten(const char* operation) const noexcept;
  };

  // Lookup<const Tag> gives has only; a tag cannot be written.
  template <class T>
  class Lookup {
    static_assert(!detail::IsTag<T> || std::is_const_v<T>, "Lookup<Tag> is not allowed; use Lookup<const Tag>, which gives has only");

   private:
    ecs::World* world_;
    ecs::ChangeTicks ticks_;
    const detail::ParallelScratch* scratch_;

   public:
    Lookup(ecs::World& world, ecs::ChangeTicks ticks, const detail::ParallelScratch* scratch = nullptr) noexcept
      : world_(&world),
        ticks_(ticks),
        scratch_(scratch) {}

    // A mutable Lookup marks the component with the tick of its system; Lookup<const T> never marks.
    T& get(ecs::Entity entity) const
      requires(!detail::IsTag<T>)
    {
      assertNotWritten("get", entity);

      return world_->template get<T>(entity, ticks_.current);
    }
    T* tryGet(ecs::Entity entity) const noexcept
      requires(!detail::IsTag<T>)
    {
      assertNotWritten("tryGet", entity);

      return world_->template tryGet<T>(entity, ticks_.current);
    }
    // Whether the component changed since the last run of the system that holds this Lookup. A dead entity or one without
    // T is a contract error, like get.
    bool changed(ecs::Entity entity) const
      requires(!detail::IsTag<T>)
    {
      assertNotWritten("changed", entity);

      return world_->template changeTickOf<T>(entity) > ticks_.lastRun;
    }
    bool has(ecs::Entity entity) const noexcept {
      return world_->template has<T>(entity);
    }

   private:
    void assertNotWritten([[maybe_unused]] const char* operation, [[maybe_unused]] ecs::Entity entity) const noexcept {
      OLY_ASSERT(scratch_ == nullptr || !scratch_->isWriting(ecs::componentId<T>()), "{} e={}:{} type={}: the running parallel loop writes this component; its blocks read it only through the reference or span they receive", operation, entity.index, entity.generation, core::typeName<std::remove_const_t<T>>());
    }
  };

  template <class T>
  class Res {
   private:
    T* object_;

   public:
    explicit Res(T* object) noexcept
      : object_(object) {}

    T& get() const noexcept {
      return *object_;
    }
    T& operator*() const noexcept {
      return *object_;
    }
    T* operator->() const noexcept {
      return object_;
    }
  };

  // A frame resource, T or const T: an object of the Engine's frame side, outside the World. Only extraction and render phases
  // take it.
  template <class T>
  class FrameRes {
   private:
    T* object_;

   public:
    explicit FrameRes(T* object) noexcept
      : object_(object) {}

    T& get() const noexcept {
      return *object_;
    }
    T& operator*() const noexcept {
      return *object_;
    }
    T* operator->() const noexcept {
      return object_;
    }
  };

  // The back instance of a snapshot, which an extraction phase fills: two extractions old, so a system that fills it every
  // frame clears what it does not overwrite. Only an extraction phase takes it.
  template <class T>
  class ExtractInto {
   private:
    T* object_;

   public:
    explicit ExtractInto(T* object) noexcept
      : object_(object) {}

    T& get() const noexcept {
      return *object_;
    }
    T& operator*() const noexcept {
      return *object_;
    }
    T* operator->() const noexcept {
      return object_;
    }
  };

  // The front instance of a snapshot: what the last extraction filled, which the render phases read.
  template <class T>
  class Extracted {
   private:
    const T* object_;

   public:
    explicit Extracted(const T* object) noexcept
      : object_(object) {}

    const T& get() const noexcept {
      return *object_;
    }
    const T& operator*() const noexcept {
      return *object_;
    }
    const T* operator->() const noexcept {
      return object_;
    }
  };

  // The action state the steps launched this frame read, for a system of an extraction or a render phase. The simulation never reads it.
  class LateActions {
   private:
    const input::ActionMap* actions_;

   public:
    explicit LateActions(const input::ActionMap* actions) noexcept
      : actions_(actions) {}

    const input::ActionMap& operator*() const noexcept {
      return *actions_;
    }
    const input::ActionMap* operator->() const noexcept {
      return actions_;
    }
  };

  // Structural changes and asset leases deferred to the phase's flush.
  class Commands {
   private:
    ecs::CommandBuffer* commands_;
    std::vector<assets::LeaseChange>* leases_;
    const ecs::World* world_;
    [[maybe_unused]] const StepInfo* step_;

   public:
    Commands(ecs::CommandBuffer& commands, std::vector<assets::LeaseChange>* leases, const ecs::World& world, const StepInfo& step) noexcept
      : commands_(&commands),
        leases_(leases),
        world_(&world),
        step_(&step) {}

    ecs::Entity spawn() {
      return commands_->spawn();
    }
    template <class... Ts>
    ecs::Entity spawn(Ts&&... components) {
      const ecs::Entity entity = spawn();
      (commands_->add(entity, std::forward<Ts>(components)), ...);

      return entity;
    }
    // Deferred like add: the machine's scope tag lands at the flush, and the entity is destroyed when the machine changes state or stops.
    // The machine must be active when the system runs (OLY_ASSERT).
    void scopeTo(ecs::Entity entity, Machine machine) {
      OLY_ASSERT(step_->state(machine).index != NoStateIndex, "scopeTo e={}:{} machine=\"{}\": the machine is not active", entity.index, entity.generation, machineName(machine));
      commands_->addById(entity, machineScopeTag(machine), nullptr);
    }
    void destroy(ecs::Entity entity) {
      commands_->destroy(entity);
    }
    template <class T>
    void add(ecs::Entity entity, T&& value) {
      commands_->add(entity, std::forward<T>(value));
    }
    template <class T>
    void remove(ecs::Entity entity) {
      commands_->template remove<T>(entity);
    }
    void addById(ecs::Entity entity, ecs::ComponentId componentId, void* value) {
      commands_->addById(entity, componentId, value);
    }
    void removeById(ecs::Entity entity, ecs::ComponentId componentId) {
      commands_->removeById(entity, componentId);
    }
    // One owner lease more or less, applied at the flush after the structural changes; a count that reaches 0 frees the asset at
    // the next apply point. A stale handle stops the flush (OLY_ASSERT).
    void acquire(assets::UntypedHandle handle) {
      OLY_ASSERT(leases_ != nullptr, "acquire handle={}:{}: Commands outside an Engine's system run", handle.slot, handle.generation);
      leases_->push_back(assets::LeaseChange{handle, +1});
    }
    void release(assets::UntypedHandle handle) {
      OLY_ASSERT(leases_ != nullptr, "release handle={}:{}: Commands outside an Engine's system run", handle.slot, handle.generation);
      leases_->push_back(assets::LeaseChange{handle, -1});
    }
    template <class T>
    void acquire(assets::Handle<T> handle) {
      acquire(handle.untyped);
    }
    template <class T>
    void release(assets::Handle<T> handle) {
      release(handle.untyped);
    }
    // Reading liveness declares nothing: a system with Commands runs alone, so no spawn grows the entity store while
    // another system reads it, and the store changes otherwise only at the phase's flush.
    bool isAlive(ecs::Entity entity) const noexcept {
      return world_->isAlive(entity);
    }
  };

  // The event is dispatched in the next round of the current step.
  template <class E>
  class Events {
    static_assert(std::is_trivially_copyable_v<E>, "Events<E>: the event must be trivially copyable");

   private:
    detail::EventStaging* staging_;
    EventTypeId type_;

   public:
    Events(detail::EventStaging& staging, EventTypeId type) noexcept
      : staging_(&staging),
        type_(type) {}

    void emit(const E& event) {
      staging_->push(type_, &event, static_cast<uint32_t>(sizeof(E)));
    }
  };

  // Appends only: cancel, isPending and persist are not here, so the parameter declares nothing.
  class Tasks {
   private:
    Scheduler* scheduler_;

   public:
    explicit Tasks(Scheduler& scheduler) noexcept
      : scheduler_(&scheduler) {}

    template <class... Arguments>
    TaskHandle schedule(Arguments&&... arguments) {
      return scheduler_->schedule(std::forward<Arguments>(arguments)...);
    }
    template <class... Arguments>
    TaskHandle after(Arguments&&... arguments) {
      return scheduler_->after(std::forward<Arguments>(arguments)...);
    }
    template <class... Arguments>
    TaskHandle every(Arguments&&... arguments) {
      return scheduler_->every(std::forward<Arguments>(arguments)...);
    }
  };

  namespace detail {
    inline constexpr uint32_t MaxSystemParameters = 16;
    using SystemSlots = std::array<void*, MaxSystemParameters>;

    // The Engine's own resources (PauseRequest, ActionMap, Scheduler, AssetServer), looked up before the World's. An entry
    // with a null pointer is empty.
    struct EngineControls {
      std::array<std::pair<ecs::ResourceId, void*>, 4> entries;

      void* find(ecs::ResourceId id) const noexcept {
        for (const auto& [entryId, object] : entries) {
          if (object != nullptr && entryId == id) {
            return object;
          }
        }

        return nullptr;
      }
    };

    struct ResolveContext {
      ecs::World& world;
      ecs::detail::ResourceStore& frameResources;
      const SnapshotStore& snapshots;
      const EngineControls& controls;
      EventQueues& queues;
      Scheduler& scheduler;
      Engine& engine;
      std::string_view systemName;
      std::vector<std::string>& errors;
    };

    // What a system run sees. commands, events and leases are the system's own, which the Engine appends to the phase's in
    // dispatch order; pool is null in the frame schedule, which stays on the calling thread; blockTimings is null while timing is off.
    // timingOrigin is where the nanoseconds of a BlockTiming start.
    struct RunContext {
      ecs::World& world;
      ecs::CommandBuffer& commands;
      EventStaging& events;
      const EventQueues& queues;
      const StepInfo& step;
      const SystemInfo& system;
      core::JobPool* pool;
      ParallelScratch& scratch;
      std::vector<BlockTiming>* blockTimings;
      std::chrono::steady_clock::time_point timingOrigin;
      ecs::ChangeTicks ticks; // the system's own tick, and the tick of its last run (0 before the first)
      std::vector<assets::LeaseChange>* leases = nullptr; // null outside an Engine's run: Commands then takes no lease
      uint32_t frontBuffer = 0; // which instance of every snapshot is the front; the other one is the back
      const input::ActionMap* lateActions = nullptr;
    };

    template <class Output, class F, class EcsQuery, class... Components>
    BlockOutputs<Output> eachParallelOf(EcsQuery& query, RunContext& context, F& callback, TypeList<Components...>) {
      return runBlocks<Output>(query, context.world, context.pool, context.queues, context.commands, context.events, context.scratch, context.blockTimings, context.timingOrigin, context.ticks, [&](BlockContext<Output>& block, const ecs::RowBlock& rows) {
        RowAdapter<Output, F, Components...> adapter{callback, block};

        query.eachIn(context.ticks, rows, adapter);
      });
    }

    template <class Output, class F, class EcsQuery>
    BlockOutputs<Output> eachBlockParallelOf(EcsQuery& query, RunContext& context, F& callback) {
      return runBlocks<Output>(query, context.world, context.pool, context.queues, context.commands, context.events, context.scratch, context.blockTimings, context.timingOrigin, context.ticks, [&](BlockContext<Output>& block, const ecs::RowBlock& rows) {
        query.eachBlockIn(context.ticks, rows, [&](auto... spans) { callback(block, spans...); });
      });
    }
  }

  template <class... Ts>
  template <class Output, class F>
  BlockOutputs<Output> Query<Ts...>::eachParallel(F&& callback) {
    OLY_ASSERT(context_ != nullptr, "eachParallel: the Query does not come from a system parameter");

    return detail::eachParallelOf<Output, std::remove_reference_t<F>>(*query_, *context_, callback, typename Split::ComponentList{});
  }

  template <class... Ts>
  const ecs::ChangeTicks* Query<Ts...>::ticksOrNull() const noexcept {
    return context_ != nullptr ? &context_->ticks : nullptr;
  }

  template <class... Ts>
  void Query<Ts...>::assertNotWritten([[maybe_unused]] const char* operation) const noexcept {
    (
      [&] {
        using Component = typename detail::ReadOf<Ts>::Component;

        if constexpr (!std::is_void_v<Component>) {
          OLY_ASSERT(context_ == nullptr || !context_->scratch.isWriting(ecs::componentId<Component>()), "{}: {} type={}: the running parallel loop writes this component; its blocks read it only through the reference or span they receive", operation, core::typeName<Query<Ts...>>(), core::typeName<Component>());
        }
      }(),
      ...);
  }

  template <class... Ts>
  template <class Output, class F>
  BlockOutputs<Output> Query<Ts...>::eachBlockParallel(F&& callback)
    requires(!HasChanged)
  {
    OLY_ASSERT(context_ != nullptr, "eachBlockParallel: the Query does not come from a system parameter");

    return detail::eachBlockParallelOf<Output, std::remove_reference_t<F>>(*query_, *context_, callback);
  }

  namespace detail {
    template <class>
    inline constexpr bool AlwaysFalse = false;

    template <class T>
    void* resolveSnapshot(ResolveContext& context) {
      const ecs::ResourceId id = ecs::resourceId<T>();
      SnapshotEntry* entry = context.snapshots.find(id);

      if (entry == nullptr) {
        context.errors.push_back("system \"" + std::string(context.systemName) + "\" needs snapshot \"" + std::string(ecs::resourceName(id)) + "\", which is not added");
      }

      return entry;
    }

    // One specialization per parameter kind: declare(Access&), resolve(ResolveContext&) -> void*, fetch(void* slot, RunContext&) -> P.
    template <class P>
    struct SystemParameter {
      static_assert(AlwaysFalse<P>, "addSystem: this parameter type is not a system parameter (Query, Lookup, Res, Commands, Events, Tasks, const StepInfo&, const SystemInfo&, ecs::World&)");
    };

    template <class... Ts>
    struct SystemParameter<Query<Ts...>> {
      using Split = SplitQuery<TypeList<>, TypeList<>, Ts...>;

      template <class... Components>
      static void declareComponents(Access& access, TypeList<Components...>) {
        (declareComponent<Components>(access), ...);
      }

      template <class Component>
      static void declareComponent(Access& access) {
        if constexpr (std::is_const_v<Component>) {
          access.readComponent(ecs::componentId<Component>());
        } else {
          access.writeComponent(ecs::componentId<Component>());
        }
      }

      template <class... Components, class... Filters>
      static void* queryOf(ecs::World& world, TypeList<Components...>, TypeList<Filters...>) {
        return &world.template query<Components...>(Filters{}...);
      }

      // Changed<T> reads T's ticks while a writer of T writes them.
      template <class... Filters>
      static void declareChanged(Access& access, TypeList<Filters...>) {
        (declareChangedFilter<Filters>(access), ...);
      }

      template <class Filter>
      static void declareChangedFilter(Access& access) {
        if constexpr (IsChanged<Filter>) {
          declareChangedComponent(access, static_cast<Filter*>(nullptr));
        }
      }

      template <class T>
      static void declareChangedComponent(Access& access, ecs::Changed<T>*) {
        access.readComponent(ecs::componentId<T>());
      }

      static void declare(Access& access) {
        declareComponents(access, typename Split::ComponentList{});
        access.noteWorldParameter(core::typeName<Query<Ts...>>());
        declareChanged(access, typename Split::FilterList{});
      }
      static void* resolve(ResolveContext& context) {
        return queryOf(context.world, typename Split::ComponentList{}, typename Split::FilterList{});
      }
      static Query<Ts...> fetch(void* slot, RunContext& context) {
        return Query<Ts...>(*static_cast<typename Split::EcsQuery*>(slot), &context);
      }
    };

    template <class T>
    struct SystemParameter<Lookup<T>> {
      static void declare(Access& access) {
        access.noteWorldParameter(core::typeName<Lookup<T>>());
        if constexpr (std::is_const_v<T>) {
          access.readComponent(ecs::componentId<T>());
        } else {
          access.writeComponent(ecs::componentId<T>());
        }
      }
      static void* resolve(ResolveContext& context) {
        return &context.world;
      }
      static Lookup<T> fetch(void* slot, RunContext& context) {
        return Lookup<T>(*static_cast<ecs::World*>(slot), context.ticks, &context.scratch);
      }
    };

    template <class T>
    struct SystemParameter<Res<T>> {
      static void declare(Access& access) {
        access.noteWorldParameter(core::typeName<Res<T>>());
        if constexpr (std::is_const_v<T>) {
          access.readResource(ecs::resourceId<T>());
        } else {
          access.writeResource(ecs::resourceId<T>());
        }
      }
      static void* resolve(ResolveContext& context) {
        const ecs::ResourceId id = ecs::resourceId<T>();
        void* object = context.controls.find(id);

        if (object == nullptr) {
          object = context.world.tryResourceById(id);
        }

        if (object == nullptr) {
          context.errors.push_back("system \"" + std::string(context.systemName) + "\" needs resource \"" + std::string(ecs::resourceName(id)) + "\", which is not inserted");
        }

        return object;
      }
      static Res<T> fetch(void* slot, RunContext&) {
        return Res<T>(static_cast<T*>(slot));
      }
    };

    template <class M>
    struct SystemParameter<StateRequest<M>> {
      static void declare(Access& access) {
        access.noteWorldParameter(core::typeName<StateRequest<M>>());
        access.writeResource(ecs::resourceId<StateRequest<M>>());
      }
      static void* resolve(ResolveContext& context) {
        return &context.engine;
      }
      static StateRequest<M> fetch(void* slot, RunContext&) {
        return StateRequest<M>(*static_cast<Engine*>(slot));
      }
    };

    template <class T>
    struct SystemParameter<FrameRes<T>> {
      static void declare(Access& access) {
        access.noteFrameParameter(core::typeName<FrameRes<T>>());

        if constexpr (std::is_const_v<T>) {
          access.readResource(ecs::resourceId<FrameResourceKey<std::remove_const_t<T>>>());
        } else {
          access.writeResource(ecs::resourceId<FrameResourceKey<T>>());
        }
      }
      static void* resolve(ResolveContext& context) {
        const ecs::ResourceId id = ecs::resourceId<T>();
        void* object = context.frameResources.find(id);

        if (object == nullptr) {
          context.errors.push_back("system \"" + std::string(context.systemName) + "\" needs frame resource \"" + std::string(ecs::resourceName(id)) + "\", which is not inserted");
        }

        return object;
      }
      static FrameRes<T> fetch(void* slot, RunContext&) {
        return FrameRes<T>(static_cast<T*>(slot));
      }
    };

    template <class T>
    struct SystemParameter<ExtractInto<T>> {
      static void declare(Access& access) {
        access.noteFrameParameter(core::typeName<ExtractInto<T>>());
        access.noteBackSnapshotParameter(core::typeName<ExtractInto<T>>());
        access.writeResource(ecs::resourceId<SnapshotBack<T>>());
      }
      static void* resolve(ResolveContext& context) {
        return resolveSnapshot<T>(context);
      }
      static ExtractInto<T> fetch(void* slot, RunContext& context) {
        return ExtractInto<T>(static_cast<T*>(static_cast<SnapshotEntry*>(slot)->instances[1 - context.frontBuffer]));
      }
    };

    template <class T>
    struct SystemParameter<Extracted<T>> {
      static void declare(Access& access) {
        access.noteFrameParameter(core::typeName<Extracted<T>>());
        access.readResource(ecs::resourceId<SnapshotFront<T>>());
      }
      static void* resolve(ResolveContext& context) {
        return resolveSnapshot<T>(context);
      }
      static Extracted<T> fetch(void* slot, RunContext& context) {
        return Extracted<T>(static_cast<const T*>(static_cast<SnapshotEntry*>(slot)->instances[context.frontBuffer]));
      }
    };

    template <>
    struct SystemParameter<Commands> {
      static void declare(Access& access) {
        access.noteWorldParameter(core::typeName<Commands>());
        access.allocates = true;
      }
      static void* resolve(ResolveContext&) {
        return nullptr;
      }
      static Commands fetch(void*, RunContext& context) {
        return Commands(context.commands, context.leases, context.world, context.step);
      }
    };

    template <class E>
    struct SystemParameter<Events<E>> {
      static void declare(Access& access) {
        access.noteWorldParameter(core::typeName<Events<E>>());
      }
      static void* resolve(ResolveContext& context) {
        const EventTypeId type = context.queues.typeOf(eventKey<E>());

        if (type == InvalidEventType) {
          context.errors.push_back("system \"" + std::string(context.systemName) + "\" emits event \"" + std::string(core::typeName<E>()) + "\", which is not declared");
        }

        return reinterpret_cast<void*>(static_cast<uintptr_t>(type));
      }
      static Events<E> fetch(void* slot, RunContext& context) {
        return Events<E>(context.events, static_cast<EventTypeId>(reinterpret_cast<uintptr_t>(slot)));
      }
    };

    template <>
    struct SystemParameter<Tasks> {
      static void declare(Access& access) {
        access.noteWorldParameter(core::typeName<Tasks>());
        access.allocates = true;
      }
      static void* resolve(ResolveContext& context) {
        return &context.scheduler;
      }
      static Tasks fetch(void* slot, RunContext&) {
        return Tasks(*static_cast<Scheduler*>(slot));
      }
    };

    template <>
    struct SystemParameter<LateActions> {
      static void declare(Access& access) {
        access.noteFrameParameter(core::typeName<LateActions>());
      }
      static void* resolve(ResolveContext&) {
        return nullptr;
      }
      static LateActions fetch(void*, RunContext& context) {
        return LateActions(context.lateActions);
      }
    };

    template <>
    struct SystemParameter<const StepInfo&> {
      static void declare(Access&) {}
      static void* resolve(ResolveContext&) {
        return nullptr;
      }
      static const StepInfo& fetch(void*, RunContext& context) {
        return context.step;
      }
    };

    template <>
    struct SystemParameter<const SystemInfo&> {
      static void declare(Access&) {}
      static void* resolve(ResolveContext&) {
        return nullptr;
      }
      static const SystemInfo& fetch(void*, RunContext& context) {
        return context.system;
      }
    };

    template <>
    struct SystemParameter<ecs::World&> {
      static void declare(Access& access) {
        access.noteWorldParameter(core::typeName<ecs::World&>());
        access.exclusive = true;
      }
      static void* resolve(ResolveContext& context) {
        return &context.world;
      }
      static ecs::World& fetch(void* slot, RunContext&) {
        return *static_cast<ecs::World*>(slot);
      }
    };
  }
}
