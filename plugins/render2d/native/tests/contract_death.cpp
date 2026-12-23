// Each case violates a contract of the triangle list or of the device and must trigger OLY_ASSERT with the required substrings; it only
// exists with asserts enabled. Same protocol as the ecs contract_death.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/app/host_devices.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/core/assert.hpp"
#include "oly/ecs/world.hpp"
#include "oly/essentials2d/plugin.hpp"
#include "oly/native_host/window.hpp"
#include "oly/render2d/plugin.hpp"
#include "oly/render2d/triangles.hpp"

namespace {

  using oly::render2d::TriangleList;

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

  void addBatchPastIndices(oly::app::ExtractInto<TriangleList> triangles) {
    triangles->vertices.resize(3);
    triangles->indices = {0, 1, 2};
    triangles->batches.push_back({{}, 1, 3, 0, oly::render2d::Blend::Alpha, oly::render2d::Sampling::Nearest, oly::render2d::Space::World});
  }

  void addIndexPastVertices(oly::app::ExtractInto<TriangleList> triangles) {
    triangles->vertices.resize(3);
    triangles->indices = {0, 1, 3};
    triangles->batches.push_back({{}, 0, 3, 0, oly::render2d::Blend::Alpha, oly::render2d::Sampling::Nearest, oly::render2d::Space::World});
  }

  template <auto Writer>
  void runFrame() {
    oly::ecs::World world;
    oly::app::Engine engine(world);

    engine.installPlugin<oly::essentials2d::Plugin>();
    engine.installPlugin<oly::render2d::Plugin>();
    engine.addSystem<Writer>(oly::app::Extract{}, "writer");

    engine.frame(0.0);
  }

  struct IgnoringReceiver final : oly::app::FrameReceiver {
    void receive(const oly::app::FrameImage&) override {}
  };

  void setReceiverTwice() {
    oly::ecs::World world;
    oly::app::Engine engine(world);
    IgnoringReceiver receiver;

    oly::native_host::installWindow(engine, oly::native_host::Window({"death", 32, 32}));
    engine.installPlugin<oly::render2d::Plugin>();

    oly::app::GpuDevice& device = *engine.frameService<oly::app::GpuDevice>();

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
    {"triangle_batch_past_indices", runFrame<&addBatchPastIndices>, {"checkTriangles:", "firstIndex"}},
    {"triangle_index_past_vertices", runFrame<&addIndexPastVertices>, {"checkTriangles:", "vertex"}},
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
