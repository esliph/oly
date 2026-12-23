#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <locale>
#include <map>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "components.hpp"
#include "oly/app/engine.hpp"
#include "oly/app/parallel.hpp"
#include "oly/profiler/detail/trace_format.hpp"
#include "oly/profiler/plugin.hpp"
#include "trace_reader.hpp"

using oly::app::Engine;
using oly::app::EngineConfig;
using oly::app::Extract;
using oly::app::Update;
using oly::profiler::FrameSample;
using oly::profiler::Interval;
using oly::profiler::IntervalKind;
using oly::profiler::Plugin;
using trace_reader::Event;

namespace {

#if defined(__EMSCRIPTEN__)
  constexpr uint32_t threads = 1;
#else
  constexpr uint32_t threads = 4;
#endif

  void idle() {}

  void sumBlocks(oly::app::Query<const A> query) {
    query.eachBlockParallel([](oly::app::BlockContext<oly::app::NoOutput>&, std::span<const A>) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    });
  }

  EngineConfig configOf(uint32_t threadCount, bool pipelined) {
    EngineConfig config;
    config.threadCount = threadCount;
    config.pipelined = pipelined;

    return config;
  }

  void sleepFiveMilliseconds() {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }

  struct Fixture {
    oly::ecs::World world;
    Engine engine;
    Plugin& profiler;
    int frames = 0;

    explicit Fixture(uint32_t threadCount = threads, bool pipelined = false)
      : engine(world, configOf(threadCount, pipelined)),
        profiler(engine.installPlugin<Plugin>()) {
      engine.addSystem<&idle>(Extract{}, "extract");
    }

    void addParallelSystem(uint64_t blockCount = 16) {
      for (uint64_t index = 0; index < oly::app::ParallelBlockRows * blockCount; ++index) {
        world.spawn(A{index});
      }

      engine.addSystem<&sumBlocks>(Update{}, "parallel");
    }

    void run(int count) {
      for (int index = 0; index < count; ++index) {
        engine.frame(frames++ / 60.0);
      }
    }

    std::vector<Event> trace() const {
      std::ostringstream out;

      profiler.writeTrace(out);

      return trace_reader::eventsOf(trace_reader::parse(out.str()));
    }
  };

  std::string microseconds(uint64_t nanoseconds) {
    const std::string fraction = std::to_string(nanoseconds % 1000);

    return std::to_string(nanoseconds / 1000) + "." + std::string(3 - fraction.size(), '0') + fraction;
  }

  std::vector<const Event*> complete(const std::vector<Event>& events) {
    std::vector<const Event*> result;

    for (const Event& event : events) {
      if (event.phase == "X") {
        result.push_back(&event);
      }
    }

    return result;
  }

}

TEST_CASE("the events of one thread nest or lie apart, in both modes") {
  for (const bool pipelined : {false, true}) {
#if defined(__EMSCRIPTEN__)
    if (pipelined) {
      continue;
    }
#endif

    CAPTURE(pipelined);

    Fixture fixture(threads, pipelined);

    fixture.addParallelSystem();
    fixture.engine.addSystem<&sleepFiveMilliseconds>(oly::app::Render{}, "draw");
    fixture.profiler.start();
    fixture.run(8);

    const std::vector<Event> events = fixture.trace();
    std::map<uint32_t, std::vector<std::pair<uint64_t, uint64_t>>> byThread;

    for (const Event* event : complete(events)) {
      const uint64_t start = trace_reader::nanosecondsOf(event->timestamp);

      byThread[event->thread].emplace_back(start, start + trace_reader::nanosecondsOf(event->duration));
    }

    for (auto& [thread, spans] : byThread) {
      std::sort(spans.begin(), spans.end(), [](const auto& left, const auto& right) static {
        return left.first != right.first ? left.first < right.first : left.second > right.second;
      });

      std::vector<uint64_t> open;

      for (const auto& [start, end] : spans) {
        while (!open.empty() && start >= open.back()) {
          open.pop_back();
        }

        const bool nested = open.empty() || end <= open.back();

        CHECK_MESSAGE(nested, "thread ", thread, " has a span [", start, ", ", end, "] that starts inside another");

        open.push_back(end);
      }
    }
  }
}

