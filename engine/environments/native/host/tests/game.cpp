#include "oly/native_host/game.hpp"

#include <SDL3/SDL.h>
#include <doctest/doctest.h>

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "oly/app/build_info.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/game.hpp"
#include "oly/app/host_devices.hpp"
#include "oly/app/plugin.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/native_host/detail/distribution.hpp"
#include "oly/native_host/window.hpp"

using oly::app::Engine;
using oly::app::FrameRes;
using oly::app::FrameService;
using oly::app::GpuDevice;
using oly::app::HostWindow;
using oly::app::PluginConfigs;
using oly::app::Render;
using oly::app::Update;
using oly::native_host::Game;
using oly::native_host::runGame;
using oly::native_host::Window;
using oly::native_host::WindowConfig;

namespace {

  oly::app::BuildInfo currentBuildInfo{"native_host_test", "", "0.0.0", "unknown", false};

  struct Probe {
    static inline int constructed = 0;
    static inline int setUpCalls = 0;
    static inline int setUpCallsAtStart = 0;
    static inline int startCalls = 0;
    static inline int updateSteps = 0;
    static inline bool windowAtSetUp = false;
    static inline bool windowInWorldAtSetUp = false;
    static inline std::string titleAtStart;
    static inline bool engineDestroyed = false;
    static inline bool engineDestroyedWhenGameDestroyed = false;
    static inline bool gameDestroyed = false;
    static inline bool windowAliveAtPluginDestruction = false;
    static inline bool noGpuDeviceAtPluginDestruction = false;
    static inline std::string hostWindowProvider;
    static inline std::vector<std::string> order;
    static inline uint32_t slotsAtSetUp = 0;
    static inline uint32_t slotsAtStart = 0;
    static inline int endCalls = 0;
    static inline int updateStepsAtEnd = 0;
    static inline bool windowAliveAtEnd = false;

    static void reset() {
      constructed = 0;
      setUpCalls = 0;
      setUpCallsAtStart = 0;
      startCalls = 0;
      updateSteps = 0;
      windowAtSetUp = false;
      windowInWorldAtSetUp = false;
      titleAtStart.clear();
      engineDestroyed = false;
      engineDestroyedWhenGameDestroyed = false;
      gameDestroyed = false;
      windowAliveAtPluginDestruction = false;
      noGpuDeviceAtPluginDestruction = false;
      hostWindowProvider.clear();
      order.clear();
      slotsAtSetUp = 0;
      slotsAtStart = 0;
      endCalls = 0;
      updateStepsAtEnd = 0;
      windowAliveAtEnd = false;
    }
  };

  struct ConfiguredProbeConfig {
    uint32_t slots = 4;
  };

  class ConfiguredProbe : public oly::app::Plugin {
   public:
    using Config = ConfiguredProbeConfig;

    uint32_t slots;

    explicit ConfiguredProbe(Config config = {})
      : slots(config.slots) {}

    void install(Engine&) override {}
  };

  class ProbePlugin : public oly::app::Plugin {
   public:
    ~ProbePlugin() override {
      Probe::engineDestroyed = true;
    }

    void install(Engine&) override {}
  };

  void recordHostWindow(FrameRes<const FrameService<HostWindow>> service) {
    Probe::hostWindowProvider = service->provider;
  }

  class WindowProbePlugin : public oly::app::Plugin {
    Engine* engine_ = nullptr;

   public:
    ~WindowProbePlugin() override {
      const Window& window = engine_->frameResource<Window>();

      Probe::windowAliveAtPluginDestruction = SDL_GetWindowID(window.window()) != 0;
      Probe::noGpuDeviceAtPluginDestruction = engine_->tryFrameResource<FrameService<GpuDevice>>() == nullptr;
    }

    void install(Engine& engine) override {
      engine_ = &engine;
      engine.addSystem<&recordHostWindow>(Render{}, "recordHostWindow");
    }
  };

  void countStep() {
    ++Probe::updateSteps;
  }

