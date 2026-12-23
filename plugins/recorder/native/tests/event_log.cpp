#include "oly/recorder/event_log.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <locale>
#include <stdexcept>
#include <string>

#include "oly/app/engine.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/recorder/plugin.hpp"
#include "session.hpp"

using oly::app::Engine;
using oly::app::Res;
using oly::app::Update;
using oly::recorder::Config;
using oly::recorder::EventLog;
using recorder_testing::FakeDevice;
using recorder_testing::readFile;
using recorder_testing::scratchFolder;
using recorder_testing::Session;

namespace {

  constexpr const char* Header = "time,name,x,y,value\n";

  struct Steps {
    uint32_t count = 0;
  };

  // Adds two entries in the second fixed step, the one before image 2.
  void addAtSecondStep(Res<EventLog> log, Res<Steps> steps) {
    ++steps->count;

    if (steps->count == 2) {
      log->add("stomp", 12.5f, 3.0f, 0.5f);
      log->add("jump");
    }
  }

  void addScript(Session& session) {
    session.world.insertResource(Steps{});
    session.engine.addSystem<&addAtSecondStep>(Update{}, "addAtSecondStep");
  }

  std::string rowsAt(const std::string& time) {
    return std::string(Header) + time + ",stomp,12.5,3,0.5\n" + time + ",jump,0,0,0\n";
  }

  struct CommaDecimalMark : std::numpunct<char> {
    char do_decimal_point() const override {
      return ',';
    }
  };

  bool hasSystem(Engine& engine, std::string_view name) {
    return std::ranges::any_of(engine.systemTimings(), [name](const oly::app::SystemTiming& system) { return system.name == name; });
  }

}

TEST_CASE("a row has the time of the first image that shows the event, in the order of the calls") {
  const std::filesystem::path path = scratchFolder("rows") / "events.csv";
  Session session({.framesPerSecond = 10, .eventLog = path});

  addScript(session);
  session.frame(4);
  session.recorder().finish();

  CHECK(readFile(path) == rowsAt("0.200000"));
}

TEST_CASE("with the pipelined mode each row is one image later") {
  const std::filesystem::path path = scratchFolder("pipelined") / "events.csv";
  Session session({.framesPerSecond = 10, .eventLog = path}, {.fixedHz = 10.0, .pipelined = true});

  addScript(session);
  session.frame(5);
  session.recorder().finish();

  CHECK(readFile(path) == rowsAt("0.300000"));
}

TEST_CASE("an entry added before the first frame has time 0") {
  const std::filesystem::path path = scratchFolder("before_first") / "events.csv";
  Session session({.framesPerSecond = 10, .eventLog = path});

  session.world.resource<EventLog>().add("start");
  session.frame(2);
  session.recorder().finish();

  CHECK(readFile(path) == std::string(Header) + "0.000000,start,0,0,0\n");
}

TEST_CASE("a skip before the first image leaves the clock at 0") {
  const std::filesystem::path path = scratchFolder("skip_first") / "events.csv";
  Session session({.framesPerSecond = 10, .eventLog = path});

  session.world.resource<EventLog>().add("start");
  session.device().skip = true;
  session.frame(2);
  session.device().skip = false;
  session.frame();
  session.recorder().finish();

  CHECK(readFile(path) == std::string(Header) + "0.000000,start,0,0,0\n");
}

TEST_CASE("a skipped image is still worth its time, and its events show in the next one") {
  const std::filesystem::path path = scratchFolder("skip_middle") / "events.csv";
  Session session({.framesPerSecond = 10, .eventLog = path});

  addScript(session);
  session.frame(2);
  session.device().skip = true;
  session.frame();
  session.device().skip = false;
  session.frame();
  session.recorder().finish();

  CHECK(readFile(path) == rowsAt("0.300000"));
}

TEST_CASE("hidden frames do not move the clock") {
  const std::filesystem::path path = scratchFolder("hidden") / "events.csv";
  Session session({.framesPerSecond = 10, .eventLog = path});

  addScript(session);
  session.frame();
  session.engine.setHidden(true);
  session.frame(2);
  session.engine.setHidden(false);
  session.frame(4);
  session.recorder().finish();

  CHECK(readFile(path) == rowsAt("0.300000"));
}