TEST_CASE("the trace holds every interval once, on its lane") {
  Fixture fixture;

  fixture.addParallelSystem();
  fixture.profiler.start();
  fixture.run(4);

  const std::vector<Event> events = fixture.trace();
  const std::vector<const Event*> spans = complete(events);

  size_t intervals = 0;

  for (uint32_t index = 0; index < fixture.profiler.frameCount(); ++index) {
    const FrameSample sample = fixture.profiler.frame(index);

    intervals += sample.intervals.size();

    for (const Interval& interval : sample.intervals) {
      if (interval.kind != IntervalKind::System) {
        continue;
      }

      uint32_t matches = 0;

      for (const Event* event : spans) {
        const bool isTheRun = event->category == "system" && event->name == interval.name && event->thread == interval.lane && event->timestamp == microseconds(interval.startNanoseconds) && event->duration == microseconds(interval.endNanoseconds - interval.startNanoseconds);

        matches += isTheRun ? 1 : 0;
      }

      CHECK(matches == 1);
    }
  }

  CHECK(intervals > 0);
  CHECK(spans.size() == intervals);
}

TEST_CASE("each frame, step and phase mark is named in the frames lane") {
  Fixture fixture;

  fixture.profiler.start();
  fixture.run(3);

  const std::vector<Event> events = fixture.trace();
  const FrameSample sample = fixture.profiler.frame(fixture.profiler.frameCount() - 1);

  uint32_t frameMarks = 0;
  uint32_t stepMarks = 0;
  uint32_t extractMarks = 0;
  uint32_t renderMarks = 0;

  for (const Event* event : complete(events)) {
    if (event->category != "frame") {
      continue;
    }

    CHECK(event->thread == oly::profiler::FramesLane);

    frameMarks += event->name == "frame " + std::to_string(sample.number) ? 1 : 0;
    stepMarks += event->name == "step 0" ? 1 : 0;
    extractMarks += event->name == "extract" ? 1 : 0;
    renderMarks += event->name == "render" ? 1 : 0;
  }

  CHECK(frameMarks == 1);
  CHECK(stepMarks >= 1);
  CHECK(extractMarks == fixture.profiler.frameCount());
  CHECK(renderMarks == fixture.profiler.frameCount());
}

TEST_CASE("a block span nests inside its system on the system's thread") {
  Fixture fixture;

  fixture.addParallelSystem();
  fixture.profiler.start();
  fixture.run(3);

  const std::vector<Event> events = fixture.trace();
  const std::vector<const Event*> spans = complete(events);

  uint32_t nested = 0;

  for (const Event* block : spans) {
    if (block->category != "blocks") {
      continue;
    }

    const uint64_t blockStart = trace_reader::nanosecondsOf(block->timestamp);
    const uint64_t blockEnd = blockStart + trace_reader::nanosecondsOf(block->duration);

    bool inside = false;
    bool sameThread = false;

    for (const Event* system : spans) {
      const bool isAnotherSpan = system->category != "system" || system->name != block->name || system->thread != block->thread;

      if (isAnotherSpan) {
        continue;
      }

      sameThread = true;

      const uint64_t systemStart = trace_reader::nanosecondsOf(system->timestamp);

      inside = inside || (blockStart >= systemStart && blockEnd <= systemStart + trace_reader::nanosecondsOf(system->duration));
    }

    if (sameThread) {
      CHECK(inside);
      ++nested;
    }
  }

  CHECK(nested > 0);
}

