#include <atomic>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <thread>

#include "oly/app/build_info.hpp"
#include "oly/native_host/crash_handler.hpp"
#include "oly/native_host/detail/crash_log.hpp"

namespace oly::app {

  const BuildInfo& buildInfo() noexcept {
    static constexpr BuildInfo info{"crash_child", "1.2.3", "0.2.0", "0123456789abcdef0123456789abcdef01234567", true};
    return info;
  }

}

namespace {

  oly::native_host::detail::CrashTime fixedTime() noexcept {
    return {2026, 12, 17, 14, 5, 34};
  }

  [[gnu::noinline]] void writeThroughNull() {
    volatile int* pointer = nullptr;

    *pointer = 1;
  }

  [[gnu::noinline]] void crashOnPurpose() {
    writeThroughNull();
  }

  // The bound is a volatile, so the compiler cannot see that the recursion never ends.
  volatile int recursionLimit = 1 << 30;

  [[gnu::noinline]] int recurse(int depth) {
    volatile char padding[1024];
    padding[0] = static_cast<char>(depth);

    if (depth > recursionLimit) {
      return depth;
    }

    return recurse(depth + 1) + padding[0];
  }

  void crashTogether() {
    static std::atomic<int> arrived{0};

    ++arrived;

    while (arrived.load() < 2) {
    }

    crashOnPurpose();
  }

}

int main(int argumentCount, char** arguments) {
  const char* mode = argumentCount > 1 ? arguments[1] : "main";

  if (std::strcmp(mode, "same_second") == 0) {
    oly::native_host::detail::crashClock = &fixedTime;
  }

  oly::native_host::installCrashHandler();
  oly::native_host::installCrashHandler();

  if (std::strcmp(mode, "pool") == 0) {
    std::thread thread(crashOnPurpose);

    thread.join();
  } else if (std::strcmp(mode, "abort") == 0) {
    std::abort();
  } else if (std::strcmp(mode, "terminate") == 0) {
    std::terminate();
  } else if (std::strcmp(mode, "overflow") == 0) {
    return recurse(0);
  } else if (std::strcmp(mode, "two_threads") == 0) {
    std::thread first(crashTogether);
    std::thread second(crashTogether);

    first.join();
    second.join();
  } else {
    crashOnPurpose();
  }

  return 0;
}
