#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <expected>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "oly/app/controls.hpp"
#include "oly/app/detail/event_queues.hpp"
#include "oly/app/detail/schedule_graph.hpp"
#include "oly/app/detail/simulation_thread.hpp"
#include "oly/app/detail/snapshot_store.hpp"
#include "oly/app/event.hpp"
#include "oly/app/frame_record.hpp"
#include "oly/app/frame_service.hpp"
#include "oly/app/handler.hpp"
#include "oly/app/host_devices.hpp"
#include "oly/app/order.hpp"
#include "oly/app/phase.hpp"
#include "oly/app/plugin.hpp"
#include "oly/app/save.hpp"
#include "oly/app/scheduler.hpp"
#include "oly/app/service.hpp"
#include "oly/app/state.hpp"
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/app/timing.hpp"
#include "oly/assets/lease.hpp"
#include "oly/assets/server.hpp"
#include "oly/core/assert.hpp"
#include "oly/core/identity.hpp"
#include "oly/core/job_pool.hpp"
#include "oly/core/reflection.hpp"
#include "oly/core/stable_id.hpp"
#include "oly/core/type_name.hpp"
#include "oly/ecs/world.hpp"
#include "oly/input/action_map.hpp"
#include "oly/input/input_queue.hpp"

namespace oly::app {

  namespace detail {

    class SaveReader;
    struct PhaseRuns;

  }

  struct EngineConfig {
    double fixedHz = 60.0;
    uint32_t maxStepsPerFrame = 5;
    uint32_t maxEventRounds = 16;
    // Threads that run the systems of a phase side by side, the calling one included; 0 is the machine's cores. The result never depends on it.
    uint32_t threadCount = 1;
    // Fixed steps an archetype stays empty before the World removes it; 0 never removes.
    uint32_t archetypeIdleCollections = 60;
    // Threads that read and decode assets, outside the systems' threads; 0 loads inside the apply point. A web build without
    // threads always uses 0. Threads start on the first load.
    uint32_t assetLoaderThreads = 1;
    // The apply point of step N + 1 waits for every load requested up to the end of step N: replay and tests.
    bool deterministicAssets = false;
    // How often hot reload polls the files of loaded assets; 0 turns it off.
    uint32_t assetPollMilliseconds = 250;
    // The folder the "file" asset source reads under, on native builds.
    std::string assetRoot = "assets";
    // Runs the fixed steps of a frame on a simulation thread while that frame's render phases run: one frame of latency, and a
    // caller reads its World between two frames only after Engine::waitForSimulation.
    bool pipelined = false;
    // The initial DisplaySettings, inserted as a frame resource when the Engine is constructed.
    DisplaySettings display = {};
  };

  class Engine {
   private:
    // Floating-point error in the accumulator must neither lose nor duplicate a step.
    static constexpr double StepTolerance = 1e-9;

    friend class PhaseBuilder;
    friend class SetBuilder;
    friend class SystemBuilder;

    enum class KeyKind : uint8_t { Phase,
                                   Set };

    struct PhaseEntry {
      ScheduleKey key;
      std::string name;
      ScheduleKind schedule;
      bool declared; // false while the phase is only named by a constraint or a system
    };

    struct SystemEntry {
      std::string name;
      SystemId id;
      ScheduleKey phaseKey;
      const SystemDescriptor* descriptor;
      detail::SystemSlots slots;
      SystemInfo info; // filled when registration closes, once the names stop moving
      std::vector<ScheduleKey> sets;
      bool whilePaused;
      std::vector<detail::StateCondition> conditions;
      bool runsAlone = false; // filled when registration closes: the system declares `allocates` or `exclusive`
      ecs::Tick lastRunTick = 0; // the tick of the system's last run, 0 until it runs; a system that did not run keeps it
      std::array<ecs::Tick, 2> lastRunTickByBuffer{0, 0}; // an extraction system's last run into each instance of the snapshots
    };

    struct PhaseRun;

    struct HandlerEntry {
      HandlerFunction function;
      void* userData;
      std::string name;
      HandlerId id;
      std::vector<detail::StateCondition> conditions;
    };

    ecs::World& world_;
    EngineConfig config_;
    double fixedDeltaTime_;
    core::JobPool pool_;