TEST_CASE("every lane is named") {
  Fixture fixture;

  fixture.profiler.start();
  fixture.run(3);

  std::vector<std::string> names(fixture.profiler.laneCount());
  uint32_t sortIndexes = 0;

  for (const Event& event : fixture.trace()) {
    if (event.phase != "M") {
      continue;
    }

    if (event.name == "thread_name") {
      REQUIRE(event.thread < names.size());
      CHECK(names[event.thread].empty());
      names[event.thread] = event.args.at("name").text;
    } else if (event.name == "thread_sort_index") {
      CHECK(event.args.at("sort_index").text == std::to_string(event.thread));
      ++sortIndexes;
    }
  }

  REQUIRE(names.size() == oly::profiler::FirstWorkerLane + threads - 1);
  CHECK(sortIndexes == names.size());
  CHECK(names[oly::profiler::FramesLane] == "frames");
  CHECK(names[oly::profiler::FrameThreadLane] == "frame");
  CHECK(names[oly::profiler::SimulationLane] == "simulation");

  for (uint32_t lane = oly::profiler::FirstWorkerLane; lane < names.size(); ++lane) {
    CHECK(names[lane] == "worker " + std::to_string(lane - oly::profiler::FirstWorkerLane + 1));
  }
}

TEST_CASE("a name with a quote or a backslash stays valid JSON") {
  Fixture fixture;

  fixture.engine.addSystem<&idle>(Update{}, "a\"b\\c");
  fixture.profiler.start();
  fixture.run(3);

  uint32_t found = 0;

  for (const Event& event : fixture.trace()) {
    found += event.category == "system" && event.name == "a\"b\\c" ? 1 : 0;
  }

  CHECK(found > 0);
}

TEST_CASE("a control character in a name is escaped") {
  Fixture fixture;

  fixture.engine.addSystem<&idle>(Update{}, "tab\there");
  fixture.profiler.start();
  fixture.run(3);

  std::ostringstream out;

  fixture.profiler.writeTrace(out);

  const std::string text = out.str();

  CHECK(text.contains("tab\\u0009here"));
  CHECK_FALSE(text.contains('\t'));
}

TEST_CASE("times are exact microseconds, padded to three decimals") {
  const std::pair<uint64_t, const char*> cases[] = {{0, "0.000"}, {7, "0.007"}, {1005, "1.005"}, {999999, "999.999"}, {1234567, "1234.567"}};

  for (const auto& [nanoseconds, text] : cases) {
    CAPTURE(nanoseconds);

    std::ostringstream out;

    oly::profiler::detail::writeMicroseconds(out, nanoseconds);

    CHECK(out.str() == text);
  }
}

TEST_CASE("a global locale with digit grouping leaves the numbers of the trace plain") {
  struct Grouping : std::numpunct<char> {
    char do_thousands_sep() const override {
      return ',';
    }

    std::string do_grouping() const override {
      return "\1";
    }
  };

  Fixture fixture;

  fixture.addParallelSystem(64);
  fixture.profiler.start();
  fixture.run(3);

  const std::locale previous = std::locale::global(std::locale(std::locale::classic(), new Grouping));

  const std::filesystem::path path = std::filesystem::temp_directory_path() / "oly_profiler_locale_trace.json";
  std::ostringstream stream;

  fixture.profiler.writeTrace(stream);

  const bool written = fixture.profiler.writeTrace(path);

  std::locale::global(previous);

  REQUIRE(written);

  std::ifstream file(path, std::ios::binary);
  const std::string fileText((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

  std::filesystem::remove(path);

  uint32_t blockNumbersAboveNine = 0;

  for (const std::string& text : {stream.str(), fileText}) {
    for (const Event& event : trace_reader::eventsOf(trace_reader::parse(text))) {
      if (event.category == "blocks") {
        blockNumbersAboveNine += std::stoul(event.args.at("blocks").text) > 9 ? 1 : 0;
      }
    }
  }

  CHECK(blockNumbersAboveNine > 0);
}

TEST_CASE("an unwritable path returns false") {
  Fixture fixture;

  fixture.profiler.start();
  fixture.run(3);

  CHECK_FALSE(fixture.profiler.writeTrace("missing/folder/trace.json"));
}