  class ProbeGame : public Game {
   public:
    ProbeGame()
      : Game({"probe", 64, 64}, {.fixedHz = 30.0}) {
      ++Probe::constructed;
    }

    ~ProbeGame() override {
      Probe::engineDestroyedWhenGameDestroyed = Probe::engineDestroyed;
      Probe::gameDestroyed = true;
    }

    void onStart(Engine& engine, Window& window) override {
      ++Probe::startCalls;
      Probe::setUpCallsAtStart = Probe::setUpCalls;
      Probe::titleAtStart = SDL_GetWindowTitle(window.window());

      engine.installPlugin<ProbePlugin>();
      engine.addSystem<&countStep>(Update{}, "countStep");
    }
  };

  class ConfiguringGame : public Game {
   public:
    ConfiguringGame()
      : Game({"configuring", 64, 64}) {}

    void configurePlugins(PluginConfigs& configs) override {
      Probe::order.push_back("configurePlugins");
      configs.set<ConfiguredProbe>({.slots = 11});
    }

    void onStart(Engine& engine, Window&) override {
      Probe::order.push_back("onStart");
      Probe::slotsAtStart = engine.plugin<ConfiguredProbe>().slots;
    }
  };

  class WindowProbeGame : public Game {
   public:
    WindowProbeGame()
      : Game({"window probe", 64, 64}) {}

    void onStart(Engine& engine, Window&) override {
      engine.installPlugin<WindowProbePlugin>();
    }
  };

  class ThrowingConstructorGame : public Game {
   public:
    ThrowingConstructorGame()
      : Game({"throwing", 64, 64}) {
      throw std::runtime_error("constructor failed");
    }

    void onStart(Engine&, Window&) override {}
  };

  class ThrowingStartGame : public Game {
   public:
    ThrowingStartGame()
      : Game({"throwing", 64, 64}) {}

    ~ThrowingStartGame() override {
      Probe::gameDestroyed = true;
    }

    void onStart(Engine&, Window&) override {
      throw std::runtime_error("start failed");
    }

    void onEnd(Engine&) override {
      ++Probe::endCalls;
    }
  };

  class EndingGame : public Game {
   public:
    EndingGame()
      : Game({"ending", 64, 64}, {.fixedHz = 30.0}) {}

    void onStart(Engine& engine, Window&) override {
      engine.addSystem<&countStep>(Update{}, "countStep");
    }

    void onEnd(Engine& engine) override {
      ++Probe::endCalls;
      Probe::updateStepsAtEnd = Probe::updateSteps;
      Probe::windowAliveAtEnd = SDL_GetWindowID(engine.frameResource<Window>().window()) != 0;
    }
  };

  void failFrame() {
    throw std::runtime_error("frame failed");
  }

  class ThrowingFrameGame : public Game {
   public:
    ThrowingFrameGame()
      : Game({"throwing frame", 64, 64}) {}

    void onStart(Engine& engine, Window&) override {
      engine.addSystem<&failFrame>(Render{}, "failFrame");
    }

    void onEnd(Engine&) override {
      ++Probe::endCalls;
    }
  };

  class ThrowingEndGame : public Game {
   public:
    ThrowingEndGame()
      : Game({"throwing end", 64, 64}) {}

    void onStart(Engine&, Window&) override {}

    void onEnd(Engine&) override {
      throw std::runtime_error("end failed");
    }
  };

  template <class G>
  int runWith(std::vector<std::string> arguments) {
    std::vector<char*> pointers;

    for (std::string& argument : arguments) {
      pointers.push_back(argument.data());
    }

    return runGame<G>(static_cast<int>(pointers.size()), pointers.data());
  }

  struct Shown {
    static inline int calls = 0;
    static inline std::string title;
    static inline std::string message;
  };

  void recordShown(const char* title, const char* message) {
    ++Shown::calls;
    Shown::title = title;
    Shown::message = message;
  }