    std::vector<PhaseEntry> phases_; // [PhaseId], declaration order, the built-in phases first
    std::vector<std::pair<ScheduleKey, ScheduleKey>> phaseConstraints_; // (first, second)
    std::vector<std::pair<ScheduleKey, KeyKind>> keyKinds_;
    std::vector<SystemEntry> systems_; // [SystemId]
    std::vector<detail::OrderConstraint> constraints_;
    bool registrationClosed_ = false; // set by the first frame call, which builds the schedule below
    std::string registrationError_; // one line per problem; while it holds text, registration never closes and every frame fails
    std::vector<uint32_t> fixedStepPhases_; // run order
    std::vector<uint32_t> framePhases_;
    std::vector<uint32_t> rebuildPhases_;
    std::vector<uint32_t> extractionPhases_;
    std::vector<std::vector<SystemId>> dispatch_; // [PhaseId], dispatch order
    std::vector<std::pair<SystemId, SystemId>> exemptPairs_; // the pairs only their states keep apart, set when registration closes
    bool restrictionsChanged_ = false;
    ecs::CommandBuffer commands_;
    // Each system records into its own buffer and staging; the phase appends them to commands_ and queues_ in dispatch order.
    std::vector<ecs::CommandBuffer> systemCommands_; // [SystemId], built when registration closes
    std::vector<detail::EventStaging> systemEvents_; // [SystemId]
    std::vector<std::vector<assets::LeaseChange>> systemLeases_; // [SystemId]
    std::vector<assets::LeaseChange> leases_; // the phase's, in dispatch order, handed to the asset server at the flush
    std::vector<detail::ParallelScratch> systemScratch_; // [SystemId]
    std::unique_ptr<detail::PhaseRuns> runs_; // the segments of each phase, built when registration closes

    detail::EventQueues queues_;
    std::vector<std::vector<HandlerEntry>> handlers_; // [EventTypeId]
    std::vector<std::pair<EventTypeId, uint32_t>> handlerLocations_; // [HandlerId]: (type, position in the type)
    uint32_t eventRoundsThisStep_ = 0;

    input::ActionMap actions_;
    input::InputQueue hostInput_;
    input::ActionMap lateActions_; // the action state the steps launched this frame read; a render or extraction system reads it as LateActions
    Scheduler scheduler_{*this};
    PauseRequest pauseRequest_;
    detail::EngineControls controls_{}; // the Engine's own resources, looked up before the World's

    struct StateHookEntry {
      StateHookFunction function;
      void* userData;
      std::string name;
      StateHookId id;
    };

    // Hooks are by state index of the machine; children by the state index of the parent they are bound under.
    struct MachineEntry {
      bool declared = false;
      uint32_t stateCount = 0;
      std::vector<std::vector<StateHookEntry>> enterHooks;
      std::vector<std::vector<StateHookEntry>> exitHooks;
      std::vector<State> bindings; // (parent machine, state) this machine is bound under, in call order
      std::vector<std::vector<MachineId>> children; // [state index of this machine]
      bool root = true; // set when registration closes
    };

    std::vector<MachineEntry> machines_; // [MachineId]
    std::vector<MachineId> declaredMachines_; // declaration order
    std::vector<MachineId> machineOrder_; // tree order, a parent before its children, built when registration closes
    std::vector<uint32_t> requestedStates_; // [MachineId]: NoStateIndex when none
    std::vector<uint32_t> appliedRequests_; // [MachineId]: the requests taken at stage 5
    detail::MachineStates machineStates_;
    // What a render phase reads, copied at the synchronization point, after the swap: a render system never reaches the Engine's own state.
    StepInfo renderStep_{0.0, 0.0f, 0.0f, false, nullptr};
    detail::MachineStates renderMachineStates_;
    StateHookId stateHookCount_ = 0;
    std::vector<ecs::QueryById*> scopedQueries_; // [MachineId], created on the first cleanup of each machine: creating them in the constructor would change the World's query count
    std::vector<ecs::Entity> scopedEntities_;

    double accumulator_ = 0.0;
    double lastTime_ = 0.0;
    bool hasLastTime_ = false;
    uint64_t steps_ = 0;
    double interpolation_ = 0.0;
    // Pipelined: the interpolation of the latest launch. The next frame extracts, renders and launches its steps with it, as the
    // sequential mode gives each frame's steps the interpolation of the frame before.
    double launchInterpolation_ = 0.0;

    // The functions of saveResource<T> with T erased.
    struct CppResourceEntry {
      std::string name;
      core::StableId stableId;
      ecs::ResourceId resource;
      std::function<void(const void* resource, std::vector<std::byte>& bytes)> write;
      std::function<std::expected<std::shared_ptr<void>, std::string>(std::span<const std::byte> bytes)> read; // the T it made
      void (*assign)(void* resource, void* value); // moves the T that read made into the resource of the World
    };

    struct ReadCppResource {
      const CppResourceEntry* entry;
      std::shared_ptr<void> value;
    };

    std::vector<CppResourceEntry> cppResources_; // registration order

    std::span<const core::TypeDescriptor> reflection_;
    bool reflectionDeclared_ = false;
    bool restored_ = false;

