#include "oly/app/engine.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>

#include "oly/app/task_context.hpp"
#include "oly/assets/source.hpp"
#include "oly/core/assert.hpp"
#include "oly/ecs/resource.hpp"
#include "phase_job.hpp"

#if OLY_ASSETS_FILE_SOURCE
#include "oly/assets/file_source.hpp"
#endif

namespace oly::app {

  namespace {

    constexpr uint32_t MissingIndex = 0xFFFFFFFFu;

    [[maybe_unused]] const char* scheduleWord(ScheduleKind schedule) {
      switch (schedule) {
        case ScheduleKind::Rebuild:
          return "rebuild";
        case ScheduleKind::Extraction:
          return "extraction";
        default:
          return "frame";
      }
    }

    std::string scheduleLabel(ScheduleKind schedule) {
      switch (schedule) {
        case ScheduleKind::Rebuild:
          return "the rebuild";
        case ScheduleKind::Extraction:
          return "the extraction";
        default:
          return "the frame";
      }
    }

  }

  Engine::Engine(ecs::World& world, EngineConfig config)
    : world_(world),
      config_(config),
      fixedDeltaTime_(1.0 / config.fixedHz),
      pool_(config.threadCount),
      commands_(world.commands()) {
    OLY_ASSERT(config.fixedHz > 0.0, "Engine: fixedHz={:f} must be positive", config.fixedHz);
    OLY_ASSERT(config.maxStepsPerFrame > 0, "Engine: maxStepsPerFrame must be positive");
    OLY_ASSERT(config.maxEventRounds > 0, "Engine: maxEventRounds must be positive");
    OLY_ASSERT(!config.pipelined || OLY_HAS_THREADS == 1, "Engine: pipelined needs threads, which this build lacks");

    declarePhase(scheduleKey<UpdateBefore>(), ScheduleKind::FixedStep);
    declarePhase(scheduleKey<Update>(), ScheduleKind::FixedStep);
    declarePhase(scheduleKey<UpdateAfter>(), ScheduleKind::FixedStep);
    declarePhase(scheduleKey<Render>(), ScheduleKind::Frame);
    declarePhase(scheduleKey<RebuildDerived>(), ScheduleKind::Rebuild);
    declarePhase(scheduleKey<ExtractBefore>(), ScheduleKind::Extraction);
    declarePhase(scheduleKey<Extract>(), ScheduleKind::Extraction);

    phaseConstraints_.emplace_back(scheduleKey<UpdateBefore>(), scheduleKey<Update>());
    phaseConstraints_.emplace_back(scheduleKey<Update>(), scheduleKey<UpdateAfter>());
    phaseConstraints_.emplace_back(scheduleKey<ExtractBefore>(), scheduleKey<Extract>());

    const assets::AssetServerConfig assetConfig{config.assetLoaderThreads, config.deterministicAssets, config.assetPollMilliseconds};

    assets_ = std::make_unique<assets::AssetServer>(world_, assetConfig, [this] { return service<assets::AssetSource>(); });
#if OLY_ASSETS_FILE_SOURCE
    std::filesystem::path assetRoot(std::u8string(config.assetRoot.begin(), config.assetRoot.end()));

    provideService<assets::AssetSource>("file", std::make_unique<assets::FileSource>(std::move(assetRoot)));
#endif

    display_ = &insertFrameResource(config.display);

    controls_.entries = {{{ecs::resourceId<PauseRequest>(), &pauseRequest_}, {ecs::resourceId<input::ActionMap>(), &actions_}, {ecs::resourceId<Scheduler>(), &scheduler_}, {ecs::resourceId<assets::AssetServer>(), assets_.get()}}};
  }

  Engine::~Engine() {
    waitForSimulation();
    simulationError_ = nullptr;

    // A task's discard may reach a plugin or the asset server through its payload, so it runs while both are still alive.
    scheduler_.queue_.discardAll();

    // Joins the loader threads, which read the asset source (a service) and run loaders a plugin may own.
    assets_.reset();

    while (!plugins_.empty()) {
      plugins_.pop_back();
    }
  }

  Plugin* Engine::findPlugin(PluginKey key) noexcept {
    for (const auto& [installedKey, plugin] : plugins_) {
      if (installedKey == key) {
        return plugin.get();
      }
    }

    return nullptr;
  }

  Plugin& Engine::addPlugin(PluginKey key, std::unique_ptr<Plugin> plugin) {
    Plugin& installed = *plugin;

    plugins_.emplace_back(key, std::move(plugin));
    installed.install(*this);

    return installed;
  }

  void Engine::declareReflection(std::span<const core::TypeDescriptor> table) {
    OLY_ASSERT(!inFrame() && !started_, "declareReflection: declared after the first frame call");
    OLY_ASSERT(!reflectionDeclared_, "declareReflection: the reflection table is already declared");

    for ([[maybe_unused]] const CppResourceEntry& entry : cppResources_) {
      OLY_ASSERT(core::findTypeDescriptor(table, entry.stableId) == nullptr, "saveResource: \"{}\" names a schema type", entry.name);
    }

    reflection_ = table;
    reflectionDeclared_ = true;
  }

  void Engine::requireOpenRegistration([[maybe_unused]] const char* operation, [[maybe_unused]] std::string_view name) const {
    OLY_ASSERT(!registrationClosed_, "{}: \"{}\" registered after the first frame", operation, name);
  }

  void Engine::claimKey([[maybe_unused]] const char* operation, ScheduleKey key, KeyKind kind) {
    for (const auto& [claimedKey, claimedKind] : keyKinds_) {
      if (claimedKey == key) {
        [[maybe_unused]] const std::string_view name = detail::scheduleName(key);

        OLY_ASSERT(claimedKind == kind, "{}: type \"{}\" is used as both a phase and a set", operation, name);

        return;
      }
    }

    keyKinds_.emplace_back(key, kind);
  }