  template <class G>
  int runShowing(std::vector<std::string> arguments, bool distribution) {
    Shown::calls = 0;
    currentBuildInfo.distribution = distribution;

    std::vector<char*> pointers;

    for (std::string& argument : arguments) {
      pointers.push_back(argument.data());
    }

    const int code = oly::native_host::detail::runGameFromCommandLine(
      static_cast<int>(pointers.size()), pointers.data(), []() -> std::unique_ptr<Game> { return std::make_unique<G>(); }, &recordShown);

    currentBuildInfo.distribution = false;

    return code;
  }

}

namespace oly::app {

  void setUpGame(Engine& engine, PluginConfigs configs) {
    ++Probe::setUpCalls;
    Probe::order.push_back("setUpGame");

    Probe::slotsAtSetUp = installPluginFrom<ConfiguredProbe>(engine, configs).slots;
    configs.checkAllTaken();

    const native_host::Window* window = engine.tryFrameResource<native_host::Window>();

    Probe::windowAtSetUp = window != nullptr && window->window() != nullptr;
    Probe::windowInWorldAtSetUp = engine.world().tryResource<native_host::Window>() != nullptr;
  }

  const BuildInfo& buildInfo() noexcept {
    return currentBuildInfo;
  }

}

TEST_CASE("runGame with --frames 3 starts the game once after setUpGame and steps at the game's fixedHz") {
  Probe::reset();

  CHECK(runWith<ProbeGame>({"probe", "--frames", "3"}) == 0);

  CHECK(Probe::constructed == 1);
  CHECK(Probe::setUpCallsAtStart == 1);
  CHECK(Probe::startCalls == 1);
  CHECK(Probe::windowAtSetUp);
  CHECK_FALSE(Probe::windowInWorldAtSetUp);
  CHECK(Probe::titleAtStart == "probe");
  CHECK(Probe::updateSteps == 2); // 3 frames, the first only records the time; 1.0 / 60 would give 1 step at 30 Hz
}

TEST_CASE("runGame destroys the game after the Engine") {
  Probe::reset();

  runWith<ProbeGame>({"probe", "--frames", "1"});

  CHECK(Probe::engineDestroyedWhenGameDestroyed);
}

TEST_CASE("runGame quits SDL after the game") {
  Probe::reset();
  SDL_SetHint("OLY_TEST_HINT", "1");

  runWith<ProbeGame>({"probe", "--frames", "1"});

  CHECK(SDL_GetHint("OLY_TEST_HINT") == nullptr);
}

TEST_CASE("runGame keeps the Window alive while a plugin's destructor runs") {
  Probe::reset();

  runWith<WindowProbeGame>({"probe", "--frames", "1"});

  CHECK(Probe::windowAliveAtPluginDestruction);
}

TEST_CASE("runGame provides the window as the HostWindow sdl and creates no GpuDevice") {
  Probe::reset();

  runWith<WindowProbeGame>({"probe", "--frames", "1"});

  CHECK(Probe::hostWindowProvider == "sdl");
  CHECK(Probe::noGpuDeviceAtPluginDestruction);
}

TEST_CASE("a wrong command line returns 64 and constructs nothing") {
  Probe::reset();

  std::vector<std::string> arguments;

  SUBCASE("unknown option") {
    arguments = {"probe", "--bogus"};
  }

  SUBCASE("missing value") {
    arguments = {"probe", "--frames"};
  }

  SUBCASE("zero") {
    arguments = {"probe", "--frames", "0"};
  }

  SUBCASE("negative") {
    arguments = {"probe", "--frames", "-1"};
  }

  SUBCASE("trailing text") {
    arguments = {"probe", "--frames", "5x"};
  }

  SUBCASE("overflow") {
    arguments = {"probe", "--frames", "18446744073709551616"};
  }

  SUBCASE("extra argument") {
    arguments = {"probe", "--frames", "3", "extra"};
  }

  CHECK(runWith<ProbeGame>(arguments) == 64);

  CHECK(Probe::constructed == 0);
}

TEST_CASE("an exception from the game's constructor returns 1") {
  Probe::reset();

  CHECK(runWith<ThrowingConstructorGame>({"probe", "--frames", "1"}) == 1);
}