    // Declared before plugins_, like services_: a plugin's destructor may still reach a frame resource.
    ecs::detail::ResourceStore frameResources_;
    detail::SnapshotStore snapshots_;
    uint32_t front_ = 0; // the index of the front instance of every snapshot; the back one is 1 - front_
    // Declared after frameResources_ and before plugins_: the plugins are destroyed first, then the frame services in reverse resolution
    // order (a GpuDevice before the HostWindow its factory read), then the frame resources the factories inserted.
    detail::FrameServiceRegistry frameServices_;
    GpuDevice* gpuDevice_ = nullptr; // the chosen device, set when registration closes; null when the role has no provider
    DisplaySettings* display_ = nullptr;
    std::optional<bool> passedVsync_; // the DisplaySettings::vsync last passed to gpuDevice_; empty before the first frame
    // Declared before plugins_: the plugins are destroyed first and may still reach a service.
    detail::ServiceRegistry services_;
    std::vector<std::pair<PluginKey, std::unique_ptr<Plugin>>> plugins_; // install order
    // Declared after services_, whose asset source its loader threads read, and reset in ~Engine before the plugins, so the
    // threads are joined before a plugin or a source dies.
    std::unique_ptr<assets::AssetServer> assets_;

    // Slot i is the i-th system in dispatch order; each runPhase overwrites the slots of its phase in place.
    std::vector<SystemTiming> systemTimings_;
    std::vector<uint32_t> firstTimingSlot_; // [PhaseId]
    std::vector<uint32_t> flushSlot_; // [PhaseId]
    std::vector<FlushTiming> flushTimings_;
    bool timingEnabled_ = false;
    std::chrono::steady_clock::time_point timingOrigin_; // the setTimingEnabled(true) call
    std::vector<std::vector<BlockTiming>> systemBlockTimings_; // [SystemId], while timing is on

    bool pausedThisStep_ = false;
    // Set while the frame thread runs a frame, or after an exception interrupted one. Read by the asserts of both threads.
    std::atomic<bool> inFrame_{false};
    // Set from the launch of the steps until the simulation thread finishes them.
    std::atomic<bool> stepsRunning_{false};
    uint32_t launchedSteps_ = 0;
    uint64_t stepsStartNanoseconds_ = 0; // written by the simulation thread, read after the join
    uint64_t stepsEndNanoseconds_ = 0;
    // One finished and readable for a whole frame, one the frame thread writes, one the simulation thread fills with the pipeline on.
    std::array<FrameRecord, 3> frameRecords_;
    FrameRecord emptyFrameRecord_;
    uint32_t finishedRecord_ = 0;
    uint32_t writingRecord_ = 1;
    uint32_t launchedRecord_ = 2;
    bool recordFinished_ = false;
    // What the accessors return with the pipeline on: the simulation thread writes the live vectors above while a caller reads.
    std::vector<SystemTiming> publishedSystemTimings_;
    std::vector<FlushTiming> publishedFlushTimings_;
    std::vector<std::vector<BlockTiming>> publishedBlockTimings_;
    bool started_ = false; // set by the first frame call
    bool hidden_ = false;
    mutable std::exception_ptr simulationError_; // an exception the steps threw, kept for the next frame
    // Declared last: destroyed first, after ~Engine joined it.
    mutable detail::SimulationThread simulation_;

   public:
    // Two Engines over the same World share the scope tag: a state change in one destroys the scoped entities of the other.
    explicit Engine(ecs::World& world, EngineConfig config = {});
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    // Joins the asset loader threads, then destroys the plugins in reverse install order, while the World and the registrations
    // still exist.
    ~Engine();

    ecs::World& world() noexcept {
      waitForSimulation();
      return world_;
    }

    // Returns when no fixed step is running; at once on the simulation thread and when none was launched. It never throws: an
    // exception the steps threw stays for the next frame.
    void waitForSimulation() const noexcept {
      if (config_.pipelined) {
        joinSimulation();
      }
    }

    // Outside systems, only on the thread that calls frame and never while a phase runs: load, acquire and release are not
    // synchronized. The first load resolves the "assets::AssetSource" role, as the first frame does.
    auto& assets(this auto& self) noexcept {
      self.waitForSimulation();
      return std::forward_like<decltype(self)>(*self.assets_);
    }

    // The frame side: objects outside the World that only extraction and render phases reach, as FrameRes<T>. Before the first frame
    // or between frames, on the thread that calls frame; never saved and never hashed.
    template <class T>
    T& insertFrameResource(T value) {
      static_assert(!std::is_const_v<T> && !std::is_reference_v<T>, "insertFrameResource: the type must not be const or a reference");

      const ecs::ResourceId id = ecs::resourceId<T>();
      [[maybe_unused]] constexpr std::string_view typeName = oly::core::typeName<T>();

      OLY_ASSERT(!inFrame_ && !onSimulationSide(), "insertFrameResource: frame resource \"{}\" inserted during frame", typeName);
      OLY_ASSERT(frameResources_.find(id) == nullptr, "insertFrameResource: frame resource \"{}\" already inserted", typeName);

      std::unique_ptr<T> object = std::make_unique<T>(std::move(value));

      if (frameResources_.adopt(id, object.get(), [](void* pointer) noexcept { delete static_cast<T*>(pointer); })) {
        return *object.release();
      }

      return *static_cast<T*>(frameResources_.find(id));
    }
    template <class T>
    T* tryFrameResource() noexcept {
      return static_cast<T*>(frameResources_.find(ecs::resourceId<T>()));
    }
    template <class T>
    T& frameResource() {
      T* found = tryFrameResource<T>();
      [[maybe_unused]] constexpr std::string_view typeName = oly::core::typeName<T>();

      OLY_ASSERT(found != nullptr, "frameResource: frame resource \"{}\" not inserted", typeName);

      return *found;
    }