  uint32_t Engine::ensurePhaseEntry(const char* operation, ScheduleKey key) {
    claimKey(operation, key, KeyKind::Phase);

    for (uint32_t index = 0; index < phases_.size(); ++index) {
      if (phases_[index].key == key) {
        return index;
      }
    }

    phases_.push_back(PhaseEntry{key, std::string(detail::scheduleName(key)), ScheduleKind::FixedStep, false});

    return static_cast<uint32_t>(phases_.size() - 1);
  }

  PhaseBuilder Engine::declarePhase(ScheduleKey key, ScheduleKind schedule) {
    const std::string_view name = detail::scheduleName(key);

    requireOpenRegistration("addPhase", name);

    PhaseEntry& entry = phases_[ensurePhaseEntry("addPhase", key)];

    OLY_ASSERT(!entry.declared, "addPhase: phase \"{}\" already declared", name);

    entry.declared = true;
    entry.schedule = schedule;

    return PhaseBuilder(*this, key);
  }

  PhaseBuilder Engine::referPhase(ScheduleKey key) {
    requireOpenRegistration("phase", detail::scheduleName(key));
    ensurePhaseEntry("phase", key);

    return PhaseBuilder(*this, key);
  }

  SetBuilder Engine::declareSet(ScheduleKey key) {
    requireOpenRegistration("set", detail::scheduleName(key));
    claimKey("set", key, KeyKind::Set);

    return SetBuilder(*this, key);
  }

  PhaseId Engine::declaredPhaseId(ScheduleKey key) const {
    for (uint32_t index = 0; index < phases_.size(); ++index) {
      if (phases_[index].key == key) {
        OLY_ASSERT(phases_[index].declared, "phaseId: phase \"{}\" not declared", phases_[index].name);
        return index;
      }
    }

    [[maybe_unused]] const std::string_view name = detail::scheduleName(key);

    OLY_ASSERT(false, "phaseId: phase \"{}\" not declared", name);

    return MissingIndex;
  }

  SystemId Engine::addSystemEntry(ScheduleKey phaseKey, std::string_view name, SystemEntry entry) {
    OLY_ASSERT(!inFrame(), "addSystem: system \"{}\" registered during frame", name);
    requireOpenRegistration("addSystem", name);

    for ([[maybe_unused]] const SystemEntry& registered : systems_) {
      OLY_ASSERT(registered.name != name, "addSystem: system \"{}\" already registered", name);
    }

    ensurePhaseEntry("addSystem", phaseKey);

    entry.id = static_cast<SystemId>(systems_.size());
    entry.name = std::string(name);
    entry.phaseKey = phaseKey;

    systems_.push_back(std::move(entry));

    return systems_.back().id;
  }

  SystemBuilder Engine::addSystem(ScheduleKey phase, std::string_view name, const SystemDescriptor& descriptor) {
    SystemEntry entry{};
    entry.descriptor = &descriptor;

    const SystemId id = addSystemEntry(phase, name, std::move(entry));

    return SystemBuilder(*this, id);
  }

  void Engine::orderSystems(SystemId first, SystemId second) {
    OLY_ASSERT(first < systems_.size() && second < systems_.size(), "orderSystems: system={} or {} out of range ({} systems)", first, second, systems_.size());
    requireOpenRegistration("orderSystems", systems_[first].name);

    detail::OrderTarget firstTarget{detail::TargetKind::System, first, systems_[first].name};
    detail::OrderTarget secondTarget{detail::TargetKind::System, second, systems_[second].name};

    constraints_.push_back(detail::OrderConstraint{std::move(firstTarget), std::move(secondTarget)});
  }

  void Engine::setWhilePaused(SystemId system, bool whilePaused) {
    waitForSimulation();

    SystemEntry& entry = systemEntry(system);

    for ([[maybe_unused]] const PhaseEntry& phase : phases_) {
      OLY_ASSERT(phase.key != entry.phaseKey || phase.schedule == ScheduleKind::FixedStep, "setWhilePaused: {} system \"{}\" cannot be whilePaused", scheduleWord(phase.schedule), entry.name);
    }

    entry.whilePaused = whilePaused;
  }

  Engine::SystemEntry& Engine::systemEntry(SystemId system) {
    return systems_[system];
  }

  void PhaseBuilder::constrain(ScheduleKey first, ScheduleKey second) {
    engine_->requireOpenRegistration("phase", detail::scheduleName(phase_));
    engine_->ensurePhaseEntry("phase", first);
    engine_->ensurePhaseEntry("phase", second);
    engine_->phaseConstraints_.emplace_back(first, second);
  }

  void SetBuilder::constrain(bool selfFirst, detail::OrderTarget other) {
    engine_->requireOpenRegistration("set", detail::scheduleName(set_));

    if (other.kind == detail::TargetKind::Set) {
      engine_->claimKey("set", other.key, Engine::KeyKind::Set);
    }

    detail::OrderTarget self{detail::TargetKind::Set, set_, std::string(detail::scheduleName(set_))};

    if (selfFirst) {
      engine_->constraints_.push_back(detail::OrderConstraint{std::move(self), std::move(other)});
    } else {
      engine_->constraints_.push_back(detail::OrderConstraint{std::move(other), std::move(self)});
    }
  }

  void SystemBuilder::constrain(bool selfFirst, detail::OrderTarget other) {
    OLY_ASSERT(system_ < engine_->systems_.size(), "before/after: system={} out of range ({} systems)", system_, engine_->systems_.size());
    engine_->requireOpenRegistration("addSystem", engine_->systems_[system_].name);

    if (other.kind == detail::TargetKind::Set) {
      engine_->claimKey("addSystem", other.key, Engine::KeyKind::Set);
    }

    detail::OrderTarget self{detail::TargetKind::System, system_, engine_->systems_[system_].name};

    if (selfFirst) {
      engine_->constraints_.push_back(detail::OrderConstraint{std::move(self), std::move(other)});
    } else {
      engine_->constraints_.push_back(detail::OrderConstraint{std::move(other), std::move(self)});
    }
  }

