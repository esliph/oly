#include "headless.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#ifdef __linux__
#include <unistd.h>
#endif

#include "allocation_counter.hpp"
#include "assets.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/app/save.hpp"
#include "oly/ecs/diagnostics.hpp"
#include "oly/ecs/world.hpp"
#include "oly/input/physical_button.hpp"
#include "oly/profiler/plugin.hpp"
#include "render_workload.hpp"
#include "scenario.hpp"
#include "schema.generated.hpp"
#include "statistics.hpp"
#include "streaming.hpp"
#include "waves/plugin.hpp"
#include "workloads/s4_save.hpp"
#include "workloads/s5_replay.hpp"
#include "workloads/s7_streaming.hpp"
#include "world_hash.hpp"

namespace enxame {
  namespace {
    struct FileCloser {
      void operator()(std::FILE* file) const {
        std::fclose(file);
      }
    };

    using File = std::unique_ptr<std::FILE, FileCloser>;

    uint64_t nanosecondsSince(std::chrono::steady_clock::time_point start) {
      return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count());
    }

    uint64_t medianOf(std::vector<uint64_t> values) {
      return values.empty() ? 0 : percentile(values, 50.0);
    }

    uint64_t percentileOrZero(std::vector<uint64_t> values, double rank) {
      return values.empty() ? 0 : percentile(values, rank);
    }

    // What one run of a scenario measured: wall time per step, and per system and per flush when timing is on.
    struct WaveRecord {
      uint32_t wave;
      uint32_t archetypes;
      uint32_t liveEntities;
      uint64_t columnBytes;
      int64_t residentBytes; // -1 where unknown
      uint64_t archetypeRemovals; // since the World was created
    };

    // S7: one sample at the end of a streaming lap.
    struct LapSample {
      int64_t residentBytes; // -1 where unknown
      size_t liveChunks;
    };

    struct Measurements {
      std::vector<uint64_t> stepNanoseconds;
      std::vector<uint64_t> residentStepNanoseconds; // S7: the steps of the resident segment
      std::vector<uint64_t> streamingStepNanoseconds; // S7: the steps of the streaming segment
      std::vector<LapSample> lapSamples; // S7: after each streaming lap, and at the end of a run that stops short of two
      std::vector<uint64_t> allocationsPerStep; // operator new calls inside one frame
      std::vector<uint64_t> transitionsPerStep; // S3: status toggles of the last step of each frame
      std::vector<WaveRecord> waves; // S8 and S8w: one per completed wave
      uint64_t removalsWhileSettling = 0; // S3: archetype removals of the first 2 × K steps, every removal when K = 0
      std::vector<oly::app::FrameTiming> frameTimings; // one per measured frame, with timing on
      std::vector<uint64_t> framePeriods; // nanoseconds from one frame call to the next
      std::vector<std::vector<uint64_t>> systemNanoseconds; // [system slot]: only the steps where it ran
      std::vector<std::vector<uint64_t>> systemBlocks; // [system slot]: blocks of its parallel queries, only the steps where it ran
      std::vector<std::vector<std::vector<uint64_t>>> systemBusy; // [system slot][thread]: busy nanoseconds, only the steps where the thread took blocks
      std::vector<std::vector<uint64_t>> flushNanoseconds; // [phase]
    };

    void record(const oly::app::Engine& engine, Measurements& measurements) {
      const auto systems = engine.systemTimings();
      measurements.systemNanoseconds.resize(systems.size());
      measurements.systemBlocks.resize(systems.size());
      measurements.systemBusy.resize(systems.size());

      for (size_t slot = 0; slot < systems.size(); ++slot) {
        if (systems[slot].ran) {
          measurements.systemNanoseconds[slot].push_back(systems[slot].nanoseconds);
          measurements.systemBlocks[slot].push_back(systems[slot].blocks);

          for (const oly::app::BlockTiming& block : engine.blockTimings(systems[slot].system)) {
            std::vector<std::vector<uint64_t>>& busy = measurements.systemBusy[slot];
            busy.resize(std::max<size_t>(busy.size(), block.thread + 1));
            busy[block.thread].push_back(block.endNanoseconds - block.startNanoseconds);
          }
        }
      }

      const auto flushes = engine.flushTimings();
      measurements.flushNanoseconds.resize(flushes.size());

      for (size_t slot = 0; slot < flushes.size(); ++slot) {
        measurements.flushNanoseconds[slot].push_back(flushes[slot].nanoseconds);
      }
    }