    // Two default-constructed instances of T, the front one that render phases read as Extracted<T> and the back one that an
    // extraction phase fills as ExtractInto<T>; they swap after the extraction phases of each frame.
    template <class T>
    void addSnapshot() {
      static_assert(std::is_default_constructible_v<T>, "addSnapshot: the snapshot type must be default constructible");
      static_assert(!std::is_const_v<T> && !std::is_reference_v<T>, "addSnapshot: the type must not be const or a reference");

      [[maybe_unused]] constexpr std::string_view typeName = oly::core::typeName<T>();

      OLY_ASSERT(!registrationClosed_, "addSnapshot: snapshot \"{}\" added after the first frame", typeName);

      [[maybe_unused]] const bool added = snapshots_.add<T>(ecs::resourceId<T>());

      OLY_ASSERT(added, "addSnapshot: snapshot \"{}\" already added", typeName);
    }

    // The resolved EngineConfig::threadCount: never 0.
    uint32_t threadCount() const noexcept {
      return pool_.threadCount();
    }

    // The generated declareSchema calls it. The Engine keeps the span, not a copy: the table must outlive the Engine.
    void declareReflection(std::span<const core::TypeDescriptor> table);
    // Empty until declared.
    std::span<const core::TypeDescriptor> reflection() const noexcept {
      return reflection_;
    }

    // For a C++ resource the schema cannot describe, such as a list of variable length. `read` runs before anything is written, so
    // its error refuses the save and changes nothing. Its bytes come from a file: check them before use.
    template <class T>
    void saveResource(std::string_view qualifiedName, void (*write)(const T& resource, std::vector<std::byte>& bytes), std::expected<T, std::string> (*read)(std::span<const std::byte> bytes)) {
      static_assert(!core::HasIdentity<T>, "saveResource: a resource of the schema is saved without it");

      addCppResource(CppResourceEntry{
        std::string(qualifiedName),
        core::stableIdOf(qualifiedName),
        ecs::resourceId<T>(),
        [write](const void* resource, std::vector<std::byte>& bytes) { write(*static_cast<const T*>(resource), bytes); },
        [read](std::span<const std::byte> bytes) -> std::expected<std::shared_ptr<void>, std::string> {
          return read(bytes).transform([](T&& value) { return std::shared_ptr<void>(std::make_shared<T>(std::move(value))); });
        },
        [](void* resource, void* value) { *static_cast<T*>(resource) = std::move(*static_cast<T*>(value)); }});
    }

    // The entities, the resources the schema declares, the clock, the active machines and the C++ resources given to saveResource.
    // Any other C++ resource is not saved, with no error.
    std::vector<std::byte> save() const;
    // A save this build cannot read is a refusal in the report, never an assert, and changes nothing. The machines the save holds are
    // set without running a hook; the first frame runs the rebuild phase, then starts the machines it lacks.
    LoadReport restore(std::span<const std::byte> bytes);

    // Plugins installed earlier are reachable from install through plugin<Q>().
    template <class P>
    P& installPlugin() {
      static_assert(std::is_base_of_v<Plugin, P>, "installPlugin: the plugin must derive from oly::app::Plugin");
      static_assert(std::is_default_constructible_v<P>, "installPlugin: the plugin must be default constructible");

      assertInstallable<P>();

      return static_cast<P&>(addPlugin(pluginKey<P>(), std::make_unique<P>()));
    }
    // The plugin reads its Config once, here.
    template <class P>
      requires HasPluginConfig<P>
    P& installPlugin(typename P::Config config) {
      static_assert(std::is_base_of_v<Plugin, P>, "installPlugin: the plugin must derive from oly::app::Plugin");

      assertInstallable<P>();

      return static_cast<P&>(addPlugin(pluginKey<P>(), std::make_unique<P>(std::move(config))));
    }
    template <class P>
    P& plugin() {
      Plugin* found = findPlugin(pluginKey<P>());
      [[maybe_unused]] constexpr std::string_view typeName = oly::core::typeName<P>();

      OLY_ASSERT(found != nullptr, "plugin: plugin \"{}\" not installed", typeName);

      return static_cast<P&>(*found);
    }