  void SystemBuilder::joinSet(ScheduleKey set, std::string_view setName) {
    engine_->requireOpenRegistration("inSet", setName);
    engine_->claimKey("inSet", set, Engine::KeyKind::Set);

    std::vector<ScheduleKey>& sets = engine_->systems_[system_].sets;

    if (std::find(sets.begin(), sets.end(), set) == sets.end()) {
      sets.push_back(set);
    }
  }

  SystemBuilder& SystemBuilder::whilePaused(bool whilePaused) {
    engine_->setWhilePaused(system_, whilePaused);
    return *this;
  }

  SystemBuilder& SystemBuilder::inStates(std::initializer_list<State> states) {
    engine_->setSystemStates(system_, states);
    return *this;
  }

  void Engine::failFrame(const std::string& error) {
    OLY_ASSERT(false, "{}", error);
    throw std::runtime_error(error);
  }

  detail::GraphSystem Engine::graphSystemOf(const SystemEntry& entry) const {
    detail::GraphSystem system{entry.name, entry.phaseKey, entry.descriptor->key, entry.sets, {}, entry.conditions};

    entry.descriptor->declare(system.access);

    return system;
  }

  void Engine::closeRegistration() {
    if (!registrationError_.empty()) {
      failFrame(registrationError_);
    }

    // Before the schedule reads the systems: a factory may still restrict one.
    services_.resolveAll(world_);
    frameServices_.resolveAll();
    gpuDevice_ = frameService<GpuDevice>();

    detail::ScheduleInput input;

    for (const PhaseEntry& phase : phases_) {
      input.phases.push_back(detail::GraphPhase{phase.key, phase.name, phase.schedule, phase.declared});
    }

    input.phaseConstraints = phaseConstraints_;
    input.constraints = constraints_;

    for (SystemEntry& entry : systems_) {
      const uint32_t phaseIndex = ensurePhaseEntry("frame", entry.phaseKey);

      entry.info = SystemInfo{entry.id, entry.name, phaseIndex, phases_[phaseIndex].schedule};

      detail::GraphSystem system = graphSystemOf(entry);

      entry.runsAlone = system.access.allocates || system.access.exclusive;

      input.systems.push_back(std::move(system));
    }

    const detail::SchedulePlan plan = detail::buildSchedule(input);
    std::vector<std::string> errors = plan.errors;

    // setWhilePaused checks only a phase declared by then; a phase that addPhase declared later is checked here.
    for (const SystemEntry& entry : systems_) {
      if (entry.whilePaused && entry.info.schedule != ScheduleKind::FixedStep) {
        errors.push_back("system \"" + entry.name + "\" of phase \"" + phases_[entry.info.phase].name + "\" of " + scheduleLabel(entry.info.schedule) + " cannot be whilePaused");
      }
    }

    for (uint32_t index = 0; index < systems_.size(); ++index) {
      const SystemEntry& entry = systems_[index];
      const Access& access = input.systems[index].access;
      const bool inFixedStep = entry.info.schedule == ScheduleKind::FixedStep || entry.info.schedule == ScheduleKind::Rebuild;

      if (inFixedStep && !access.frameParameter.empty()) {
        const char* scheduleName = entry.info.schedule == ScheduleKind::Rebuild ? "the rebuild" : "the fixed step";

        errors.push_back("system \"" + entry.name + "\" of phase \"" + phases_[entry.info.phase].name + "\" of " + scheduleName + " takes \"" + std::string(access.frameParameter) + "\", which only extraction and render phases may take");
      }

      if (entry.info.schedule == ScheduleKind::Frame) {
        const std::string prefix = "system \"" + entry.name + "\" of phase \"" + phases_[entry.info.phase].name + "\" of the frame takes \"";

        if (!access.worldParameter.empty()) {
          errors.push_back(prefix + std::string(access.worldParameter) + "\", which reaches the World; a render phase takes snapshots, frame resources, StepInfo and LateActions");
        } else if (!access.backSnapshotParameter.empty()) {
          errors.push_back(prefix + std::string(access.backSnapshotParameter) + "\", which only an extraction phase may write");
        }
      }
    }

    for (SystemEntry& entry : systems_) {
      detail::ResolveContext context{world_, frameResources_, snapshots_, controls_, queues_, scheduler_, *this, entry.name, errors};

      entry.descriptor->resolve(context, entry.slots);
    }

    buildMachineTree(errors);

    if (!errors.empty()) {
      for (const std::string& error : errors) {
        registrationError_ += registrationError_.empty() ? "" : "\n";
        registrationError_ += "frame: " + error;
      }

      failFrame(registrationError_);
    }

    registrationClosed_ = true;
    exemptPairs_ = plan.exemptPairs;
    restrictionsChanged_ = false;
    fixedStepPhases_ = plan.fixedStepPhases;
    framePhases_ = plan.framePhases;
    rebuildPhases_ = plan.rebuildPhases;
    extractionPhases_ = plan.extractionPhases;
    dispatch_ = plan.systemsByPhase;

    systemCommands_.clear();
    systemCommands_.reserve(systems_.size());

    for (uint32_t system = 0; system < systems_.size(); ++system) {
      systemCommands_.push_back(world_.commands());
    }

    systemEvents_.assign(systems_.size(), detail::EventStaging());
    systemLeases_.assign(systems_.size(), std::vector<assets::LeaseChange>());
    systemScratch_.clear();
    systemScratch_.resize(systems_.size());

    buildSegments(plan);

    if (timingEnabled_) {
      rebuildTimingSlots();
    }
  }

  // Clears the flag only when no pair coincides: the check repeats on every frame until the restriction is corrected.
  void Engine::checkExemptPairs() {
    std::string errors;

    for (const auto& [first, second] : exemptPairs_) {
      const SystemEntry& firstEntry = systems_[first];
      const SystemEntry& secondEntry = systems_[second];

      if (detail::neverCoincide(firstEntry.conditions, secondEntry.conditions)) {
        continue;
      }

      const detail::GraphSystem firstSystem = graphSystemOf(firstEntry);
      const detail::GraphSystem secondSystem = graphSystemOf(secondEntry);

      for (const std::string& message : detail::conflictMessages(phases_[firstEntry.info.phase].name, firstSystem, secondSystem)) {
        errors += errors.empty() ? "" : "\n";
        errors += "frame: " + message + "; a state restriction changed, so both may run in one state";
      }
    }

    if (!errors.empty()) {
      failFrame(errors);
    }

    restrictionsChanged_ = false;
  }

