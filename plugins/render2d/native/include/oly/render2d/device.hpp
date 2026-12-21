#pragma once

#include <SDL3/SDL_gpu.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>

#include "oly/app/host_devices.hpp"

struct SDL_Window;

namespace oly::render2d {
  namespace detail {
    class Renderer;
  }

  // The GpuDevice over an SDL_GPUDevice on the window of the HostWindow. Every pass of a frame draws into target(), on
  // commandBuffer(); present copies target() to the swapchain and submits. A draw system takes FrameRes<render2d::Device>.
  class Device final : public app::GpuDevice {
   private:
    app::HostWindow& window_;
    SDL_Window* sdlWindow_;
    SDL_GPUDevice* gpu_;
    SDL_GPUCommandBuffer* commandBuffer_ = nullptr;
    SDL_GPUTexture* swapchain_ = nullptr;
    SDL_GPUTexture* target_ = nullptr;
    app::Extent targetSize_{0, 0};
    app::Extent swapchainSize_{0, 0};
    std::unique_ptr<detail::Renderer> renderer_;
    SDL_GPUFence* fence_ = nullptr;
    std::chrono::steady_clock::time_point submitted_{};
    uint64_t lastGpuNanoseconds_ = 0;
    bool measureGpu_ = false;
    bool requestedVsync_ = true;
    SDL_GPUPresentMode presentMode_ = SDL_GPU_PRESENTMODE_VSYNC;

   public:
    // Throws std::runtime_error with SDL's message when SDL cannot create the device or claim the window.
    explicit Device(app::HostWindow& window);
    ~Device() override;
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    SDL_GPUDevice* gpu() const noexcept;
    SDL_GPUCommandBuffer* commandBuffer() const noexcept;
    SDL_GPUTexture* target() const noexcept;
    SDL_GPUTextureFormat targetFormat() const noexcept;
    app::Extent targetSize() const noexcept;
    app::Extent logicalSize() const noexcept;
    detail::Renderer& renderer() noexcept;

    // While on, each present takes a fence and the next beginFrame waits on it.
    void setMeasureGpu(bool measure) noexcept;
    // From the submit of the last measured frame until the next beginFrame saw its fence signaled: an upper bound of the
    // frame's GPU time, with the queue wait and the CPU time between the two calls. 0 before the first measurement.
    uint64_t lastGpuNanoseconds() const noexcept;

    // The Engine passes DisplaySettings::vsync here before the first beginFrame and whenever it changes; a game that calls this directly leaves the device and DisplaySettings disagreeing. Off presents in mailbox mode, or
    // immediate where the window has no mailbox; a window with neither keeps vsync: vsync() is the mode in effect.
    void setVsync(bool enabled) noexcept override;
    bool vsync() const noexcept override;

    // False when no swapchain texture is acquired (minimized, swapchain recreated): the command buffer is cancelled.
    // Otherwise re-creates the target if the window's pixel size changed and clears it to black. Throws std::runtime_error
    // with SDL's message when SDL fails to change the present mode, to acquire the command buffer or the swapchain texture,
    // or to create the target.
    bool beginFrame() override;
    // Throws std::runtime_error with SDL's message when SDL fails to submit the frame.
    void present() override;

   private:
    std::optional<SDL_GPUPresentMode> unpacedPresentMode() const;
    void applyPresentMode();
    void recreateTarget(app::Extent pixels);
    void clearTarget();
    void collectFence();
  };
}