    // A provider is a named implementation of a role, a class that others use through its interface. A plugin calls it in install.
    template <class Role>
    void provideService(std::string_view provider, std::unique_ptr<Role> implementation) {
      detail::ServiceRole& role = services_.role(serviceKey<Role>(), oly::core::typeName<Role>(), &detail::resolveRole<Role>);

      services_.provide(role, provider, implementation.release(), [](void* object) { delete static_cast<Role*>(object); });
    }
    // The game's choice among the providers of the role, whatever the order of the plugins' install.
    template <class Role>
    void chooseService(std::string_view provider) {
      detail::ServiceRole& role = services_.role(serviceKey<Role>(), oly::core::typeName<Role>(), &detail::resolveRole<Role>);

      services_.choose(role, provider);
    }
    // Resolves the role on the first call and inserts Service<Role> as a World resource; nullptr, and no resource, when the role has no
    // provider. Outside systems only, on the thread that calls frame and never while a phase runs: it is not synchronized.
    template <class Role>
    Role* service() {
      waitForSimulation();

      detail::ServiceRole& role = services_.role(serviceKey<Role>(), oly::core::typeName<Role>(), &detail::resolveRole<Role>);

      if (!role.resolved) {
        role.resolver(role, world_);
      }

      return static_cast<Role*>(role.implementation);
    }

    // A frame service is a role whose chosen provider lives on the frame side: the World never sees it. Only the chosen provider's
    // `factory` runs. A plugin or the host calls it, on the thread that calls frame.
    template <class Role, class Provider>
    void provideFrameService(std::string_view provider, FrameServiceFactory<Provider> factory) {
      static_assert(std::is_base_of_v<Role, Provider>, "provideFrameService: the provider must derive from the role");
      OLY_ASSERT(!onSimulationSide(), "provideFrameService: role \"{}\" provided on the simulation thread", oly::core::typeName<Role>());

      detail::FrameServiceRole& role = frameServices_.role(serviceKey<Role>(), oly::core::typeName<Role>());

      frameServices_.provide(role, provider, [this, factory = std::move(factory)](detail::FrameServiceRole& resolving) {
        std::unique_ptr<Provider> object = factory(*this);

        if (object == nullptr) {
          return;
        }

        [[maybe_unused]] constexpr std::string_view roleName = oly::core::typeName<Role>();
        [[maybe_unused]] constexpr std::string_view providerName = oly::core::typeName<Provider>();
        Provider* provided = object.get();
        [[maybe_unused]] const bool adopted = frameResources_.adopt(ecs::resourceId<Provider>(), provided, [](void*) noexcept {});

        OLY_ASSERT(adopted, "frameService: role \"{}\" provider type \"{}\" already inserted as a frame resource", roleName, providerName);

        std::unique_ptr<FrameService<Role>> service = std::make_unique<FrameService<Role>>(FrameService<Role>{provided, resolving.resolvedProvider});

        if (frameResources_.adopt(ecs::resourceId<FrameService<Role>>(), service.get(), [](void* pointer) noexcept { delete static_cast<FrameService<Role>*>(pointer); })) {
          static_cast<void>(service.release());
        }

        frameServices_.own(object.release(), [](void* pointer) { delete static_cast<Provider*>(pointer); });
        resolving.implementation = static_cast<Role*>(provided);
      });
    }
    template <class Role>
    void chooseFrameService(std::string_view provider) {
      OLY_ASSERT(!onSimulationSide(), "chooseFrameService: role \"{}\" chosen on the simulation thread", oly::core::typeName<Role>());

      detail::FrameServiceRole& role = frameServices_.role(serviceKey<Role>(), oly::core::typeName<Role>());

      frameServices_.choose(role, provider);
    }
    // Resolves the role on the first call: runs the chosen factory, which may call it for another role, and inserts FrameService<Role> and the
    // provider under its own type as frame resources. nullptr when the role has no provider or the chosen factory returned null.
    template <class Role>
    Role* frameService() {
      OLY_ASSERT(!onSimulationSide(), "frameService: role \"{}\" asked on the simulation thread", oly::core::typeName<Role>());

      detail::FrameServiceRole& role = frameServices_.role(serviceKey<Role>(), oly::core::typeName<Role>());

      if (!role.resolved) {
        frameServices_.resolve(role);
      }

      return static_cast<Role*>(role.implementation);
    }

    // In the fixed-step phases, a whilePaused system runs only in paused steps and the others only in unpaused ones.
    void setWhilePaused(SystemId system, bool whilePaused);

