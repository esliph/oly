// Death cases: each contract violation must fire OLY_ASSERT, so this only exists with asserts enabled.
// Usage: contract_death <case>. Exits with 0 only if the assert fires with all the required substrings.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "oly/core/assert.hpp"
#include "oly/core/id_registry.hpp"
#include "oly/core/job_pool.hpp"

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

  void registryCollision() {
    oly::core::IdRegistry registry;

    registry.resolve(0x1234, "a::A");

    registry.resolve(0x1234, "b::B");
  }

#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
  void jobPoolNeedsThreads() {
    oly::core::JobPool pool(2);
  }
#else
  void jobPoolTooManyThreads() {
    oly::core::JobPool pool(100000);
  }
#endif

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };

}

int main(int argumentCount, char** arguments) {
  static const std::vector<Case> cases = {
    {"registry_collision", registryCollision, {"resolve", "a::A", "b::B"}},
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    {"job_pool_needs_threads", jobPoolNeedsThreads, {"JobPool", "needs threads"}},
#else
    {"job_pool_too_many_threads", jobPoolTooManyThreads, {"JobPool", "exceeds the limit"}},
#endif
  };

  if (argumentCount != 2) {
    std::fprintf(stderr, "usage: core_contract_death <case>\n");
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
