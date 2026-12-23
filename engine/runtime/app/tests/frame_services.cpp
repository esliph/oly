#include <doctest/doctest.h>

#include <memory>
#include <stdexcept>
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

    void setVsync(bool) override {}
    void setFrameReceiver(oly::app::FrameReceiver*) override {}

    bool vsync() const override {
      return true;
    }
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

namespace {

  struct Overlay {};

  struct Counts {
    int steps = 0;
    int extractions = 0;
  };

  Log bracketLog;
  bool bracketBegins = true;
  bool bracketThrowsOnce = false;

  struct BracketDevice : GpuDevice {
    bool beginFrame() override {
      if (bracketThrowsOnce) {
        bracketThrowsOnce = false;

        throw std::runtime_error("beginFrame failed");
      }

      bracketLog.push_back("begin");

      return bracketBegins;
    }

    void present() override {
      bracketLog.push_back("present");
    }

    void setVsync(bool) override {}
    void setFrameReceiver(oly::app::FrameReceiver*) override {}

    bool vsync() const override {
      return true;
    }
  };

  void countStep(oly::app::Res<Counts> counts) {
    ++counts->steps;
  }

  void countExtraction(oly::app::Res<Counts> counts) {
    ++counts->extractions;
  }

  void renderBracketed() {
    bracketLog.push_back("render");
  }

  void overlayBracketed() {
    bracketLog.push_back("overlay");
  }

  struct Bracketed {
    oly::ecs::World world;
    std::unique_ptr<Engine> engine;
    Counts* counts;

    Bracketed(bool pipelined, bool withDevice) {
      bracketLog.clear();
      bracketBegins = true;
      bracketThrowsOnce = false;

      oly::app::EngineConfig config;
      config.pipelined = pipelined;

      engine = std::make_unique<Engine>(world, config);
      counts = &world.insertResource(Counts{});

      if (withDevice) {
        engine->provideFrameService<GpuDevice, BracketDevice>("bracket", [](Engine&) { return std::make_unique<BracketDevice>(); });
      }

      engine->addPhase<Overlay>(oly::app::Frame{}).after<Render>();
      engine->addSystem<&countStep>(oly::app::Update{}, "countStep");
      engine->addSystem<&countExtraction>(oly::app::Extract{}, "countExtraction");
      engine->addSystem<&renderBracketed>(Render{}, "renderBracketed");
      engine->addSystem<&overlayBracketed>(Overlay{}, "overlayBracketed");
    }
  };

  std::vector<bool> bracketModes() {
#ifdef __EMSCRIPTEN__
    return {false};
#else
    return {false, true};
#endif
  }

}

TEST_CASE("beginFrame runs before the first frame phase and present after the last one") {
  for (const bool pipelined : bracketModes()) {
    CAPTURE(pipelined);

    Bracketed bracketed(pipelined, true);

    bracketed.engine->frame(0.0);
    bracketed.engine->waitForSimulation();

    CHECK(bracketLog == std::vector<std::string>{"begin", "render", "overlay", "present"});
  }
}

TEST_CASE("a beginFrame that returns false skips the frame phases but not the steps or the extraction") {
  for (const bool pipelined : bracketModes()) {
    CAPTURE(pipelined);
    Bracketed bracketed(pipelined, true);

    bracketBegins = false;

    bracketed.engine->frame(0.0);
    bracketed.engine->frame(3.0 / 60);
    bracketed.engine->waitForSimulation();

    CHECK(bracketed.counts->steps > 0);
    CHECK(bracketed.counts->extractions == 2);

    CHECK(bracketLog == std::vector<std::string>{"begin", "begin"});
  }
}

TEST_CASE("with no GpuDevice the frame phases run unbracketed") {
  for (const bool pipelined : bracketModes()) {
    CAPTURE(pipelined);
    Bracketed bracketed(pipelined, false);

    bracketed.engine->frame(0.0);
    bracketed.engine->waitForSimulation();

    CHECK(bracketLog == std::vector<std::string>{"render", "overlay"});
  }
}

TEST_CASE("an exception from beginFrame leaves the frame and the next frame brackets again") {
  for (const bool pipelined : bracketModes()) {
    CAPTURE(pipelined);
    Bracketed bracketed(pipelined, true);

    bracketThrowsOnce = true;

    CHECK_THROWS_AS(bracketed.engine->frame(0.0), std::runtime_error);

    bracketed.engine->frame(1.0 / 60);
    bracketed.engine->waitForSimulation();

    REQUIRE(bracketLog.size() >= 4);

    const std::vector<std::string> lastCalls(bracketLog.end() - 4, bracketLog.end());

    CHECK(lastCalls == std::vector<std::string>{"begin", "render", "overlay", "present"});
  }
}