  EventTypeId Engine::declareEventType(EventKey key, std::string_view name, uint32_t size) {
    waitForSimulation();
    OLY_ASSERT(!inFrame(), "declareEvent: event \"{}\" declared during frame", name);
    OLY_ASSERT(queues_.typeOf(key) == InvalidEventType, "declareEvent: event \"{}\" already declared", name);

    const EventTypeId type = queues_.declare(key, name, size);

    handlers_.emplace_back();

    return type;
  }

  HandlerId Engine::onById(EventTypeId type, std::string_view name, HandlerFunction function, void* userData) {
    waitForSimulation();
    OLY_ASSERT(!inFrame(), "on: handler \"{}\" registered during frame", name);
    OLY_ASSERT(type < queues_.typeCount(), "on: handler \"{}\" for event type {} not declared", name, type);

    const HandlerId id = static_cast<HandlerId>(handlerLocations_.size());

    handlerLocations_.emplace_back(type, static_cast<uint32_t>(handlers_[type].size()));
    handlers_[type].push_back(HandlerEntry{function, userData, std::string(name), id, {}});

    return id;
  }

  void Engine::emitById(EventTypeId type, const void* event) {
    waitForSimulation();
    OLY_ASSERT(type < queues_.typeCount(), "emit: event type {} not declared", type);

    queues_.push(type, event);
  }

  void Engine::setHidden(bool hidden) {
    waitForSimulation();
    hidden_ = hidden;

    if (hidden) {
      hostInput_.applyTo(actions_);
      actions_.releaseAll();
    }

    restartClock();
  }

  void Engine::restartClock() {
    accumulator_ = 0.0;
    hasLastTime_ = false;
  }

  // An exception from a system (e.g. JS unwinding the WASM without destructors) leaves inFrame_ set.
  void Engine::recoverFromInterruptedFrame() {
    commands_ = world_.commands();

    for (ecs::CommandBuffer& commands : systemCommands_) {
      commands = world_.commands();
    }

    for (detail::EventStaging& staging : systemEvents_) {
      staging.clear();
    }

    for (std::vector<assets::LeaseChange>& leases : systemLeases_) {
      leases.clear();
    }

    leases_.clear();

    for (detail::ParallelScratch& scratch : systemScratch_) {
      scratch = detail::ParallelScratch();
    }

    queues_.clear();
    std::fill(requestedStates_.begin(), requestedStates_.end(), NoStateIndex);
    scheduler_.queue_.recoverFromInterruptedRun();
    launchedSteps_ = 0;

    if (timingEnabled_) {
      frameRecords_[launchedRecord_].stepCount_ = 0;
    }

    inFrame_ = false;
    actions_.setDeclarationsLocked(false);
    restartClock();
  }

  void Engine::frame(double nowSeconds) {
    if (config_.pipelined) {
      // The steps frame k - 1 launched. An exception they threw reaches this frame, and the next one recovers.
      joinSimulation();

      if (simulationError_) {
        inFrame_ = true;
        std::rethrow_exception(std::exchange(simulationError_, nullptr));
      }
    }

    if (inFrame_) {
      recoverFromInterruptedFrame();
    }

    started_ = true;

    if (!registrationClosed_) {
      closeRegistration();

      runRebuild();
      startRootMachines();
      publishTimings(rebuildPhases_);
    }

    // Before any system of this frame, and after the hooks of startRootMachines, which may restrict a system.
    if (restrictionsChanged_) {
      checkExemptPairs();
    }

    hostInput_.applyTo(actions_);

    if (hidden_) {
      return;
    }

    lateActions_ = actions_;
    lateActions_.capture();
    inFrame_ = true;
    actions_.setDeclarationsLocked(true);

    FrameTiming timing{};

    if (config_.pipelined) {
      runPipelinedFrame(nowSeconds, timing);
    } else {
      runSequentialFrame(nowSeconds, timing);
    }

    if (timingEnabled_) {
      finishFrameRecord(timing);
    }

    inFrame_ = false;
    actions_.setDeclarationsLocked(false);
  }

  void Engine::finishFrameRecord(const FrameTiming& timing) {
    FrameRecord& record = frameRecords_[writingRecord_];

    record.frame_ = timing;

    const uint32_t firstSystem = firstTimingSlot_[extractionPhases_.front()];
    const uint32_t firstFlush = flushSlot_[extractionPhases_.front()];

    std::copy(systemTimings_.begin() + firstSystem, systemTimings_.end(), record.frameSystems_.begin());
    std::copy(flushTimings_.begin() + firstFlush, flushTimings_.end(), record.frameFlushes_.begin());

    // A frame whose GpuDevice refused to begin ran no render phase: their slots still hold an earlier frame's run.
    for (SystemTiming& system : record.frameSystems_) {
      system.ran = system.ran && system.startNanoseconds >= timing.extractStartNanoseconds;
    }

    for (FlushTiming& flush : record.frameFlushes_) {
      if (flush.startNanoseconds < timing.extractStartNanoseconds) {
        flush.nanoseconds = 0;
        flush.startNanoseconds = flush.endNanoseconds = timing.renderStartNanoseconds;
      }
    }

    finishedRecord_ = writingRecord_;
    recordFinished_ = true;
  }

  void Engine::runFixedSteps(uint32_t count, FrameRecord& record) {
    if (!timingEnabled_) {
      for (uint32_t step = 0; step < count; ++step) {
        runFixedStep();
      }

      return;
    }

    for (uint32_t step = 0; step < count; ++step) {
      const uint64_t start = clockNanoseconds();

      runFixedStep();
      recordStep(record, start, clockNanoseconds());
    }
  }

