#include <cstdio>

#include "command_line.hpp"
#include "headless.hpp"
#include "scenario.hpp"

int main(int argumentCount, char** arguments) {
  const std::optional<enxame::LaunchOptions> options = enxame::parseCommandLine(argumentCount, arguments);

  if (!options) {
    return 64;
  }

  if (options->list) {
    for (const enxame::ScenarioId scenario : enxame::listedScenarios()) {
      const enxame::ScenarioInfo& info = enxame::scenarioInfo(scenario);

      for (const uint32_t size : info.sizes) {
        std::printf("%.*s %u\n", static_cast<int>(info.name.size()), info.name.data(), size);
      }
    }

    return 0;
  }

  if (!options->headless) {
    std::fprintf(stderr, "the web build runs only --headless\n");
    return 64;
  }

  return enxame::runHeadless(*options);
}