    // Frame k overlaps when its render phases ran while the steps it launched did: those steps are the ones frame k + 1 reports.
    struct FrameSummary {
      size_t count = 0;
      size_t overlapping = 0;
      uint64_t periodP50 = 0;
      uint64_t periodP99 = 0;
      uint64_t extractP50 = 0;
      uint64_t renderP50 = 0;
    };

    FrameSummary summarizeFrames(const Measurements& measurements) {
      FrameSummary summary;
      const std::vector<oly::app::FrameTiming>& frames = measurements.frameTimings;
      std::vector<uint64_t> extract;
      std::vector<uint64_t> render;
      summary.count = frames.size();

      for (size_t index = 0; index < frames.size(); ++index) {
        extract.push_back(frames[index].extractEndNanoseconds - frames[index].extractStartNanoseconds);
        render.push_back(frames[index].renderEndNanoseconds - frames[index].renderStartNanoseconds);

        if (index + 1 < frames.size()) {
          const oly::app::FrameTiming& next = frames[index + 1];

          if (next.steps > 0 && next.stepsStartNanoseconds < frames[index].renderEndNanoseconds && frames[index].renderStartNanoseconds < next.stepsEndNanoseconds) {
            ++summary.overlapping;
          }
        }
      }

      summary.periodP50 = percentileOrZero(measurements.framePeriods, 50.0);
      summary.periodP99 = percentileOrZero(measurements.framePeriods, 99.0);
      summary.extractP50 = medianOf(extract);
      summary.renderP50 = medianOf(render);

      return summary;
    }

    void writeJson(std::FILE* file, const LaunchOptions& options, const ScenarioInfo& info, RunLength run, const oly::app::Engine& engine, Measurements& measurements, const std::string& measuresJson) {
      std::fprintf(file, "{\n  \"commit\": \"%s\", \"scenario\": \"%.*s\", \"size\": %u, \"seed\": %llu,\n", options.commit.c_str(), static_cast<int>(info.name.size()), info.name.data(), *options.size, static_cast<unsigned long long>(info.seed));
      std::fprintf(file, "  \"warmup\": %u, \"steps\": %u, \"stepsOverridden\": %s, \"timing\": %s,\n", run.warmup, run.steps, options.steps ? "true" : "false", options.timing ? "true" : "false");
      std::fprintf(file, "  \"step\": { \"p50\": %llu, \"p99\": %llu, \"max\": %llu },\n", static_cast<unsigned long long>(percentile(measurements.stepNanoseconds, 50.0)), static_cast<unsigned long long>(percentile(measurements.stepNanoseconds, 99.0)), static_cast<unsigned long long>(percentile(measurements.stepNanoseconds, 100.0)));
      const FrameSummary frames = summarizeFrames(measurements);
      std::fprintf(file, "  \"frames\": { \"count\": %zu, \"overlapping\": %zu, \"periodP50\": %llu, \"periodP99\": %llu, \"extractP50\": %llu, \"renderP50\": %llu },\n", frames.count, frames.overlapping, static_cast<unsigned long long>(frames.periodP50), static_cast<unsigned long long>(frames.periodP99), static_cast<unsigned long long>(frames.extractP50), static_cast<unsigned long long>(frames.renderP50));
      std::fprintf(file, "  \"systems\": [");

      const auto systems = engine.systemTimings();

      for (size_t slot = 0; slot < systems.size(); ++slot) {
        const std::vector<uint64_t>& values = measurements.systemNanoseconds[slot];
        std::fprintf(file, "%s\n    { \"name\": \"%.*s\", \"phase\": \"%.*s\", \"ran\": %zu, \"median\": %llu, \"blocks\": %llu, \"busy\": [", slot == 0 ? "" : ",", static_cast<int>(systems[slot].name.size()), systems[slot].name.data(), static_cast<int>(systems[slot].phaseName.size()), systems[slot].phaseName.data(), values.size(), static_cast<unsigned long long>(medianOf(values)), static_cast<unsigned long long>(medianOf(measurements.systemBlocks[slot])));

        for (uint32_t thread = 0; thread < engine.threadCount(); ++thread) {
          const bool took = thread < measurements.systemBusy[slot].size();
          std::fprintf(file, "%s%llu", thread == 0 ? "" : ", ", static_cast<unsigned long long>(took ? medianOf(measurements.systemBusy[slot][thread]) : 0));
        }

        std::fprintf(file, "] }");
      }

      std::fprintf(file, "%s],\n  \"flushes\": [", systems.empty() ? "" : "\n  ");

      const auto flushes = engine.flushTimings();

      for (size_t slot = 0; slot < flushes.size(); ++slot) {
        std::fprintf(file, "%s\n    { \"phase\": \"%.*s\", \"median\": %llu }", slot == 0 ? "" : ",", static_cast<int>(flushes[slot].phaseName.size()), flushes[slot].phaseName.data(), static_cast<unsigned long long>(medianOf(measurements.flushNanoseconds[slot])));
      }

      std::fprintf(file, "%s],\n  \"measures\": %s\n}\n", flushes.empty() ? "" : "\n  ", measuresJson.c_str());
    }