  void Engine::recordStep(FrameRecord& record, uint64_t start, uint64_t end) {
    const uint32_t step = record.stepCount_++;

    OLY_ASSERT(step < record.maxSteps_, "recordStep: step {} of at most {}", step, record.maxSteps_);

    const uint32_t firstPhase = fixedStepPhases_.front();
    const uint32_t systemCount = record.stepSystemCount_;
    const uint32_t flushCount = record.stepFlushCount_;
    const auto systems = systemTimings_.begin() + firstTimingSlot_[firstPhase];
    const auto flushes = flushTimings_.begin() + flushSlot_[firstPhase];

    record.steps_[step] = StepTiming{start, end};
    std::copy(systems, systems + systemCount, record.stepSystems_.begin() + static_cast<size_t>(step) * systemCount);
    std::copy(flushes, flushes + flushCount, record.stepFlushes_.begin() + static_cast<size_t>(step) * flushCount);

    for (uint32_t slot = 0; slot < systemCount; ++slot) {
      const std::vector<BlockTiming>& blocks = systemBlockTimings_[systems[slot].system];

      OLY_ASSERT(blocks.size() <= record.threadCount_, "recordStep: system \"{}\" has {} block records for {} threads", systems[slot].name, blocks.size(), record.threadCount_);

      const size_t entry = static_cast<size_t>(step) * systemCount + slot;

      record.stepBlockCounts_[entry] = static_cast<uint32_t>(blocks.size());
      std::copy(blocks.begin(), blocks.end(), record.stepBlocks_.begin() + entry * record.threadCount_);
    }
  }

  void Engine::runSequentialFrame(double nowSeconds, FrameTiming& timing) {
    if (timingEnabled_) {
      writingRecord_ = 3 - finishedRecord_ - launchedRecord_;
      frameRecords_[writingRecord_].stepCount_ = 0;
    }

    if (hasLastTime_) {
      const uint32_t steps = planSteps(nowSeconds);

      if (timingEnabled_ && steps > 0) {
        timing.steps = steps;
        timing.stepsStartNanoseconds = clockNanoseconds();
      }

      runFixedSteps(steps, frameRecords_[writingRecord_]);

      if (timingEnabled_ && steps > 0) {
        timing.stepsEndNanoseconds = clockNanoseconds();
      }
    } else {
      lastTime_ = nowSeconds;
      hasLastTime_ = true;
    }

    interpolation_ = accumulator_ / fixedDeltaTime_;
    runExtractionAndRender(timing);
  }

  // The steps frame k - 1 launched were joined; this frame extracts what they produced, launches the steps of its own time, and
  // renders while they run.
  void Engine::runPipelinedFrame(double nowSeconds, FrameTiming& timing) {
    interpolation_ = launchInterpolation_;

    if (timingEnabled_) {
      // The launched record holds the steps just joined; the simulation thread takes the one that is neither it nor the finished one.
      writingRecord_ = launchedRecord_;
      launchedRecord_ = 3 - writingRecord_ - finishedRecord_;
    }

    // Steps launched while the timing was off were not recorded: the frame reports only the steps its record holds.
    if (timingEnabled_ && frameRecords_[writingRecord_].stepCount_ > 0) {
      timing.steps = frameRecords_[writingRecord_].stepCount_;
      timing.stepsStartNanoseconds = stepsStartNanoseconds_;
      timing.stepsEndNanoseconds = stepsEndNanoseconds_;
    }

    publishTimings(fixedStepPhases_);

    if (timingEnabled_) {
      timing.extractStartNanoseconds = clockNanoseconds();
    }

    runExtraction();

    if (timingEnabled_) {
      timing.extractEndNanoseconds = clockNanoseconds();
    }

    uint32_t launched = 0;

    if (hasLastTime_) {
      launched = planSteps(nowSeconds);
    } else {
      lastTime_ = nowSeconds;
      hasLastTime_ = true;
    }

    // The steps launched below read interpolation_ too, so it changes only at the next frame, after the join.
    launchInterpolation_ = accumulator_ / fixedDeltaTime_;
    renderStep_.launchedSteps = launched;
    launchedSteps_ = launched;

    if (timingEnabled_) {
      frameRecords_[launchedRecord_].stepCount_ = 0;
    }

    if (launched > 0) {
      stepsRunning_ = true;
      simulation_.launch(&runLaunchedStepsOf, this);
      // Waking the thread takes an unbounded time; a render that ended before the steps began would not overlap them.
      simulation_.waitUntilStarted();
    }

    runFramePhases(timing);

    publishTimings(extractionPhases_);
    publishTimings(framePhases_);
  }

  void Engine::runExtractionAndRender(FrameTiming& timing) {
    if (timingEnabled_) {
      timing.extractStartNanoseconds = clockNanoseconds();
    }

    runExtraction();

    if (timingEnabled_) {
      timing.extractEndNanoseconds = clockNanoseconds();
    }

    runFramePhases(timing);
  }

  void Engine::passVsyncToDevice() {
    const bool requested = display_->vsync;

    if (passedVsync_ == requested) {
      return;
    }

    gpuDevice_->setVsync(requested);
    passedVsync_ = requested;
  }

  // beginFrame and present stay outside the render timing: it measures the phases, as it did when the host presented.
  void Engine::runFramePhases(FrameTiming& timing) {
    if (gpuDevice_ != nullptr) {
      passVsyncToDevice();
    }

    if (gpuDevice_ != nullptr && !gpuDevice_->beginFrame()) {
      if (timingEnabled_) {
        timing.renderStartNanoseconds = timing.renderEndNanoseconds = clockNanoseconds();
      }

      return;
    }

    if (timingEnabled_) {
      timing.renderStartNanoseconds = clockNanoseconds();
    }

    for (const uint32_t phase : framePhases_) {
      runPhase(phase);
    }

    if (timingEnabled_) {
      timing.renderEndNanoseconds = clockNanoseconds();
    }

    if (gpuDevice_ != nullptr) {
      gpuDevice_->present();
    }
  }

