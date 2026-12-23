#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "scenario.hpp"

namespace enxame {

  struct LaunchOptions {
    bool headless = false;
    bool list = false;
    std::optional<ScenarioId> scenario;
    std::optional<uint32_t> size;
    std::optional<uint32_t> steps; // tests only: warmup 0 and this many steps
    uint32_t threads = 0; // the Engine's threadCount: 0 is the machine's cores
    std::optional<uint32_t> archetypeIdle; // the Engine's archetypeIdleCollections, its default when absent
    std::optional<uint32_t> saveAt; // save after this frame, then stop
    std::string save; // where --save-at writes
    std::string restore; // a save to resume from, instead of a new world
    std::string resave; // where to write the save again right after --restore, before any frame
    bool timing = true;
    std::string commit;
    std::string out;
    std::string writeAssets; // writes the asset files of S7 into this folder, then stops
    std::string assets; // where S7 and the playable game read them; <executable folder>/assets when empty
    bool pipelined = false; // the Engine's EngineConfig::pipelined: the steps run on the simulation thread
    bool renderWorkload = false; // adds the CPU render workload: the sprite snapshot and writeVertices in Render
    bool naiveChunks = false; // S7 reads its chunks with the naive store of its baseline, not the asset server
    std::string frameReport; // where the window writes its frame times, when not empty
    std::optional<std::string> hashTrace; // where headless writes "<frame> <worldHash>" after every frame, warmup included (S4 refuses it)
    std::optional<std::string> trace; // where headless writes the profiler's Perfetto trace of the kept frames, after the run (needs timing on)
    std::vector<char*> passThrough; // argv[0] and the arguments Enxame does not know, for runGame
  };

  // std::nullopt after printing the reason and the usage to stderr (exit 64).
  std::optional<LaunchOptions> parseCommandLine(int argumentCount, char** arguments);

  // --assets, or the assets folder beside the executable.
  std::string assetDirectoryOf(const LaunchOptions& options);

}