    template <class Tag>
    size_t countOf(oly::ecs::World& world) {
      size_t count = 0;

      world.query<const oly::essentials2d::Position>(oly::ecs::With<Tag>{}).each([&](const oly::essentials2d::Position&) {
        ++count;
      });

      return count;
    }

    // Resident memory of the process, in bytes; -1 where /proc is not there.
    int64_t residentBytes() {
#ifdef __linux__
      std::FILE* file = std::fopen("/proc/self/statm", "r");

      if (file == nullptr) {
        return -1;
      }

      long totalPages = 0;
      long residentPages = 0;
      const int fields = std::fscanf(file, "%ld %ld", &totalPages, &residentPages);
      std::fclose(file);

      return fields == 2 ? static_cast<int64_t>(residentPages) * sysconf(_SC_PAGESIZE) : -1;
#else
      return -1;
#endif
    }

    WaveRecord waveRecordOf(oly::ecs::World& world, uint32_t wave) {
      const oly::ecs::WorldStats stats = oly::ecs::stats(world);
      uint64_t columnBytes = 0;

      for (const oly::ecs::ArchetypeStats& archetype : stats.archetypes) {
        columnBytes += archetype.columnBytes;
      }

      return {wave, stats.archetypeCount, stats.liveEntities, columnBytes, residentBytes(), stats.archetypeRemovals};
    }

    std::string wavesJson(const std::vector<WaveRecord>& waves) {
      std::string json = "[";

      for (size_t index = 0; index < waves.size(); ++index) {
        const WaveRecord& wave = waves[index];
        char text[320];
        std::snprintf(text, sizeof(text), "%s\n    { \"wave\": %u, \"archetypes\": %u, \"liveEntities\": %u, \"columnBytes\": %llu, \"residentBytes\": ", index == 0 ? "" : ",", wave.wave, wave.archetypes, wave.liveEntities, static_cast<unsigned long long>(wave.columnBytes));
        json += text;
        json += wave.residentBytes < 0 ? "null" : std::to_string(wave.residentBytes);
        json += ", \"archetypeRemovals\": " + std::to_string(wave.archetypeRemovals) + " }";
      }

      return json + "\n  ]";
    }

    // chunkSource is "assets" or "naive": the loader the run measured.
    std::string s7SegmentsJson(const Measurements& measurements, const char* hash, const char* chunkSource) {
      const std::vector<uint64_t>& resident = measurements.residentStepNanoseconds;
      const std::vector<uint64_t>& streaming = measurements.streamingStepNanoseconds;
      std::string bytesAfterLap = "[";
      std::string chunksAfterLap = "[";

      for (size_t index = 0; index < measurements.lapSamples.size(); ++index) {
        const LapSample& sample = measurements.lapSamples[index];
        bytesAfterLap += (index == 0 ? "" : ", ") + (sample.residentBytes < 0 ? std::string("null") : std::to_string(sample.residentBytes));
        chunksAfterLap += (index == 0 ? "" : ", ") + std::to_string(sample.liveChunks);
      }

      bytesAfterLap += "]";
      chunksAfterLap += "]";
      char ratio[32] = "null";
      const uint64_t residentP99 = percentileOrZero(resident, 99.0);

      if (!streaming.empty() && residentP99 > 0) {
        std::snprintf(ratio, sizeof(ratio), "%.3f", static_cast<double>(percentileOrZero(streaming, 100.0)) / static_cast<double>(residentP99));
      }

      char text[900];
      std::snprintf(text, sizeof(text), "{ \"worldHash\": \"%s\", \"chunkSource\": \"%s\", \"segments\": { \"resident\": { \"p50\": %llu, \"p99\": %llu, \"max\": %llu }, \"streaming\": { \"p50\": %llu, \"p99\": %llu, \"max\": %llu, \"residentBytesAfterLap\": %s, \"liveChunksAfterLap\": %s } }, \"ratio\": %s }",
                    hash, chunkSource, static_cast<unsigned long long>(percentileOrZero(resident, 50.0)), static_cast<unsigned long long>(residentP99), static_cast<unsigned long long>(percentileOrZero(resident, 100.0)),
                    static_cast<unsigned long long>(percentileOrZero(streaming, 50.0)), static_cast<unsigned long long>(percentileOrZero(streaming, 99.0)), static_cast<unsigned long long>(percentileOrZero(streaming, 100.0)),
                    bytesAfterLap.c_str(), chunksAfterLap.c_str(), ratio);

      return text;
    }