    // Registration closes on the first frame call, which builds the schedule, runs the rebuild phases and then starts the root machines.
    bool registrationClosed() const noexcept {
      return registrationClosed_;
    }
    template <class P, class Schedule>
    PhaseBuilder addPhase(Schedule) {
      static_assert(std::is_same_v<Schedule, FixedStep> || std::is_same_v<Schedule, Frame> || std::is_same_v<Schedule, Rebuild> || std::is_same_v<Schedule, Extraction>, "addPhase: the schedule is FixedStep, Frame, Rebuild or Extraction");

      if constexpr (std::is_same_v<Schedule, FixedStep>) {
        return declarePhase(scheduleKey<P>(), ScheduleKind::FixedStep);
      } else if constexpr (std::is_same_v<Schedule, Frame>) {
        return declarePhase(scheduleKey<P>(), ScheduleKind::Frame);
      } else if constexpr (std::is_same_v<Schedule, Rebuild>) {
        return declarePhase(scheduleKey<P>(), ScheduleKind::Rebuild);
      } else {
        return declarePhase(scheduleKey<P>(), ScheduleKind::Extraction);
      }
    }
    // Constraints on a phase declared now or later by a plugin.
    template <class P>
    PhaseBuilder phase() {
      return referPhase(scheduleKey<P>());
    }
    template <class S>
    SetBuilder set() {
      return declareSet(scheduleKey<S>());
    }
    // Function is a function pointer whose parameters declare what the system reads and writes. The name is unique per Engine
    // and breaks ties in the dispatch order.
    template <auto Function, class P>
    SystemBuilder addSystem(P, std::string_view name) {
      return addSystem(scheduleKey<P>(), name, systemDescriptor<Function>());
    }
    SystemBuilder addSystem(ScheduleKey phase, std::string_view name, const SystemDescriptor& descriptor);
    void orderSystems(SystemId first, SystemId second);
    template <class P>
    PhaseId phaseId() const {
      return declaredPhaseId(scheduleKey<P>());
    }
    std::string_view phaseName(PhaseId phase) const {
      return phases_[phase].name;
    }

    // Declaration order is the dispatch order of the types. The name appears in the error messages.
    template <class T>
    EventTypeId declareEvent(std::string_view name = oly::core::typeName<T>()) {
      static_assert(std::is_trivially_copyable_v<T>, "declareEvent: the event must be trivially copyable");
      static_assert(alignof(T) <= __STDCPP_DEFAULT_NEW_ALIGNMENT__, "declareEvent: event alignment larger than the queue's");

      return declareEventType(eventKey<T>(), name, static_cast<uint32_t>(sizeof(T)));
    }
    // InvalidEventType if the type was not declared in this Engine.
    EventTypeId eventTypeOf(EventKey key) const noexcept {
      return queues_.typeOf(key);
    }
    uint32_t eventTypeCount() const noexcept {
      return queues_.typeCount();
    }

    // Handlers of the same type run in registration order, once per round, with the whole batch.
    template <class T>
    HandlerId on(std::string_view name, HandlerFunction function, void* userData = nullptr) {
      const EventTypeId type = eventTypeOf(eventKey<T>());
      [[maybe_unused]] constexpr std::string_view typeName = oly::core::typeName<T>();

      OLY_ASSERT(type != InvalidEventType, "on: handler \"{}\" for event \"{}\" not declared", name, typeName);

      return onById(type, name, function, userData);
    }
    HandlerId onById(EventTypeId type, std::string_view name, HandlerFunction function, void* userData = nullptr);

    // Valid inside and outside frame; outside, the event is dispatched in the next fixed step.
    template <class T>
    void emit(const T& event) {
      waitForSimulation();

      const EventTypeId type = eventTypeOf(eventKey<T>());
      [[maybe_unused]] constexpr std::string_view typeName = oly::core::typeName<T>();

      OLY_ASSERT(type != InvalidEventType, "emit: event \"{}\" not declared", typeName);

      emitById(type, &event);
    }
    void emitById(EventTypeId type, const void* event);

    // Whole steps beyond maxStepsPerFrame are discarded. The first frame only records the time, and so does the one after a frame that an
    // exception interrupted, which also discards the pending commands, events and state requests, even those made after the exception;
    // scheduled tasks stay.
    // With asserts off, a registration with a problem makes this call and every later one throw std::runtime_error with the
    // text of the OLY_ASSERT, before anything runs: destroy the Engine. A restriction change that lets two unordered systems
    // conflict throws the same way, before any system, but only until the restriction is corrected.
    void frame(double nowSeconds);
    // While hidden, frame does nothing; on showing, the next frame only records the time. Does not touch the game pause.
    // Hiding releases all buttons (the player may release them while the tab is out of focus).
    void setHidden(bool hidden);

    void declareAction(input::ActionId action) {
      waitForSimulation();

      actions_.declare(action);
    }
    // Declarations are locked during frame; bindings and direct input are not. A host feeds hostInput instead, so its events
    // overlap the running steps.
    auto& actions(this auto& self) noexcept {
      self.waitForSimulation();
      return self.actions_;
    }

    // Recorded on the calling thread and replayed into actions() at the start of the next frame: each step of a frame reads the same
    // input with the pipeline on or off. It never waits.
    input::InputQueue& hostInput() noexcept {
      return hostInput_;
    }

