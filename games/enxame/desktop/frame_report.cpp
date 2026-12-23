#include "frame_report.hpp"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <utility>

#include "frame_samples.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/render2d/plugin.hpp"

#if OLY_DEV_PLUGINS
#include "oly/inspector_imgui/plugin.hpp"
#endif

namespace enxame {

  namespace {

    using Clock = std::chrono::steady_clock;

    // Chosen, not measured: render2d-window.md documents what both values make the percentiles cover.
    constexpr size_t SampleCapacity = 8192;
    constexpr uint32_t MeasureGpuEvery = 16;

    class FrameReport {
     private:
      std::string path_;
      FrameSamples samples_{SampleCapacity, MeasureGpuEvery};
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
          samples_(std::move(other.samples_)),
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

      void record(Clock::time_point now, oly::render2d::Statistics& statistics) {
        samples_.record(now, statistics.renderNanoseconds, statistics.gpuNanoseconds);
        statistics.measureGpu = samples_.measuresNextFrame();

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
        const unsigned long long periodP50 = number(samples_.periods().percentileOrZero(50));
        const unsigned long long periodP99 = number(samples_.periods().percentileOrZero(99));
        const unsigned long long renderP50 = number(samples_.renders().percentileOrZero(50));
        const unsigned long long gpuP50 = number(samples_.gpus().percentileOrZero(50));

        std::fprintf(file,
                     "{\n  \"frames\": %llu,\n  \"periodP50\": %llu,\n  \"periodP99\": %llu,\n  \"renderP50\": %llu,\n  \"gpuP50\": %llu,\n"
                     "  \"uploadedChunks\": %llu,\n  \"framesWithUploads\": %llu,\n  \"uploadedBytes\": %llu,\n  \"sprites\": %u\n}\n",
                     number(samples_.frames()), periodP50, periodP99, renderP50, gpuP50,
                     number(uploadedChunks_), number(framesWithUploads_), number(uploadedBytes_), sprites_);
        std::fclose(file);
      }
    };

    struct ReportFrame {};

    void recordFrame(oly::app::FrameRes<FrameReport> report, oly::app::FrameRes<oly::render2d::Statistics> statistics) {
      report->record(Clock::now(), *statistics);
    }

  }

  void addFrameReport(oly::app::Engine& engine, std::string path) {
    engine.insertFrameResource(FrameReport(std::move(path)));
#if OLY_DEV_PLUGINS
    engine.addPhase<ReportFrame>(oly::app::Frame{}).after<oly::inspector_imgui::Overlay>();
#else
    engine.addPhase<ReportFrame>(oly::app::Frame{}).after<oly::app::Render>();
#endif
    engine.addSystem<&recordFrame>(ReportFrame{}, "recordFrame");
  }

}
