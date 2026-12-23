// Same protocol as the ecs contract_death: each case breaks one contract of the profiler and must trigger OLY_ASSERT with the
// required substrings.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/core/assert.hpp"
#include "oly/profiler/plugin.hpp"

namespace {

  const std::vector<const char*>* g_required = nullptr;

  void handler(const char* message) noexcept {
    std::fprintf(stderr, "%s\n", message);

    if (g_required) {
      for (const char* needle : *g_required) {
        if (!std::strstr(message, needle)) {
          std::fprintf(stderr, "message missing the required substring: \"%s\"\n", needle);
          std::fflush(stderr);
          std::_Exit(2);
        }
      }
    }

    std::fflush(stderr);
    std::_Exit(0);
  }

  void timingOff() {
    oly::ecs::World world;
    oly::app::Engine engine(world);

    engine.installPlugin<oly::profiler::Plugin>().start();
    engine.frame(0.0);
    engine.frame(1.0 / 60);

    engine.setTimingEnabled(false);
    engine.frame(2.0 / 60);
  }

  void timingRestarted() {
    oly::ecs::World world;
    oly::app::Engine engine(world);

    engine.installPlugin<oly::profiler::Plugin>().start();
    engine.frame(0.0);
    engine.frame(1.0 / 60);

    engine.setTimingEnabled(false);
    engine.setTimingEnabled(true);
    engine.frame(2.0 / 60);
  }

  void startAfterFirstFrame() {
    oly::ecs::World world;
    oly::app::Engine engine(world);
    oly::profiler::Plugin& profiler = engine.installPlugin<oly::profiler::Plugin>();

    engine.frame(0.0);

    profiler.start();
  }

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };

}

int main(int argumentCount, char** arguments) {
  static const std::vector<Case> cases = {
    {"profiler_timing_off", timingOff, {"profiler", "timing turned off"}},
    {"profiler_timing_restarted", timingRestarted, {"profiler", "timing turned off"}},
    {"profiler_start_after_first_frame", startAfterFirstFrame, {"profiler::Plugin::start", "first frame"}},
  };

  if (argumentCount != 2) {
    std::fprintf(stderr, "usage: contract_death <case>\n");
    return 64;
  }

  for (const Case& testCase : cases) {
    if (std::strcmp(testCase.name, arguments[1]) != 0) {
      continue;
    }

    g_required = &testCase.required;
    oly::core::setAssertHandler(&handler);
    testCase.run();
    std::fprintf(stderr, "assert did not fire\n");

    return 1;
  }

  std::fprintf(stderr, "unknown case: %s\n", arguments[1]);

  return 64;
}
