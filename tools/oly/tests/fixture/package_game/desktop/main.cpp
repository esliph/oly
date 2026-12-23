#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

#include "oly/app/engine.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/native_host/game.hpp"
#include "schema.generated.hpp"
#include "systems.hpp"

#if OLY_DEV_PLUGINS
#include "oly/profiler/plugin.hpp"
#endif

namespace game {
  struct Greeting {
    std::string text;
  };
}

namespace fixture {
  // The crash the tests ask for with OLY_TEST_CRASH: a function of its own, so the symbols can name it.
  [[gnu::noinline]] void crashOnPurpose(const char* mode) {
    if (std::strcmp(mode, "abort") == 0) {
      std::abort();
    }

    volatile int* pointer = nullptr;
    *pointer = 1;
  }

  bool crashIs(const char* wanted) {
    const char* mode = std::getenv("OLY_TEST_CRASH");

    return mode != nullptr && std::strcmp(mode, wanted) == 0;
  }

  std::expected<void, std::string> loadGreeting(oly::assets::LoadContext& context, game::Greeting& greeting) {
    const auto bytes = context.readAll();

    if (!bytes) {
      return std::unexpected(bytes.error());
    }

    greeting.text.assign(reinterpret_cast<const char*>(bytes->data()), bytes->size());

    return {};
  }

  void crashInSystem() {
    if (crashIs("pool")) {
      crashOnPurpose("pool");
    }
  }

  void writeOutput(const std::string& text) {
    const char* path = std::getenv("OLY_TEST_OUTPUT");

    if (path != nullptr) {
      std::ofstream(path, std::ios::binary) << text;
    }
  }

  class PackagedGame : public oly::native_host::Game {
   public:
    PackagedGame()
      : Game({"packaged-game", 640, 360}) {}

    void configurePlugins(oly::app::PluginConfigs& configs) override {
#if OLY_DEV_PLUGINS
      configs.set<oly::profiler::Plugin>({.frames = 120});
#else
      (void)configs;
#endif
    }

    void onStart(oly::app::Engine& engine, oly::native_host::Window&) override {
      engine.assets().registerLoader<game::Greeting>(".txt", &loadGreeting);
      engine.addSystem<&movePlayer>(oly::app::Update{}, "movePlayer");
      engine.addSystem<&crashInSystem>(oly::app::Update{}, "crashInSystem");

      const oly::assets::Handle<game::Greeting> handle = engine.assets().load<game::Greeting>("greeting.txt");

      engine.assets().waitForLoads();

      const game::Greeting* greeting = engine.world().resource<oly::assets::Assets<game::Greeting>>().get(handle);

      writeOutput(greeting != nullptr ? greeting->text : "greeting.txt did not load");

      if (crashIs("main") || crashIs("abort")) {
        crashOnPurpose(crashIs("abort") ? "abort" : "main");
      }
    }
  };
}

int main(int argumentCount, char** arguments) {
  return oly::native_host::runGame<fixture::PackagedGame>(argumentCount, arguments);
}
