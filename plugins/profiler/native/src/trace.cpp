#include <cstdio>
#include <fstream>
#include <locale>
#include <ostream>
#include <string>

#include "oly/profiler/detail/trace_format.hpp"
#include "oly/profiler/plugin.hpp"

namespace oly::profiler {
  namespace {
    void writeString(std::ostream& out, std::string_view text) {
      out << '"';

      for (const char character : text) {
        if (character == '"' || character == '\\') {
          out << '\\' << character;
        } else if (static_cast<unsigned char>(character) < 0x20) {
          char escape[7];
          std::snprintf(escape, sizeof escape, "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(character)));
          out << escape;
        } else {
          out << character;
        }
      }

      out << '"';
    }

    // A game's global locale must not put a separator in a number of the JSON.
    class ClassicLocale {
     private:
      std::ostream& out_;
      std::locale previous_;

     public:
      explicit ClassicLocale(std::ostream& out)
        : out_(out),
          previous_(out.imbue(std::locale::classic())) {}
      ClassicLocale(const ClassicLocale&) = delete;
      ClassicLocale& operator=(const ClassicLocale&) = delete;
      ~ClassicLocale() {
        out_.imbue(previous_);
      }
    };

    const char* categoryOf(IntervalKind kind) {
      switch (kind) {
        case IntervalKind::System:
          return "system";
        case IntervalKind::Blocks:
          return "blocks";
        case IntervalKind::Flush:
          return "flush";
        default:
          return "frame";
      }
    }

    void writeName(std::ostream& out, const Interval& interval, uint64_t frameNumber, uint32_t step) {
      switch (interval.kind) {
        case IntervalKind::Frame:
          writeString(out, "frame " + std::to_string(frameNumber));
          break;
        case IntervalKind::Step:
          writeString(out, "step " + std::to_string(step));
          break;
        default:
          writeString(out, interval.name);
      }
    }

    void writeArguments(std::ostream& out, const Interval& interval) {
      out << '{';

      if (interval.kind == IntervalKind::System) {
        out << "\"phase\":";
        writeString(out, interval.phaseName);
        out << ",\"blocks\":" << interval.blocks;
      } else if (interval.kind == IntervalKind::Blocks) {
        out << "\"blocks\":" << interval.blocks;
      }

      out << '}';
    }

    void writeInterval(std::ostream& out, const Interval& interval, uint64_t frameNumber, uint32_t step) {
      out << "{\"name\":";
      writeName(out, interval, frameNumber, step);
      out << ",\"cat\":\"" << categoryOf(interval.kind) << "\",\"ph\":\"X\",\"ts\":";
      detail::writeMicroseconds(out, interval.startNanoseconds);
      out << ",\"dur\":";
      detail::writeMicroseconds(out, interval.endNanoseconds - interval.startNanoseconds);
      out << ",\"pid\":1,\"tid\":" << interval.lane << ",\"args\":";
      writeArguments(out, interval);
      out << '}';
    }
  }

  namespace detail {
    void writeMicroseconds(std::ostream& out, uint64_t nanoseconds) {
      char text[32];
      std::snprintf(text, sizeof text, "%llu.%03llu", static_cast<unsigned long long>(nanoseconds / 1000), static_cast<unsigned long long>(nanoseconds % 1000));
      out << text;
    }
  }

  void Plugin::writeTrace(std::ostream& out) const {
    const ClassicLocale classicLocale(out);
    out << "{\"traceEvents\":[";
    const char* separator = "\n";

    for (uint32_t lane = 0; lane < laneCount(); ++lane) {
      out << separator << "{\"name\":\"thread_name\",\"ph\":\"M\",\"pid\":1,\"tid\":" << lane << ",\"args\":{\"name\":";
      writeString(out, laneName(lane));
      out << "}},\n{\"name\":\"thread_sort_index\",\"ph\":\"M\",\"pid\":1,\"tid\":" << lane << ",\"args\":{\"sort_index\":" << lane << "}}";
      separator = ",\n";
    }

    for (uint32_t index = 0; index < kept_; ++index) {
      const FrameSample sample = frame(index);
      uint32_t step = 0;

      for (const Interval& interval : sample.intervals) {
        out << separator;
        writeInterval(out, interval, sample.number, step);
        step += interval.kind == IntervalKind::Step ? 1 : 0;
      }
    }

    out << "\n]}\n";
  }

  bool Plugin::writeTrace(const std::filesystem::path& path) const {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);

    if (!file) {
      return false;
    }

    writeTrace(file);
    file.flush();

    return file.good();
  }
}