    std::string measuresOf(ScenarioId scenario, oly::ecs::World& world, const oly::app::Engine& engine, const Measurements& measurements) {
      char hash[32];
      std::snprintf(hash, sizeof(hash), "0x%016llx", static_cast<unsigned long long>(worldHash(world)));
      char text[400];

      if (scenario == ScenarioId::S5) {
        std::snprintf(text, sizeof(text), "{ \"worldHash\": \"%s\", \"enemiesLeft\": %zu, \"turrets\": %zu }", hash, countOf<game::Enemy>(world), countOf<game::Turret>(world));

        return text;
      }

      if (scenario == ScenarioId::S7) {
        return s7SegmentsJson(measurements, hash, world.tryResource<NaiveChunkStore>() != nullptr ? "naive" : "assets");
      }

      if (scenario == ScenarioId::S3) {
        std::vector<uint64_t> transitions = measurements.transitionsPerStep;
        std::string flushMedian = "null";
        const auto flushes = engine.flushTimings();

        for (size_t slot = 0; slot < flushes.size() && slot < measurements.flushNanoseconds.size(); ++slot) {
          if (flushes[slot].phase == engine.phaseId<oly::app::UpdateAfter>()) {
            flushMedian = std::to_string(medianOf(measurements.flushNanoseconds[slot]));
          }
        }

        const uint64_t removals = oly::ecs::archetypeRemovalCount(world);
        std::snprintf(text, sizeof(text), "{ \"worldHash\": \"%s\", \"transitionsPerStep\": { \"p50\": %llu, \"max\": %llu }, \"updateAfterFlushMedian\": %s, \"archetypeRemovals\": { \"total\": %llu, \"afterSettling\": %llu } }", hash, static_cast<unsigned long long>(percentile(transitions, 50.0)), static_cast<unsigned long long>(percentile(transitions, 100.0)), flushMedian.c_str(), static_cast<unsigned long long>(removals), static_cast<unsigned long long>(removals - measurements.removalsWhileSettling));

        return text;
      }

      if (scenario == ScenarioId::S6) {
        size_t visited = 0;

        world.query<const oly::essentials2d::Position>().each([&](const oly::essentials2d::Position&) {
          ++visited;
        });

        std::string perEntity = "null";
        const auto systems = engine.systemTimings();

        for (size_t slot = 0; slot < systems.size() && slot < measurements.systemNanoseconds.size(); ++slot) {
          if (systems[slot].name == "propagateTransforms") {
            char number[32];
            std::snprintf(number, sizeof(number), "%.3f", static_cast<double>(medianOf(measurements.systemNanoseconds[slot])) / static_cast<double>(visited));
            perEntity = number;
          }
        }

        std::snprintf(text, sizeof(text), "{ \"worldHash\": \"%s\", \"visitedEntities\": %zu, \"propagateTransformsNanosecondsPerEntity\": %s }", hash, visited, perEntity.c_str());

        return text;
      }

      if (scenario == ScenarioId::S8 || scenario == ScenarioId::S8w) {
        return std::string("{ \"worldHash\": \"") + hash + "\", \"waves\": " + wavesJson(measurements.waves) + " }";
      }

      if (scenario == ScenarioId::S2) {
        std::vector<uint64_t> perStep = measurements.allocationsPerStep;
        uint64_t total = 0;

        for (const uint64_t allocated : perStep) {
          total += allocated;
        }

        std::snprintf(text, sizeof(text), "{ \"worldHash\": \"%s\", \"allocationsPerStep\": { \"p50\": %llu, \"max\": %llu, \"total\": %llu } }", hash, static_cast<unsigned long long>(percentile(perStep, 50.0)), static_cast<unsigned long long>(percentile(perStep, 100.0)), static_cast<unsigned long long>(total));

        return text;
      }

      return "{ \"worldHash\": \"" + std::string(hash) + "\" }";
    }