TEST_CASE("an exception from the game's constructor with no arguments at all returns 1") {
  Probe::reset();

  CHECK(runGame<ThrowingConstructorGame>(0, nullptr) == 1);
}

TEST_CASE("an exception from onStart returns 1 and still destroys the game") {
  Probe::reset();

  CHECK(runWith<ThrowingStartGame>({"probe", "--frames", "1"}) == 1);

  CHECK(Probe::gameDestroyed);
}

TEST_CASE("runGame calls configurePlugins after the window and before setUpGame, and its configs reach setUpGame") {
  Probe::reset();

  CHECK(runWith<ConfiguringGame>({"probe", "--frames", "1"}) == 0);

  CHECK(Probe::order == std::vector<std::string>{"configurePlugins", "setUpGame", "onStart"});
  CHECK(Probe::windowAtSetUp);
  CHECK(Probe::slotsAtSetUp == 11);
  CHECK(Probe::slotsAtStart == 11);
}

TEST_CASE("a game that does not override configurePlugins gets the plugins' defaults") {
  Probe::reset();

  CHECK(runWith<ProbeGame>({"probe", "--frames", "1"}) == 0);

  CHECK(Probe::slotsAtSetUp == 4);
}

TEST_CASE("buildInfo returns the value the game's target defines") {
  currentBuildInfo = {"probe", "1.0.0", "0.2.0", "abc", true};

  const oly::app::BuildInfo& info = oly::app::buildInfo();

  CHECK(std::string(info.game) == "probe");
  CHECK(std::string(info.gameVersion) == "1.0.0");
  CHECK(std::string(info.engineVersion) == "0.2.0");
  CHECK(std::string(info.engineCommit) == "abc");
  CHECK(info.distribution);

  currentBuildInfo = {"native_host_test", "", "0.0.0", "unknown", false};
}

TEST_CASE("an exception in a distribution shows a message with the window's title and what() once") {
  Probe::reset();

  CHECK(runShowing<ThrowingStartGame>({"probe"}, true) == 1);

  CHECK(Shown::calls == 1);
  CHECK(Shown::title == "throwing");
  CHECK(Shown::message == "start failed");
}

TEST_CASE("an exception in a distribution run with --frames shows no message") {
  Probe::reset();

  CHECK(runShowing<ThrowingStartGame>({"probe", "--frames", "1"}, true) == 1);

  CHECK(Shown::calls == 0);
}

TEST_CASE("an exception outside a distribution shows no message") {
  Probe::reset();

  CHECK(runShowing<ThrowingStartGame>({"probe"}, false) == 1);

  CHECK(Shown::calls == 0);
}

TEST_CASE("onEnd runs once after the last frame, with the Engine and the window alive") {
  Probe::reset();

  CHECK(runWith<EndingGame>({"probe", "--frames", "3"}) == 0);

  CHECK(Probe::endCalls == 1);
  CHECK(Probe::updateStepsAtEnd == 2);
  CHECK(Probe::windowAliveAtEnd);
}

TEST_CASE("onEnd does not run when onStart or a frame threw") {
  Probe::reset();

  SUBCASE("onStart") {
    CHECK(runWith<ThrowingStartGame>({"probe", "--frames", "2"}) == 1);
  }

  SUBCASE("a frame") {
    CHECK(runWith<ThrowingFrameGame>({"probe", "--frames", "2"}) == 1);
  }

  CHECK(Probe::endCalls == 0);
}

TEST_CASE("an exception from onEnd leaves runGame(Game&, RunOptions)") {
  {
    ThrowingEndGame game;

    CHECK_THROWS_WITH_AS(runGame(game, {.maxFrames = 1, .frameSeconds = 1.0 / 60}), "end failed", std::runtime_error);
  }

  SDL_Quit();
}

TEST_CASE("runGame<G> turns an exception from onEnd into 1") {
  Probe::reset();

  CHECK(runWith<ThrowingEndGame>({"probe", "--frames", "1"}) == 1);
}