  uint64_t Engine::clockNanoseconds() const {
    return detail::nanosecondsSince(timingOrigin_, std::chrono::steady_clock::now());
  }

  // A system of a step runs on the simulation thread or on a worker of the pool it fills: neither can wait for the steps it is inside.
  bool Engine::onSimulationSide() const noexcept {
    return simulation_.onThisThread() || pool_.currentThread() != 0;
  }

  void Engine::joinSimulation() const noexcept {
    if (onSimulationSide()) {
      return;
    }

    if (std::exception_ptr error = simulation_.wait()) {
      if (!simulationError_) {
        simulationError_ = error;
      }
    }
  }

  void Engine::runLaunchedSteps() {
    struct Finish {
      std::atomic<bool>& running;

      ~Finish() {
        running = false;
      }
    } finish{stepsRunning_};

    if (timingEnabled_) {
      stepsStartNanoseconds_ = clockNanoseconds();
    }

    simulation_.signalStarted();

    runFixedSteps(launchedSteps_, frameRecords_[launchedRecord_]);

    if (timingEnabled_) {
      stepsEndNanoseconds_ = clockNanoseconds();
    }
  }

  void Engine::runLaunchedStepsOf(void* engine) {
    static_cast<Engine*>(engine)->runLaunchedSteps();
  }

  // With the pipeline on, a caller reads the timings while the simulation thread rewrites the live slots of the fixed step, so the
  // accessors return copies: the slots of the phases a thread finished are copied when it hands over.
  void Engine::publishTimings(const std::vector<uint32_t>& phases) {
    if (!config_.pipelined || !timingEnabled_) {
      return;
    }

    for (const uint32_t phase : phases) {
      const uint32_t first = firstTimingSlot_[phase];

      for (uint32_t slot = 0; slot < dispatch_[phase].size(); ++slot) {
        publishedSystemTimings_[first + slot] = systemTimings_[first + slot];
        publishedBlockTimings_[dispatch_[phase][slot]] = systemBlockTimings_[dispatch_[phase][slot]];
      }

      publishedFlushTimings_[flushSlot_[phase]] = flushTimings_[flushSlot_[phase]];
    }
  }

  uint32_t Engine::planSteps(double nowSeconds) {
    OLY_ASSERT(nowSeconds >= lastTime_, "frame: time {:f} less than the previous {:f}", nowSeconds, lastTime_);

    accumulator_ += nowSeconds - lastTime_;
    lastTime_ = nowSeconds;

    const double threshold = fixedDeltaTime_ * (1.0 - StepTolerance);
    uint32_t stepsRun = 0;

    while (accumulator_ >= threshold && stepsRun < config_.maxStepsPerFrame) {
      accumulator_ -= fixedDeltaTime_;

      if (accumulator_ < 0.0) {
        accumulator_ = 0.0;
      }

      ++stepsRun;
    }

    // Discarding the steps that did not fit avoids the lag spiral (spec game-engine-design §4.3).
    if (accumulator_ >= threshold) {
      accumulator_ = std::fmod(accumulator_, fixedDeltaTime_);

      if (accumulator_ >= threshold) {
        accumulator_ = 0.0;
      }
    }

    return stepsRun;
  }

  void Engine::runExtraction() {
    for (const uint32_t phase : extractionPhases_) {
      runPhase(phase);
    }

    front_ = 1 - front_;
    synchronizeRender();
  }

  void Engine::synchronizeRender() {
    renderStep_ = StepInfo{time(), static_cast<float>(fixedDeltaTime_), static_cast<float>(interpolation_), pauseRequest_.requested(), &renderMachineStates_};
    renderMachineStates_ = machineStates_;
  }

  void Engine::runFixedStep() {
    // Fixed at the start: pause/resume requested by a system only take effect in the next step.
    pausedThisStep_ = pauseRequest_.requested();
    eventRoundsThisStep_ = 0;

    captureActions();

    if (!pausedThisStep_) {
      runDueSchedule();
    }

    // The apply point: once per step, paused ones included, before the first phase's systems.
    assets_->update();

    for (const uint32_t phase : fixedStepPhases_) {
      runPhase(phase);
    }

    dispatchEvents();
    applyStateTransition();

    // The clock only advances after dispatch: handlers see the same time() as the step's systems.
    if (!pausedThisStep_) {
      ++steps_;
    }

    // Also on paused steps: removal depends on how many collections ran, not on the clock.
    world_.collectArchetypes(config_.archetypeIdleCollections);
  }

  void Engine::dispatchEvents() {
    while (queues_.beginRound()) {
      if (eventRoundsThisStep_ == config_.maxEventRounds) {
        OLY_ASSERT(false, "dispatchEvents: limit of {} event rounds exceeded; pending: {}", config_.maxEventRounds, queues_.pendingNames());

        // Without asserts, discards what is left so the step continues in a defined state.
        queues_.clear();

        return;
      }

      ++eventRoundsThisStep_;

      for (EventTypeId type = 0; type < queues_.typeCount(); ++type) {
        const uint32_t count = queues_.batchCount(type);

        if (count == 0) {
          continue;
        }

        const std::byte* data = queues_.batchData(type);

        for (HandlerEntry& entry : handlers_[type]) {
          if (!runsIn(entry.conditions, machineStates_)) {
            continue;
          }

          HandlerContext context(*this, world_, type, entry.id, entry.name, entry.userData, data, count);

          entry.function(context);
        }
      }

      queues_.endRound();
    }
  }

  void Engine::runDueSchedule() {
    detail::TaskQueue& queue = scheduler_.queue_;
    const double limit = time() + fixedDeltaTime_ * StepTolerance;

    queue.beginRun();

    while (std::optional<detail::DueTask> due = queue.popDue(limit)) {
      TaskContext context(*this, world_, due->handle, due->lastRun, due->payload);

      due->function(context);
    }

    queue.endRun();
  }

