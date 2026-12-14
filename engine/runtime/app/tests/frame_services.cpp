#include <doctest/doctest.h>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/frame_service.hpp"
#include "oly/app/host_devices.hpp"
#include "oly/app/plugin.hpp"

using oly::app::Engine;
using oly::app::Extent;
using oly::app::FrameRes;
using oly::app::FrameService;
using oly::app::GpuDevice;
using oly::app::HostWindow;
using oly::app::Plugin;
using oly::app::Render;

namespace {
  using Log = std::vector<std::string>;

  struct FakeWindow : HostWindow {
    Log& log;

    explicit FakeWindow(Log& log)
      : log(log) {}

    ~FakeWindow() override {
      log.push_back("window");
    }

    void* nativeHandle() const noexcept override {
      return nullptr;
    }

    Extent pixelSize() const noexcept override {
      return {640, 360};
    }

    Extent logicalSize() const noexcept override {
      return {640, 360};
    }

    void setLogicalSize(Extent) override {}
  };

  struct FakeDevice : GpuDevice {
    Log& log;

    explicit FakeDevice(Log& log)
      : log(log) {}

    ~FakeDevice() override {
      log.push_back("device");
    }

    bool beginFrame() override {
      return true;
    }

    void present() override {}
  };

  Log* pluginLog = nullptr; // installPlugin needs a default-constructible plugin

  struct LoggingPlugin : Plugin {
    ~LoggingPlugin() override {
      pluginLog->push_back("plugin");
    }

    void install(Engine&) override {}
  };

  struct Seen {
    bool service = false;
    bool concrete = false;
    bool providerName = false;
  };

  void observe(FrameRes<const FrameService<GpuDevice>> service, FrameRes<FakeDevice> device, FrameRes<Seen> seen) {
    seen->service = service->implementation == &*device;
    seen->providerName = service->provider == "fake";
    seen->concrete = true;
  }
}

TEST_CASE("a single provider resolves with no choice and is reachable as FrameService and under its own type") {
  oly::ecs::World world;
  Log log;
  Engine engine(world);
  Seen& seen = engine.insertFrameResource(Seen{});
  engine.provideFrameService<GpuDevice, FakeDevice>("fake", [&log](Engine&) { return std::make_unique<FakeDevice>(log); });
  engine.addSystem<&observe>(Render{}, "observe");

  engine.frame(0.0);

  CHECK(seen.concrete);
  CHECK(seen.service);
  CHECK(seen.providerName);
}

TEST_CASE("only the chosen provider's factory runs") {
  oly::ecs::World world;
  Log log;
  bool firstRan = false;
  bool secondRan = false;
  Engine engine(world);
  engine.provideFrameService<GpuDevice, FakeDevice>("first", [&](Engine&) {
    firstRan = true;

    return std::make_unique<FakeDevice>(log);
  });
  engine.provideFrameService<GpuDevice, FakeDevice>("second", [&](Engine&) {
    secondRan = true;

    return std::make_unique<FakeDevice>(log);
  });
  engine.chooseFrameService<GpuDevice>("second");

  engine.frame(0.0);

  CHECK_FALSE(firstRan);
  CHECK(secondRan);
  CHECK(engine.frameService<GpuDevice>() == engine.tryFrameResource<FrameService<GpuDevice>>()->implementation);
  CHECK(engine.tryFrameResource<FrameService<GpuDevice>>()->provider == "second");
}

TEST_CASE("a factory may resolve another role, and teardown destroys the plugins, then the services in reverse order") {
  oly::ecs::World world;
  Log log;

  {
    Engine engine(world);
    engine.provideFrameService<HostWindow, FakeWindow>("fake", [&log](Engine&) { return std::make_unique<FakeWindow>(log); });
    engine.provideFrameService<GpuDevice, FakeDevice>("fake", [&log](Engine& owner) {
      REQUIRE(owner.frameService<HostWindow>() != nullptr);

      return std::make_unique<FakeDevice>(log);
    });
    pluginLog = &log;
    engine.installPlugin<LoggingPlugin>();

    engine.frame(0.0);
  }

  CHECK(log == std::vector<std::string>{"plugin", "device", "window"});
}

TEST_CASE("a factory that returns null resolves the role to no provider") {
  oly::ecs::World world;
  Engine engine(world);
  engine.provideFrameService<GpuDevice, FakeDevice>("fake", [](Engine&) { return std::unique_ptr<FakeDevice>(); });

  engine.frame(0.0);

  CHECK(engine.frameService<GpuDevice>() == nullptr);
  CHECK(engine.tryFrameResource<FrameService<GpuDevice>>() == nullptr);
}

TEST_CASE("an Engine destroyed before its first frame runs no factory") {
  oly::ecs::World world;
  Log log;
  bool ran = false;

  {
    Engine engine(world);
    engine.provideFrameService<GpuDevice, FakeDevice>("fake", [&](Engine&) {
      ran = true;

      return std::make_unique<FakeDevice>(log);
    });
  }

  CHECK_FALSE(ran);
  CHECK(log.empty());
}