    void declareMachine(Machine machine);
    uint32_t machineCount() const noexcept {
      return static_cast<uint32_t>(declaredMachines_.size());
    }
    // The child exists only while the parent machine is in parentState. A machine may be bound under several states of one
    // parent; a second parent or a cycle stops the first frame.
    void bindSubMachine(Machine child, State parentState);
    // Valid inside and outside frame; the last request before stage 5 wins and the change happens there, paused or not.
    // A request made in a state hook takes effect in the next step.
    void requestState(State state);
    // index NoStateIndex while the machine is not active. Only changes in stage 5.
    State state(Machine machine) const;
    // For scopeTo: `operation` prefixes the assert message.
    ecs::ComponentId scopeTagOf(const char* operation, Machine machine) const;
    // On a change, the onExit hooks of the leaving state run, then the scope cleanup and the onEnter hooks of the entering one, each group in
    // registration order. A hook may emit events, schedule tasks and make direct structural changes, but not register anything.
    StateHookId onEnter(State state, std::string_view name, StateHookFunction function, void* userData = nullptr);
    StateHookId onExit(State state, std::string_view name, StateHookFunction function, void* userData = nullptr);
    // Restricts the system or handler to the given states, in all phases, including render; an empty list or mask
    // removes the restriction. With no active state, restricted ones do not run. Two systems with no order that only their
    // states kept apart are checked again by the next frame, which fails while they may run in one state.
    void setSystemStates(SystemId system, std::initializer_list<State> states);
    void setSystemStateMask(SystemId system, Machine machine, StateMask mask);
    void setHandlerStates(HandlerId handler, std::initializer_list<State> states);
    void setHandlerStateMask(HandlerId handler, Machine machine, StateMask mask);

    // Valid inside and outside frame; tasks survive exception recovery.
    auto& schedule(this auto& self) noexcept {
      self.waitForSimulation();
      return self.scheduler_;
    }

    // Requests in the middle of a step take effect from the next fixed step on.
    void pause() noexcept {
      waitForSimulation();
      pauseRequest_.pause();
    }
    void resume() noexcept {
      waitForSimulation();
      pauseRequest_.resume();
    }
    bool paused() const noexcept {
      waitForSimulation();
      return pauseRequest_.requested();
    }

    // Inside a system, it is the start of the current step; it does not advance in paused steps.
    double time() const noexcept {
      waitForSimulation();
      return static_cast<double>(steps_) * fixedDeltaTime_;
    }
    double fixedDeltaTime() const noexcept {
      return fixedDeltaTime_;
    }
    // EngineConfig::maxStepsPerFrame: a frame runs at most this many fixed steps and discards the time left.
    uint32_t maxStepsPerFrame() const noexcept {
      return config_.maxStepsPerFrame;
    }
    double interpolation() const noexcept {
      return interpolation_;
    }
    bool inFrame() const noexcept {
      return inFrame_ || stepsRunning_;
    }

    // Times every system that runs and the flush that ends each phase, but not the event handlers or the scheduled tasks. Off, a frame
    // pays one branch per phase. The clock is std::chrono::steady_clock.
    void setTimingEnabled(bool enabled);
    bool timingEnabled() const noexcept {
      return timingEnabled_;
    }
    bool pipelined() const noexcept {
      return config_.pipelined;
    }
    // The record of the last frame that returned with timing on; empty before it and while timing is off. The reference is to
    // that frame's record until the next frame returns: a caller does not keep it across frames.
    const FrameRecord& lastFrameRecord() const noexcept {
      return recordFinished_ ? frameRecords_[finishedRecord_] : emptyFrameRecord_;
    }
    // One entry per registered system, in dispatch order. The fixed-step entries hold the last fixed step, which may be of an earlier frame.
    // Empty while timing is off and until registration closes. The span, and the names in it, stay valid until the next setTimingEnabled.
    std::span<const SystemTiming> systemTimings() const noexcept {
      return config_.pipelined ? std::span<const SystemTiming>(publishedSystemTimings_) : std::span<const SystemTiming>(systemTimings_);
    }
    // One entry per phase, in the same order, while timing is on and registration is closed; empty otherwise. Same validity as
    // systemTimings.
    std::span<const FlushTiming> flushTimings() const noexcept {
      return config_.pipelined ? std::span<const FlushTiming>(publishedFlushTimings_) : std::span<const FlushTiming>(flushTimings_);
    }
    // The bounds of the last frame; zeros while timing is off.
    const FrameTiming& frameTiming() const noexcept {
      return lastFrameRecord().frame();
    }
    // The records of the system's last run, one per thread that took blocks of its parallel queries; empty while timing is off, for
    // a system with no parallel query, and for one that did not run. Same validity as systemTimings.
    std::span<const BlockTiming> blockTimings(SystemId system) const;

   private:
    template <class P>
    void assertInstallable() {
      [[maybe_unused]] constexpr std::string_view typeName = oly::core::typeName<P>();

      OLY_ASSERT(!inFrame() && !started_, "installPlugin: plugin \"{}\" installed after the first frame call", typeName);
      OLY_ASSERT(findPlugin(pluginKey<P>()) == nullptr, "installPlugin: plugin \"{}\" already installed", typeName);
    }

