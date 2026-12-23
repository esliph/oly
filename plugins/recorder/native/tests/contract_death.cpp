// Each case violates a contract of the recorder and must trigger OLY_ASSERT with the required substrings; it only exists with
// asserts enabled. Same protocol as the ecs contract_death.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/core/assert.hpp"
#include "oly/recorder/event_log.hpp"
#include "oly/recorder/plugin.hpp"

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

  void install(oly::recorder::Config config) {
    oly::ecs::World world;
    oly::app::Engine engine(world);

    engine.installPlugin<oly::recorder::Plugin>(std::move(config));
  }

  void rateZero() {
    install({.framesPerSecond = 0});
  }

  void rateTooLow() {
    install({.framesPerSecond = 11});
  }

  void stillNegative() {
    install({.stillSeconds = {-1.0}, .stillFolder = "stills"});
  }

  void stillNotFinite() {
    install({.stillSeconds = {std::numeric_limits<double>::infinity()}, .stillFolder = "stills"});
  }

  void stillSameName() {
    install({.stillSeconds = {1.001, 1.004}, .stillFolder = "stills"});
  }

  void stillNoFolder() {
    install({.stillSeconds = {1.0}});
  }

  void runOptionsNegative() {
    oly::recorder::runOptions({}, -1.0);
  }

  void addName(const char* name) {
    oly::recorder::EventLog log;

    log.add(name);
  }

  void eventNameEmpty() {
    addName("");
  }

  void eventNameComma() {
    addName("a,b");
  }

  void eventNameQuote() {
    addName("a\"b");
  }

  void eventNameLineBreak() {
    addName("a\nb");
  }

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };

  constexpr const char* BadName = "is empty or holds a comma, a quote or a line break";

}

int main(int argumentCount, char** arguments) {
  static const std::vector<Case> cases = {
    {"rate_zero", rateZero, {"recorder: framesPerSecond must be above 0"}},
    {"rate_too_low", rateTooLow, {"recorder: framesPerSecond=11 needs", "maxStepsPerFrame is 5"}},
    {"still_negative", stillNegative, {"recorder: stillSeconds holds"}},
    {"still_not_finite", stillNotFinite, {"recorder: stillSeconds holds"}},
    {"still_same_name", stillSameName, {"have the same file name still_0001.00.png"}},
    {"still_no_folder", stillNoFolder, {"recorder: stillSeconds is set and stillFolder is empty"}},
    {"run_options_negative", runOptionsNegative, {"runOptions: seconds=-1 is not finite and at least 0"}},
    {"event_name_empty", eventNameEmpty, {"EventLog::add: name", BadName}},
    {"event_name_comma", eventNameComma, {"EventLog::add: name", BadName}},
    {"event_name_quote", eventNameQuote, {"EventLog::add: name", BadName}},
    {"event_name_line_break", eventNameLineBreak, {"EventLog::add: name", BadName}},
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