TEST_CASE("a locale with a decimal comma gives the same file") {
  const std::filesystem::path path = scratchFolder("locale") / "events.csv";
  const std::locale previous = std::locale::global(std::locale(std::locale::classic(), new CommaDecimalMark));

  {
    Session session({.framesPerSecond = 10, .eventLog = path});

    addScript(session);
    session.frame(4);
    session.recorder().finish();
  }

  std::locale::global(previous);

  CHECK(readFile(path) == rowsAt("0.200000"));
}

TEST_CASE("a second finish does nothing, and nothing is recorded after the first") {
  const std::filesystem::path path = scratchFolder("finish_twice") / "events.csv";
  Session session({.framesPerSecond = 10, .eventLog = path});

  session.frame();
  session.recorder().finish();
  session.world.resource<EventLog>().add("late");
  session.frame(2);
  session.recorder().finish();

  CHECK(readFile(path) == Header);
  CHECK(session.device().receiver == nullptr);
}

TEST_CASE("without finish the destructor leaves the complete file") {
  const std::filesystem::path path = scratchFolder("destructor") / "events.csv";

  {
    Session session({.framesPerSecond = 10, .eventLog = path});

    addScript(session);
    session.frame(4);
  }

  CHECK(readFile(path) == rowsAt("0.200000"));
}

TEST_CASE("a log in a folder that does not exist stops the frame with its path") {
  const std::filesystem::path path = scratchFolder("no_folder") / "missing" / "events.csv";
  Session session({.framesPerSecond = 10, .eventLog = path});

  CHECK_THROWS_WITH_AS(session.frame(), doctest::Contains(path.string().c_str()), std::runtime_error);
}

TEST_CASE("a recording with no GpuDevice stops the frame") {
  oly::ecs::World world;
  Engine engine(world);

  engine.installPlugin<oly::recorder::Plugin>(Config{.eventLog = scratchFolder("no_device") / "events.csv"});

  CHECK_THROWS_WITH_AS(engine.frame(0.0), doctest::Contains("recorder: no GpuDevice"), std::runtime_error);
}

TEST_CASE("with every output off there is no receiver, no system and no row") {
  Session session({});

  session.engine.setTimingEnabled(true);
  session.world.resource<EventLog>().add("ignored");
  session.frame(2);
  session.recorder().finish();

  CHECK(session.device().receiver == nullptr);
  CHECK_FALSE(hasSystem(session.engine, "recorder.beginImage"));
}

TEST_CASE("an EventLog left by a destroyed Engine is reused without its rows") {
  const std::filesystem::path path = scratchFolder("second_engine") / "events.csv";
  oly::ecs::World world;

  {
    Engine first(world, {.fixedHz = 10.0});

    recorder_testing::provideFakeDevice(first);
    first.installPlugin<oly::recorder::Plugin>(Config{.framesPerSecond = 10, .eventLog = path});
    world.resource<EventLog>().add("old");
  }

  Engine second(world, {.fixedHz = 10.0});

  recorder_testing::provideFakeDevice(second);
  second.installPlugin<oly::recorder::Plugin>(Config{.framesPerSecond = 10, .eventLog = path});
  world.resource<EventLog>().add("new");
  second.frame(0.0);
  second.plugin<oly::recorder::Plugin>().finish();

  CHECK(readFile(path) == std::string(Header) + "0.000000,new,0,0,0\n");
}

TEST_CASE("an image may take as many steps as maxStepsPerFrame") {
  Session session({.framesPerSecond = 12}, {.fixedHz = 60.0, .maxStepsPerFrame = 5});

  CHECK(session.engine.maxStepsPerFrame() == 5);
}

TEST_CASE("a log with no image makes finish throw its path") {
  const std::filesystem::path path = scratchFolder("log_no_image") / "events.csv";
  Session session({.framesPerSecond = 10, .eventLog = path});

  session.world.resource<EventLog>().add("stomp");
  session.engine.setHidden(true);
  session.frame(3);

  CHECK_THROWS_WITH_AS(session.recorder().finish(), doctest::Contains(path.string().c_str()), std::runtime_error);
}

TEST_CASE("runOptions gives each frame the time of one image, for the duration") {
  const Config config{.framesPerSecond = 60};

  const oly::native_host::RunOptions ninetySeconds = oly::recorder::runOptions(config, 90.0);

  CHECK(ninetySeconds.maxFrames == 5400);
  CHECK(ninetySeconds.frameSeconds == 1.0 / 60);
  CHECK(oly::recorder::runOptions(config).maxFrames == 0);
  CHECK(oly::recorder::runOptions(config, 0.001).maxFrames == 1);
}