    std::optional<std::vector<std::byte>> readFileBytes(const std::string& path) {
      File file(std::fopen(path.c_str(), "rb"));

      if (!file) {
        return std::nullopt;
      }

      std::vector<std::byte> bytes;
      std::byte chunk[4096];

      for (size_t count = std::fread(chunk, 1, sizeof(chunk), file.get()); count > 0; count = std::fread(chunk, 1, sizeof(chunk), file.get())) {
        bytes.insert(bytes.end(), chunk, chunk + count);
      }

      if (std::ferror(file.get()) != 0) {
        return std::nullopt;
      }

      return bytes;
    }

    bool writeFileBytes(const std::string& path, std::span<const std::byte> bytes) {
      File file(std::fopen(path.c_str(), "wb"));

      if (!file) {
        return false;
      }

      const bool writeFailed = std::fwrite(bytes.data(), 1, bytes.size(), file.get()) != bytes.size();

      return !(std::fclose(file.release()) != 0) && !writeFailed;
    }

    int closeJson(File& file, const LaunchOptions& options) {
      const bool writeFailed = std::ferror(file.get()) != 0;
      const bool closeFailed = std::fclose(file.release()) != 0;

      if (writeFailed || closeFailed) {
        std::fprintf(stderr, "enxame: cannot write %s\n", options.out.c_str());

        return 1;
      }

      std::printf("wrote %s\n", options.out.c_str());

      return 0;
    }

    size_t liveChunks(oly::ecs::World& world, const oly::app::Engine& engine) {
      if (const NaiveChunkStore* store = world.tryResource<NaiveChunkStore>()) {
        return store->liveChunks();
      }

      return liveChunkCount(engine.assets());
    }

    // Before the clock, so the resident segment loads nothing while it is measured. The asset run also keeps a lease on the
    // tileset for the whole run, so the streaming segment reads chunks only, as the naive store does.
    void loadTheResidentSegment(oly::ecs::World& world, oly::app::Engine& engine) {
      if (NaiveChunkStore* store = world.tryResource<NaiveChunkStore>()) {
        store->setReleasing(false);
        loadEveryChunkOfThePath(*store);

        return;
      }

      ChunkLeases& leases = world.resource<ChunkLeases>();
      leases.setReleasing(false);
      engine.assets().load<game::Tileset>(TilesetPath);
      loadEveryChunkOfThePath(engine.assets(), leases);
    }

    // Outside the clock, both stores drop every chunk, so the first streaming step loads its 7 x 7 chunks from an empty
    // set. The asset server frees them at an apply point run here, not inside the next measured step.
    void startTheStreamingSegment(oly::ecs::World& world, oly::app::Engine& engine) {
      if (NaiveChunkStore* store = world.tryResource<NaiveChunkStore>()) {
        store->clear();
        store->setReleasing(true);

        return;
      }

      ChunkLeases& leases = world.resource<ChunkLeases>();
      leases.releaseAll(engine.assets());
      leases.setReleasing(true);
      engine.assets().update();
    }

    // The first lap is the resident segment; its end is the only moment the store changes mode, outside the clock.
    void recordStreamingStep(oly::ecs::World& world, oly::app::Engine& engine, uint32_t step, uint64_t nanoseconds, Measurements& measurements) {
      const uint32_t residentSteps = workloads::S7ResidentLaps * workloads::S7StepsPerLap;

      if (step < residentSteps) {
        measurements.residentStepNanoseconds.push_back(nanoseconds);

        if (step + 1 == residentSteps) {
          startTheStreamingSegment(world, engine);
        }

        return;
      }

      measurements.streamingStepNanoseconds.push_back(nanoseconds);

      if (measurements.streamingStepNanoseconds.size() % workloads::S7StepsPerLap == 0) {
        measurements.lapSamples.push_back({residentBytes(), liveChunks(world, engine)});
      }
    }

