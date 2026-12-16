#include "frame_report.hpp"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <utility>
#include <vector>

#include "oly/app/system_parameters.hpp"
#include "oly/inspector_imgui/plugin.hpp"
#include "oly/render2d/plugin.hpp"
#include "statistics.hpp"

namespace enxame {
  namespace {
    using Clock = std::chrono::steady_clock;

    uint64_t percentileOrZero(std::vector<uint64_t> values, double percent) {
      return values.empty() ? 0 : percentile(values, percent);
    }

    class FrameReport {
     private:
      std::string path_;
      std::optional<Clock::time_point> previous_;
      std::vector<uint64_t> periods_;
      std::vector<uint64_t> renders_;
      std::vector<uint64_t> gpus_;
      uint64_t uploadedChunks_ = 0;
      uint64_t framesWithUploads_ = 0;
      uint64_t uploadedBytes_ = 0;
      uint32_t sprites_ = 0;

     public:
      explicit FrameReport(std::string path)
        : path_(std::move(path)) {}
      // A moved-from report has no path, so only one destructor writes the file.
      FrameReport(FrameReport&& other) noexcept
        : path_(std::exchange(other.path_, {})),
          previous_(other.previous_),
          periods_(std::move(other.periods_)),
          renders_(std::move(other.renders_)),
          gpus_(std::move(other.gpus_)),
          uploadedChunks_(other.uploadedChunks_),
          framesWithUploads_(other.framesWithUploads_),
          uploadedBytes_(other.uploadedBytes_),
          sprites_(other.sprites_) {}
      FrameReport& operator=(FrameReport&&) = delete;

      ~FrameReport() {
        if (!path_.empty()) {
          write();
        }
      }

      void record(Clock::time_point now, const oly::render2d::Statistics& statistics) {
        if (previous_) {
          periods_.push_back(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(now - *previous_).count()));
        }

        previous_ = now;
        renders_.push_back(statistics.renderNanoseconds);

        if (statistics.gpuNanoseconds != 0) {
          gpus_.push_back(statistics.gpuNanoseconds);
        }

        uploadedChunks_ += statistics.chunksUploaded;
        framesWithUploads_ += statistics.chunksUploaded != 0 ? 1 : 0;
        uploadedBytes_ += statistics.bytesUploaded;
        sprites_ = statistics.sprites;
      }

     private:
      void write() const {
        std::FILE* file = std::fopen(path_.c_str(), "w");

        if (file == nullptr) {
          std::fprintf(stderr, "enxame: cannot write %s\n", path_.c_str());

          return;
        }

        const auto number = [](uint64_t value) { return static_cast<unsigned long long>(value); };
        std::fprintf(file,
                     "{\n  \"frames\": %llu,\n  \"periodP50\": %llu,\n  \"periodP99\": %llu,\n  \"renderP50\": %llu,\n  \"gpuP50\": %llu,\n"
                     "  \"uploadedChunks\": %llu,\n  \"framesWithUploads\": %llu,\n  \"uploadedBytes\": %llu,\n  \"sprites\": %u\n}\n",
                     number(renders_.size()), number(percentileOrZero(periods_, 50)), number(percentileOrZero(periods_, 99)), number(percentileOrZero(renders_, 50)), number(percentileOrZero(gpus_, 50)),
                     number(uploadedChunks_), number(framesWithUploads_), number(uploadedBytes_), sprites_);
        std::fclose(file);
      }
    };

    struct ReportFrame {};

    void recordFrame(oly::app::FrameRes<FrameReport> report, oly::app::FrameRes<const oly::render2d::Statistics> statistics) {
      report->record(Clock::now(), *statistics);
    }
  }

  void addFrameReport(oly::app::Engine& engine, std::string path) {
    engine.frameResource<oly::render2d::Statistics>().measureGpu = true;
    engine.insertFrameResource(FrameReport(std::move(path)));
    engine.addPhase<ReportFrame>(oly::app::Frame{}).after<oly::inspector_imgui::Overlay>();
    engine.addSystem<&recordFrame>(ReportFrame{}, "recordFrame");
  }
}
