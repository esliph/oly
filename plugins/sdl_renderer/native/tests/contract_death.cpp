// Each case violates a contract of the device and must trigger OLY_ASSERT with the required substrings; it only exists with
// asserts enabled. Same protocol as the ecs contract_death.
#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "oly/app/host_devices.hpp"
#include "oly/core/assert.hpp"
#include "oly/sdl_renderer/device.hpp"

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

  class DeathWindow final : public oly::app::HostWindow {
   private:
    SDL_Window* window_;

   public:
    DeathWindow()
      : window_(nullptr) {
      if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        throw std::runtime_error(SDL_GetError());
      }

      window_ = SDL_CreateWindow("death", 32, 32, 0);

      if (window_ == nullptr) {
        throw std::runtime_error(SDL_GetError());
      }
    }

    void* nativeHandle() const noexcept override {
      return window_;
    }

    oly::app::Extent pixelSize() const noexcept override {
      return {32, 32};
    }

    oly::app::Extent logicalSize() const noexcept override {
      return {32, 32};
    }

    void setLogicalSize(oly::app::Extent) override {}
  };

  struct IgnoringReceiver final : oly::app::FrameReceiver {
    void receive(const oly::app::FrameImage&) override {}
  };

  void setReceiverTwice() {
    DeathWindow window;
    oly::sdl_renderer::Device device(window);
    IgnoringReceiver receiver;

    device.setFrameReceiver(&receiver);
    device.setFrameReceiver(&receiver);
  }

  struct Case {
    const char* name;
    void (*run)();
    std::vector<const char*> required;
  };

}

int main(int argumentCount, char** arguments) {
  static const std::vector<Case> cases = {
    {"set_receiver_twice", setReceiverTwice, {"setFrameReceiver: a receiver is already set"}},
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