    oly::app::EngineConfig engineConfigOf(const LaunchOptions& options) {
      oly::app::EngineConfig config;
      config.threadCount = options.threads;
      config.archetypeIdleCollections = options.archetypeIdle.value_or(config.archetypeIdleCollections);
      config.pipelined = options.pipelined;

      return config;
    }

    struct Instance {
      oly::ecs::World world;
      oly::app::Engine engine;

      explicit Instance(const LaunchOptions& options)
        : engine(world, engineConfigOf(options)) {
        oly::app::setUpGame(engine);
      }
    };

    struct SaveSample {
      uint64_t saveNanoseconds = 0;
      uint64_t restoreNanoseconds = 0;
      uint64_t bytes = 0;
      bool restoredLikeSaved = false;
    };

    // The scenario's world, run to the end of its own warmup; its frames are measured when `measurements` is given.
    void runToEndOfWarmup(ScenarioId scenario, uint32_t size, Instance& instance, bool timing, Measurements* measurements) {
      configureScenario(scenario, size, instance.engine);
      createWorld(scenario, size, instance.engine);
      instance.engine.setTimingEnabled(timing);
      instance.engine.frame(0.0);

      for (uint32_t frame = 1; frame <= scenarioInfo(scenario).run.warmup; ++frame) {
        const auto start = std::chrono::steady_clock::now();
        instance.engine.frame(static_cast<double>(frame) / 60.0);
        const uint64_t elapsed = nanosecondsSince(start);

        if (measurements != nullptr) {
          measurements->stepNanoseconds.push_back(elapsed);

          if (timing) {
            record(instance.engine, *measurements);
          }
        }
      }
    }

    // Saves `source`, then restores the save into a fresh World and Engine configured like it.
    SaveSample sampleSave(ScenarioId scenario, uint32_t size, Instance& source, const LaunchOptions& options) {
      SaveSample sample;
      auto start = std::chrono::steady_clock::now();
      const std::vector<std::byte> bytes = source.engine.save();
      sample.saveNanoseconds = nanosecondsSince(start);
      sample.bytes = bytes.size();

      Instance target(options);
      configureScenario(scenario, size, target.engine);
      start = std::chrono::steady_clock::now();
      const oly::app::LoadReport report = target.engine.restore(bytes);
      sample.restoreNanoseconds = nanosecondsSince(start);
      sample.restoredLikeSaved = report.loaded() && worldHash(target.world) == worldHash(source.world);

      return sample;
    }

    std::string sampleJson(const SaveSample& sample) {
      char text[160];
      std::snprintf(text, sizeof(text), "{ \"saveNanoseconds\": %llu, \"restoreNanoseconds\": %llu, \"bytes\": %llu }", static_cast<unsigned long long>(sample.saveNanoseconds), static_cast<unsigned long long>(sample.restoreNanoseconds), static_cast<unsigned long long>(sample.bytes));

      return text;
    }

    // S4: the horde of S1 at the given size and the factory of S2, each saved and restored once.
    int runSaveMeasurement(const LaunchOptions& options, File& file) {
      const ScenarioInfo& info = scenarioInfo(ScenarioId::S4);
      Measurements measurements;
      Instance horde(options);
      runToEndOfWarmup(ScenarioId::S1, *options.size, horde, options.timing, &measurements);
      const SaveSample hordeSample = sampleSave(ScenarioId::S1, *options.size, horde, options);
      Instance factory(options);
      runToEndOfWarmup(ScenarioId::S2, workloads::S4FactorySize, factory, options.timing, nullptr);
      const SaveSample factorySample = sampleSave(ScenarioId::S2, workloads::S4FactorySize, factory, options);

      if (!hordeSample.restoredLikeSaved || !factorySample.restoredLikeSaved) {
        std::fprintf(stderr, "enxame: a restored world does not hash like the saved one\n");

        return 1;
      }

      writeJson(file.get(), options, info, info.run, horde.engine, measurements, "{ \"horde\": " + sampleJson(hordeSample) + ", \"factory\": " + sampleJson(factorySample) + " }");

      return closeJson(file, options);
    }

    // The trace is written to <file>.tmp and renamed over its file, so a failed write leaves no partial trace; the destructor removes what is left of the temporary file.
    class TraceTemporary {
     private:
      std::filesystem::path path_;