  // What the systems of one phase run share, passed to the pool as one pointer.
  struct Engine::PhaseRun {
    Engine& engine;
    uint32_t phase;
    StepInfo step;
    bool pausable;
    bool frameSchedule;
    // The ticks reserved for the segment being run: the system in slot `s` of it takes firstTick + (s - firstSlot).
    ecs::Tick firstTick = 0;
    uint32_t firstSlot = 0;
  };

  void Engine::buildSegments(const detail::SchedulePlan& plan) {
    runs_ = std::make_unique<detail::PhaseRuns>();
    runs_->segments.resize(phases_.size());

    for (uint32_t phase = 0; phase < phases_.size(); ++phase) {
      const std::vector<SystemId>& order = plan.systemsByPhase[phase];
      uint32_t first = 0;

      while (first < order.size()) {
        const bool alone = systems_[order[first]].runsAlone;
        uint32_t end = first + 1;

        while (!alone && end < order.size() && !systems_[order[end]].runsAlone) {
          ++end;
        }

        detail::SegmentGraph graph;
        graph.firstSlot = first;
        graph.predecessorCount.assign(end - first, 0);
        graph.successors.resize(end - first);

        for (uint32_t slot = first; slot < end; ++slot) {
          for (const uint32_t predecessor : plan.predecessorSlots[phase][slot]) {
            if (predecessor >= first) {
              ++graph.predecessorCount[slot - first];
              graph.successors[predecessor - first].push_back(slot - first);
            }
          }
        }

        runs_->segments[phase].emplace_back(first, end - first, alone, std::move(graph));
        first = end;
      }
    }
  }

  void Engine::runSystem(SystemEntry& entry, const StepInfo& step, bool frameSchedule, std::vector<BlockTiming>* blockTimings, ecs::Tick tick) {
    // An extraction system fills the back instance, which it last filled two extractions ago: its change ticks are per instance.
    ecs::Tick& lastRunTick = entry.info.schedule == ScheduleKind::Extraction ? entry.lastRunTickByBuffer[1 - front_] : entry.lastRunTick;
    detail::RunContext context{world_, systemCommands_[entry.id], systemEvents_[entry.id], queues_, step, entry.info, frameSchedule ? nullptr : &pool_, systemScratch_[entry.id], blockTimings, timingOrigin_, ecs::ChangeTicks{tick, lastRunTick}, &systemLeases_[entry.id], front_, &lateActions_};

    entry.descriptor->run(entry.slots, context);
    lastRunTick = tick;
  }

  template <bool Timed>
  void Engine::runSlot(PhaseRun& run, uint32_t slot, uint32_t thread) {
    SystemEntry& entry = systems_[dispatch_[run.phase][slot]];
    SystemTiming* timing = nullptr;

    if constexpr (Timed) {
      timing = &systemTimings_[firstTimingSlot_[run.phase] + slot];
      timing->ran = false;
      timing->nanoseconds = 0;
      timing->thread = 0;
      timing->startNanoseconds = 0;
      timing->endNanoseconds = 0;
      timing->blocks = 0;
      systemBlockTimings_[entry.id].clear();
    }

    if (run.pausable && entry.whilePaused != pausedThisStep_) {
      return;
    }

    if (!runsIn(entry.conditions, *run.step.machines)) {
      return;
    }

    const ecs::Tick tick = run.firstTick + (slot - run.firstSlot);

    if constexpr (Timed) {
      std::vector<BlockTiming>& blockTimings = systemBlockTimings_[entry.id];
      const auto start = std::chrono::steady_clock::now();

      runSystem(entry, run.step, run.frameSchedule, &blockTimings, tick);

      const auto end = std::chrono::steady_clock::now();

      timing->ran = true;
      timing->thread = thread;
      timing->startNanoseconds = detail::nanosecondsSince(timingOrigin_, start);
      timing->endNanoseconds = detail::nanosecondsSince(timingOrigin_, end);
      timing->nanoseconds = timing->endNanoseconds - timing->startNanoseconds;

      for (const BlockTiming& record : blockTimings) {
        timing->blocks += record.blocks;
      }
    } else {
      runSystem(entry, run.step, run.frameSchedule, nullptr, tick);
    }
  }

  template <bool Timed>
  void Engine::runSlotOf(void* run, uint32_t slot, uint32_t thread) {
    PhaseRun& phaseRun = *static_cast<PhaseRun*>(run);

    phaseRun.engine.runSlot<Timed>(phaseRun, slot, thread);
  }

  // Dispatch order, so the commands, the spawned entities and the events land as one thread would have recorded them.
  void Engine::appendPhaseOutput(uint32_t phase) {
    for (const SystemId id : dispatch_[phase]) {
      commands_.append(systemCommands_[id]);
      queues_.append(systemEvents_[id]);
      leases_.insert(leases_.end(), systemLeases_[id].begin(), systemLeases_[id].end());
      systemLeases_[id].clear();
    }
  }

  void Engine::flushPhase() {
    world_.flush(commands_);
    assets_->applyLeases(leases_);
    leases_.clear();
  }

  // A render system holds no World parameter, so it reads no change tick, records no command or event and leaves nothing to flush.
  template <bool Timed>
  void Engine::runRenderPhase(PhaseRun& run) {
    for (detail::PhaseSegment& segment : runs_->segments[run.phase]) {
      run.firstTick = 0;
      run.firstSlot = segment.firstSlot;

      for (uint32_t slot = segment.firstSlot; slot < segment.firstSlot + segment.count; ++slot) {
        runSlot<Timed>(run, slot, 0);
      }
    }

    if constexpr (Timed) {
      FlushTiming& flush = flushTimings_[flushSlot_[run.phase]];

      flush.nanoseconds = 0;
      flush.startNanoseconds = flush.endNanoseconds = clockNanoseconds();
    }
  }

