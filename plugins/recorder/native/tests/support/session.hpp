#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <utility>

#include "fake_device.hpp"
#include "oly/app/engine.hpp"
#include "oly/recorder/plugin.hpp"

namespace recorder_testing {

  // An empty folder of the test `name`, under the temporary folder of the system.
  inline std::filesystem::path scratchFolder(const char* name) {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "oly_recorder" / name;

    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);

    return folder;
  }

  inline std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);

    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  }

  inline void provideFakeDevice(oly::app::Engine& engine) {
    engine.provideFrameService<oly::app::GpuDevice, FakeDevice>("fake", [](oly::app::Engine&) { return std::make_unique<FakeDevice>(); });
  }

  // An Engine with a FakeDevice and the recorder, at 10 frames per second, each worth one fixed step at the default config.
  struct Session {
    oly::ecs::World world;
    oly::app::Engine engine;
    uint32_t frames = 0;

    explicit Session(oly::recorder::Config config, oly::app::EngineConfig engineConfig = {.fixedHz = 10.0})
      : engine(world, std::move(engineConfig)) {
      provideFakeDevice(engine);
      engine.installPlugin<oly::recorder::Plugin>(std::move(config));
    }

    FakeDevice& device() {
      engine.frameService<oly::app::GpuDevice>();

      return engine.frameResource<FakeDevice>();
    }

    oly::recorder::Plugin& recorder() {
      return engine.plugin<oly::recorder::Plugin>();
    }

    void frame(uint32_t count = 1) {
      for (uint32_t index = 0; index < count; ++index) {
        engine.frame(frames++ / 10.0);
      }
    }
  };

}