     public:
      explicit TraceTemporary(const std::string& trace)
        : path_(trace + ".tmp") {}

      TraceTemporary(const TraceTemporary&) = delete;
      TraceTemporary& operator=(const TraceTemporary&) = delete;

      ~TraceTemporary() {
        std::error_code error;

        std::filesystem::remove(path_, error);
      }

      bool openable() const {
        return static_cast<bool>(std::ofstream(path_));
      }

      bool commit(const oly::profiler::Plugin& profiler, const std::string& trace) const {
        if (!profiler.writeTrace(path_)) {
          return false;
        }

        std::error_code error;

        std::filesystem::rename(path_, trace, error);

        return !error;
      }
    };
  }

  int runHeadless(const LaunchOptions& options) {
    if (!checkScenario(*options.scenario, options.size)) {
      return 64;
    }

    const ScenarioInfo& info = scenarioInfo(*options.scenario);
    const RunLength run = options.steps ? RunLength{0, *options.steps} : info.run;

    if (options.saveAt && (*options.saveAt == 0 || *options.saveAt > run.warmup + run.steps)) {
      std::fprintf(stderr, "enxame: --save-at must be between 1 and %u, the last frame\n", run.warmup + run.steps);

      return 64;
    }

    std::optional<std::vector<std::byte>> saved;

    if (!options.restore.empty()) {
      saved = readFileBytes(options.restore);

      if (!saved) {
        std::fprintf(stderr, "enxame: cannot read %s\n", options.restore.c_str());

        return 1;
      }
    }

    if (options.hashTrace && *options.scenario == ScenarioId::S4) {
      std::fprintf(stderr, "enxame: --hash-trace is not supported for S4\n");

      return 64;
    }

    if (options.trace && *options.scenario == ScenarioId::S4) {
      std::fprintf(stderr, "enxame: --trace is not supported for S4\n");

      return 64;
    }

    File hashTrace;

    if (options.hashTrace) {
      hashTrace.reset(std::fopen(options.hashTrace->c_str(), "w"));

      if (!hashTrace) {
        std::fprintf(stderr, "enxame: cannot write %s\n", options.hashTrace->c_str());

        return 1;
      }
    }

    // The trace is written after the run, so its folder is tried first: a run that cannot write it writes nothing at all.
    std::optional<TraceTemporary> traceTemporary;

    if (options.trace) {
      traceTemporary.emplace(*options.trace);

      if (!traceTemporary->openable()) {
        std::fprintf(stderr, "enxame: cannot write %s\n", options.trace->c_str());

        return 1;
      }
    }

    File file(std::fopen(options.out.c_str(), "w"));

    if (!file) {
      std::fprintf(stderr, "enxame: cannot write %s\n", options.out.c_str());

      return 1;
    }

    if (*options.scenario == ScenarioId::S4) {
      return runSaveMeasurement(options, file);
    }

    Instance instance(options);
    oly::ecs::World& world = instance.world;
    oly::app::Engine& engine = instance.engine;
    const bool streaming = *options.scenario == ScenarioId::S7;
    configureScenario(*options.scenario, *options.size, engine, assetDirectoryOf(options), options.naiveChunks ? ChunkSource::NaiveStore : ChunkSource::AssetServer);

    if (options.renderWorkload) {
      addRenderWorkload(engine, *options.size);
    }

    uint32_t restoredFrame = 0;

    if (saved) {
      const oly::app::LoadReport report = engine.restore(*saved);

      if (!report.loaded()) {
        std::fprintf(stderr, "enxame: cannot restore %s: %s\n", options.restore.c_str(), report.refusal.c_str());

        return 1;
      }

      restoredFrame = static_cast<uint32_t>(std::llround(engine.time() * 60.0));

      if (!options.resave.empty() && !writeFileBytes(options.resave, engine.save())) {
        std::fprintf(stderr, "enxame: cannot write %s\n", options.resave.c_str());

        return 1;
      }
    } else {
      createWorld(*options.scenario, *options.size, engine);
    }

    engine.setTimingEnabled(options.timing);

    if (options.trace) {
      engine.plugin<oly::profiler::Plugin>().start();
    }

    Measurements measurements;

    if (streaming) {
      loadTheResidentSegment(world, engine);
    }

    // A restored engine has no previous time, so this call only takes the time of the frame it resumes from.
    engine.frame(static_cast<double>(restoredFrame) / 60.0);

    const uint64_t settlingSteps = 2ull * engineConfigOf(options).archetypeIdleCollections;
    // These read the World after every frame, so the pipelined run waits for the steps first. The others read it once, at the end.
    const bool readsWorldEachFrame = streaming || hashTrace || *options.scenario == ScenarioId::S3 || *options.scenario == ScenarioId::S8 || *options.scenario == ScenarioId::S8w;
    uint32_t nextClick = 0;
    std::optional<std::chrono::steady_clock::time_point> previousStart;

    for (uint32_t frame = restoredFrame + 1; frame <= run.warmup + run.steps; ++frame) {
      const bool clicking = *options.scenario == ScenarioId::S5 && nextClick < workloads::S5ClickCount && workloads::s5ClickAt(nextClick).step + 1 == frame;

      if (clicking) {
        const workloads::Click click = workloads::s5ClickAt(nextClick++);
        engine.hostInput().pointerMove(click.screenX, click.screenY);
        engine.hostInput().buttonDown(oly::input::MouseButton::Left);
      }

      const uint64_t allocationsBefore = allocationCount();
      const auto start = std::chrono::steady_clock::now();
      engine.frame(static_cast<double>(frame) / 60.0);
      const uint64_t elapsed = nanosecondsSince(start);
      const uint64_t allocated = allocationCount() - allocationsBefore;

      if (clicking) {
        engine.hostInput().buttonUp(oly::input::MouseButton::Left);
      }

      if (readsWorldEachFrame) {
        engine.waitForSimulation();
      }

      if (frame > run.warmup) {
        measurements.stepNanoseconds.push_back(elapsed);
        measurements.allocationsPerStep.push_back(allocated);

        if (options.timing) {
          measurements.frameTimings.push_back(engine.frameTiming());

          if (previousStart) {
            measurements.framePeriods.push_back(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(start - *previousStart).count()));
          }
        }

        if (streaming) {
          recordStreamingStep(world, engine, frame - 1, elapsed, measurements);
        }

        if (*options.scenario == ScenarioId::S3) {
          measurements.transitionsPerStep.push_back(world.resource<StatusToggles>().lastStep);
        }

        if (options.timing) {
          record(engine, measurements);
        }
      }

      if (*options.scenario == ScenarioId::S3 && (settlingSteps == 0 || frame <= settlingSteps)) {
        measurements.removalsWhileSettling = oly::ecs::archetypeRemovalCount(world);
      }

      if ((*options.scenario == ScenarioId::S8 || *options.scenario == ScenarioId::S8w) && world.resource<::waves::WaveClock>().wavesCompleted > measurements.waves.size()) {
        measurements.waves.push_back(waveRecordOf(world, world.resource<::waves::WaveClock>().wavesCompleted));
      }

      if (hashTrace) {
        // The number is the frame, which is the step only when there is no warmup and no --restore.
        std::fprintf(hashTrace.get(), "%u 0x%016llx\n", frame, static_cast<unsigned long long>(worldHash(world)));
      }

      previousStart = start;

      if (options.saveAt && frame == *options.saveAt) {
        if (!writeFileBytes(options.save, engine.save())) {
          std::fprintf(stderr, "enxame: cannot write %s\n", options.save.c_str());

          return 1;
        }

        break;
      }
    }

    engine.waitForSimulation();

    if (streaming && !measurements.streamingStepNanoseconds.empty() && measurements.lapSamples.size() < workloads::S7StreamingLaps) {
      measurements.lapSamples.push_back({residentBytes(), liveChunks(world, engine)});
    }

    writeJson(file.get(), options, info, run, engine, measurements, measuresOf(*options.scenario, world, engine, measurements));

    if (hashTrace) {
      const bool traceWriteFailed = std::ferror(hashTrace.get()) != 0;
      const bool traceCloseFailed = std::fclose(hashTrace.release()) != 0;

      if (traceWriteFailed || traceCloseFailed) {
        std::fprintf(stderr, "enxame: cannot write %s\n", options.hashTrace->c_str());

        return 1;
      }
    }

    if (options.trace && !traceTemporary->commit(engine.plugin<oly::profiler::Plugin>(), *options.trace)) {
      std::fprintf(stderr, "enxame: cannot write %s\n", options.trace->c_str());

      return 1;
    }

    return closeJson(file, options);
  }
}
