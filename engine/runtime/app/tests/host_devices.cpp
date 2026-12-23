#include "oly/app/host_devices.hpp"

#include <doctest/doctest.h>

#include <memory>
#include <string>
#include <vector>

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"

using oly::app::DisplaySettings;
using oly::app::Engine;
using oly::app::EngineConfig;
using oly::app::FrameRes;
using oly::app::GpuDevice;
using oly::app::letterbox;
using oly::app::Render;
using oly::app::Viewport;

namespace {

  struct DeviceLog {
    std::vector<std::string> events;
    bool acceptFrames = true;
  };

  struct RecordingDevice : GpuDevice {
    DeviceLog& log;
    bool vsyncEnabled = true;

    explicit RecordingDevice(DeviceLog& log)
      : log(log) {}

    bool beginFrame() override {
      log.events.push_back("begin");

      return log.acceptFrames;
    }

    void present() override {}

    void setFrameReceiver(oly::app::FrameReceiver*) override {}

    void setVsync(bool enabled) override {
      log.events.push_back(enabled ? "vsync on" : "vsync off");
      vsyncEnabled = enabled;
    }

    bool vsync() const override {
      return vsyncEnabled;
    }
  };

  struct Script {
    std::vector<bool> writes;
  };

  void writeDisplay(FrameRes<DisplaySettings> display, FrameRes<Script> script) {
    for (const bool vsync : script->writes) {
      display->vsync = vsync;
    }

    script->writes.clear();
  }

  struct DeviceFixture {
    DeviceLog log;
    oly::ecs::World world;
    Engine engine;
    Script& script;
    double now = 0.0;

    explicit DeviceFixture(DisplaySettings display = {})
      : engine(world, EngineConfig{.display = display}),
        script(engine.insertFrameResource(Script{})) {
      engine.provideFrameService<GpuDevice, RecordingDevice>("recording", [this](Engine&) { return std::make_unique<RecordingDevice>(log); });
      engine.addSystem<&writeDisplay>(Render{}, "writeDisplay");
    }

    void frame() {
      engine.frame(now);
      now += 1.0 / 60;
    }

    DisplaySettings& display() {
      return engine.frameResource<DisplaySettings>();
    }
  };

}

TEST_CASE("letterbox fills a window of the same aspect") {
  const Viewport viewport = letterbox({1280, 720}, {640, 360});

  CHECK(viewport.x == 0.0f);
  CHECK(viewport.y == 0.0f);
  CHECK(viewport.width == 1280.0f);
  CHECK(viewport.height == 720.0f);
}

TEST_CASE("letterbox centers the logical area in a wider window") {
  const Viewport viewport = letterbox({1280, 720}, {640, 480});

  CHECK(viewport.x == 160.0f);
  CHECK(viewport.y == 0.0f);
  CHECK(viewport.width == 960.0f);
  CHECK(viewport.height == 720.0f);
}

TEST_CASE("letterbox centers the logical area in a taller window") {
  const Viewport viewport = letterbox({640, 480}, {640, 360});

  CHECK(viewport.x == 0.0f);
  CHECK(viewport.y == 60.0f);
  CHECK(viewport.width == 640.0f);
  CHECK(viewport.height == 360.0f);
}

TEST_CASE("letterbox floors the fitted side and keeps a half-pixel offset") {
  const Viewport viewport = letterbox({1001, 500}, {640, 360});

  CHECK(viewport.width == 888.0f);
  CHECK(viewport.height == 500.0f);
  CHECK(viewport.x == 56.5f);
}

TEST_CASE("letterbox of a minimized window is empty") {
  const Viewport viewport = letterbox({0, 0}, {640, 360});

  CHECK(viewport.width == 0.0f);
  CHECK(viewport.height == 0.0f);
}

TEST_CASE("EngineConfig::display is the initial DisplaySettings") {
  DeviceFixture fixture({.vsync = false});

  CHECK_FALSE(fixture.display().vsync);

  fixture.frame();

  CHECK(fixture.log.events == std::vector<std::string>{"vsync off", "begin"});
}

TEST_CASE("a change of DisplaySettings::vsync reaches the device once, before the next beginFrame") {
  DeviceFixture fixture;

  fixture.frame();
  fixture.log.events.clear();
  fixture.display().vsync = false;

  fixture.frame();

  CHECK(fixture.log.events == std::vector<std::string>{"vsync off", "begin"});
}

TEST_CASE("vsync written twice in one frame reaches the device once with the last value") {
  DeviceFixture fixture;

  fixture.frame();

  fixture.script.writes = {false, true};
  fixture.frame();
  fixture.log.events.clear();

  fixture.frame();

  CHECK(fixture.log.events == std::vector<std::string>{"begin"});

  fixture.script.writes = {true, false};
  fixture.frame();
  fixture.log.events.clear();

  fixture.frame();

  CHECK(fixture.log.events == std::vector<std::string>{"vsync off", "begin"});
}

TEST_CASE("no change of vsync, no call") {
  DeviceFixture fixture;

  fixture.frame();
  fixture.frame();
  fixture.frame();

  CHECK(fixture.log.events == std::vector<std::string>{"vsync on", "begin", "begin", "begin"});
}

TEST_CASE("a frame the device skips still takes the vsync request") {
  DeviceFixture fixture;

  fixture.frame();
  fixture.log.events.clear();

  fixture.display().vsync = false;
  fixture.log.acceptFrames = false;

  fixture.frame();

  CHECK(fixture.log.events == std::vector<std::string>{"vsync off", "begin"});

  fixture.log.events.clear();
  fixture.log.acceptFrames = true;

  fixture.frame();

  CHECK(fixture.log.events == std::vector<std::string>{"begin"});
}

TEST_CASE("a headless engine keeps DisplaySettings and applies nothing") {
  oly::ecs::World world;
  Engine engine(world, EngineConfig{.display = {.vsync = false}});

  engine.frame(0.0);
  engine.frame(1.0 / 60);

  CHECK_FALSE(engine.frameResource<DisplaySettings>().vsync);
}

// A web build has no threads: a pipelined engine exists on native only.
#if !defined(__EMSCRIPTEN__)
TEST_CASE("a pipelined engine passes a vsync change to the device once, and nothing without a change") {
  DeviceLog log;
  oly::ecs::World world;
  Engine engine(world, EngineConfig{.threadCount = 2, .pipelined = true, .display = {}});

  engine.provideFrameService<GpuDevice, RecordingDevice>("recording", [&log](Engine&) { return std::make_unique<RecordingDevice>(log); });

  double now = 0.0;

  const auto frame = [&] {
    now += 1.0 / 60;
    engine.frame(now);
    engine.waitForSimulation();
  };

  frame();
  frame();

  CHECK(log.events == std::vector<std::string>{"vsync on", "begin", "begin"});

  log.events.clear();
  engine.frameResource<DisplaySettings>().vsync = false;

  frame();
  frame();

  CHECK(log.events == std::vector<std::string>{"vsync off", "begin", "begin"});
}
#endif