    EventTypeId declareEventType(EventKey key, std::string_view name, uint32_t size);
    SystemEntry& systemEntry(SystemId system);
    Plugin* findPlugin(PluginKey key) noexcept;
    Plugin& addPlugin(PluginKey key, std::unique_ptr<Plugin> plugin);
    void restartClock();
    void recoverFromInterruptedFrame();
    void runFixedStep();
    void runFixedSteps(uint32_t count, FrameRecord& record);
    void recordStep(FrameRecord& record, uint64_t start, uint64_t end);
    void finishFrameRecord(const FrameTiming& timing);
    void passVsyncToDevice();
    void runPhase(uint32_t phase);
    void runRebuild();
    uint32_t planSteps(double nowSeconds);
    void runSequentialFrame(double nowSeconds, FrameTiming& timing);
    void runPipelinedFrame(double nowSeconds, FrameTiming& timing);
    void runExtractionAndRender(FrameTiming& timing);
    void runFramePhases(FrameTiming& timing);
    void runLaunchedSteps();
    static void runLaunchedStepsOf(void* engine);
    void joinSimulation() const noexcept;
    bool onSimulationSide() const noexcept;
    void publishTimings(const std::vector<uint32_t>& phases);
    uint64_t clockNanoseconds() const;
    void runExtraction();
    void synchronizeRender();
    template <bool Timed>
    void runRenderPhase(PhaseRun& run);
    template <bool Timed>
    void runSystems(uint32_t phase);
    template <bool Timed>
    void runSlot(PhaseRun& run, uint32_t slot, uint32_t thread);
    template <bool Timed>
    static void runSlotOf(void* run, uint32_t slot, uint32_t thread);
    void buildSegments(const detail::SchedulePlan& plan);
    // blockTimings is null while timing is off.
    void runSystem(SystemEntry& entry, const StepInfo& step, bool frameSchedule, std::vector<BlockTiming>* blockTimings, ecs::Tick tick);
    void appendPhaseOutput(uint32_t phase);
    void flushPhase();
    void rebuildTimingSlots();
    void sizeFrameRecords();

    void requireOpenRegistration(const char* operation, std::string_view name) const;
    void claimKey(const char* operation, ScheduleKey key, KeyKind kind);
    uint32_t ensurePhaseEntry(const char* operation, ScheduleKey key);
    PhaseBuilder declarePhase(ScheduleKey key, ScheduleKind schedule);
    PhaseBuilder referPhase(ScheduleKey key);
    SetBuilder declareSet(ScheduleKey key);
    PhaseId declaredPhaseId(ScheduleKey key) const;
    SystemId addSystemEntry(ScheduleKey phaseKey, std::string_view name, SystemEntry entry);
    void closeRegistration();
    detail::GraphSystem graphSystemOf(const SystemEntry& entry) const;
    void checkExemptPairs();
    [[noreturn]] static void failFrame(const std::string& error);
    void dispatchEvents();
    void runDueSchedule();

    void checkMachine(const char* operation, Machine machine) const;
    void checkState(const char* operation, State state) const;
    void checkStateMask(const char* operation, Machine machine, StateMask mask) const;
    std::vector<detail::StateCondition> conditionsOf(const char* operation, std::initializer_list<State> states) const;
    void setCondition(std::vector<detail::StateCondition>& conditions, Machine machine, StateMask mask);
    StateHookId addStateHook(const char* operation, bool entering, State state, std::string_view name, StateHookFunction function, void* userData);
    void runStateHooks(const std::vector<StateHookEntry>& hooks, State from, State to, bool entering);
    void clearMachineScope(MachineId machine);
    void buildMachineTree(std::vector<std::string>& errors);
    // The saved machines this build declares with their saved states, or why the save cannot be loaded; the others go to droppedMachines.
    std::string mapSavedMachines(const detail::SaveReader& reader, std::vector<std::pair<MachineId, uint32_t>>& machines, std::vector<std::string>& droppedMachines) const;
    void applySavedMachines(const std::vector<std::pair<MachineId, uint32_t>>& machines, std::vector<std::string>& startedMachines);
    void addCppResource(CppResourceEntry entry);
    // Runs `read` of each saved C++ resource this build registers, or returns why the save cannot be loaded; the others go to droppedTypes.
    std::string readCppResources(const detail::SaveReader& reader, std::vector<ReadCppResource>& readResources, std::vector<std::string>& droppedTypes) const;
    void enterMachine(MachineId machine, uint32_t to, uint32_t from);
    void stopMachine(MachineId machine);
    void transitionMachine(MachineId machine, uint32_t to);

    static bool runsIn(const std::vector<detail::StateCondition>& conditions, const detail::MachineStates& states) noexcept {
      for (const detail::StateCondition& condition : conditions) {
        const uint32_t current = states.current[condition.machine];

        if (current == NoStateIndex || ((condition.mask >> current) & 1u) == 0) {
          return false;
        }
      }

      return true;
    }

    // Stages of the fixed step defined in the spec (2026-11-09-game-engine-design.md §4.3).
    void captureActions() {
      actions_.capture();
    }
    void startRootMachines();
    void applyStateTransition();
  };

}