  template <bool Timed>
  void Engine::runSystems(uint32_t phase) {
    const ScheduleKind schedule = phases_[phase].schedule;
    const bool rendering = schedule == ScheduleKind::Frame;
    PhaseRun run{*this, phase, rendering ? renderStep_ : StepInfo{time(), static_cast<float>(fixedDeltaTime_), static_cast<float>(interpolation_), pauseRequest_.requested(), &machineStates_}, schedule == ScheduleKind::FixedStep, rendering || schedule == ScheduleKind::Extraction};
    const bool sideBySide = !run.frameSchedule && pool_.threadCount() > 1;

    if (rendering) {
      runRenderPhase<Timed>(run);
      return;
    }

    for (detail::PhaseSegment& segment : runs_->segments[phase]) {
      run.firstTick = world_.advanceChangeTick(segment.count);
      run.firstSlot = segment.firstSlot;

      if (sideBySide && !segment.alone && segment.count > 1) {
        segment.job.begin(&runSlotOf<Timed>, &run);
        pool_.run(segment.job);
      } else {
        for (uint32_t slot = segment.firstSlot; slot < segment.firstSlot + segment.count; ++slot) {
          runSlot<Timed>(run, slot, 0);
        }
      }

      world_.advanceChangeTick(1);
    }

    appendPhaseOutput(phase);

    if constexpr (Timed) {
      const auto start = std::chrono::steady_clock::now();

      flushPhase();

      const auto end = std::chrono::steady_clock::now();
      FlushTiming& flush = flushTimings_[flushSlot_[phase]];

      flush.startNanoseconds = detail::nanosecondsSince(timingOrigin_, start);
      flush.endNanoseconds = detail::nanosecondsSince(timingOrigin_, end);
      flush.nanoseconds = flush.endNanoseconds - flush.startNanoseconds;
    } else {
      flushPhase();
    }
  }

  void Engine::runRebuild() {
    inFrame_ = true;

    for (const uint32_t phase : rebuildPhases_) {
      runPhase(phase);
    }

    inFrame_ = false;
  }

  void Engine::runPhase(uint32_t phase) {
    if (timingEnabled_) {
      runSystems<true>(phase);
    } else {
      runSystems<false>(phase);
    }
  }

  void Engine::setTimingEnabled(bool enabled) {
    waitForSimulation();
    OLY_ASSERT(!inFrame(), "setTimingEnabled: called during frame");

    timingEnabled_ = enabled;

    if (enabled) {
      timingOrigin_ = std::chrono::steady_clock::now();
      rebuildTimingSlots();
    } else {
      systemTimings_.clear();
      flushTimings_.clear();
      systemBlockTimings_.clear();
      publishedSystemTimings_.clear();
      publishedFlushTimings_.clear();
      publishedBlockTimings_.clear();
      frameRecords_ = {};
    }

    recordFinished_ = false;
  }

  std::span<const BlockTiming> Engine::blockTimings(SystemId system) const {
    const std::vector<std::vector<BlockTiming>>& source = config_.pipelined ? publishedBlockTimings_ : systemBlockTimings_;
    return system < source.size() ? std::span<const BlockTiming>(source[system]) : std::span<const BlockTiming>();
  }

  void Engine::rebuildTimingSlots() {
    systemTimings_.clear();
    flushTimings_.clear();
    firstTimingSlot_.assign(phases_.size(), 0);
    flushSlot_.assign(phases_.size(), 0);
    systemBlockTimings_.assign(systems_.size(), std::vector<BlockTiming>());

    for (std::vector<BlockTiming>& blocks : systemBlockTimings_) {
      blocks.reserve(pool_.threadCount());
    }

    if (!registrationClosed_) {
      publishedSystemTimings_.clear();
      publishedFlushTimings_.clear();
      publishedBlockTimings_ = systemBlockTimings_;

      return;
    }

    for (const std::vector<uint32_t>* order : {&rebuildPhases_, &fixedStepPhases_, &extractionPhases_, &framePhases_}) {
      for (const uint32_t phase : *order) {
        firstTimingSlot_[phase] = static_cast<uint32_t>(systemTimings_.size());

        for (const SystemId id : dispatch_[phase]) {
          systemTimings_.push_back(SystemTiming{id, systems_[id].name, phase, phases_[phase].name, false, 0, 0, 0, 0, 0});
        }

        flushSlot_[phase] = static_cast<uint32_t>(flushTimings_.size());
        flushTimings_.push_back(FlushTiming{phase, phases_[phase].name, 0, 0, 0});
      }
    }

    publishedSystemTimings_ = systemTimings_;
    publishedFlushTimings_ = flushTimings_;
    publishedBlockTimings_ = systemBlockTimings_;

    for (std::vector<BlockTiming>& blocks : publishedBlockTimings_) {
      blocks.reserve(pool_.threadCount());
    }

    sizeFrameRecords();
  }

  void Engine::sizeFrameRecords() {
    const uint32_t firstStepSystem = firstTimingSlot_[fixedStepPhases_.front()];
    const uint32_t firstFrameSystem = firstTimingSlot_[extractionPhases_.front()];
    const uint32_t firstStepFlush = flushSlot_[fixedStepPhases_.front()];
    const uint32_t firstFrameFlush = flushSlot_[extractionPhases_.front()];

    FrameRecord record;
    record.maxSteps_ = config_.maxStepsPerFrame;
    record.stepSystemCount_ = firstFrameSystem - firstStepSystem;
    record.stepFlushCount_ = firstFrameFlush - firstStepFlush;
    record.threadCount_ = pool_.threadCount();

    const size_t stepSystems = static_cast<size_t>(record.maxSteps_) * record.stepSystemCount_;

    record.steps_.resize(record.maxSteps_);
    record.stepSystems_.resize(stepSystems);
    record.stepFlushes_.resize(static_cast<size_t>(record.maxSteps_) * record.stepFlushCount_);
    record.stepBlocks_.resize(stepSystems * record.threadCount_);
    record.stepBlockCounts_.resize(stepSystems);
    record.frameSystems_.assign(systemTimings_.begin() + firstFrameSystem, systemTimings_.end());
    record.frameFlushes_.assign(flushTimings_.begin() + firstFrameFlush, flushTimings_.end());

    frameRecords_.fill(record);
  }

}
