#include "oly/render2d/device.hpp"

#include <SDL3/SDL.h>

#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>

#include "oly/core/assert.hpp"
#include "renderer.hpp"

namespace oly::render2d {

  namespace {

    constexpr SDL_GPUTextureFormat TargetFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

    [[noreturn]] void fail(const char* what) {
      throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
    }

    class MappedDownload {
     private:
      SDL_GPUDevice* gpu_;
      SDL_GPUTransferBuffer* buffer_;
      const uint8_t* pixels_;

     public:
      MappedDownload(SDL_GPUDevice* gpu, SDL_GPUTransferBuffer* buffer)
        : gpu_(gpu),
          buffer_(buffer),
          pixels_(static_cast<const uint8_t*>(SDL_MapGPUTransferBuffer(gpu, buffer, false))) {
        if (pixels_ == nullptr) {
          fail("SDL GPU map");
        }
      }

      ~MappedDownload() {
        SDL_UnmapGPUTransferBuffer(gpu_, buffer_);
      }

      MappedDownload(const MappedDownload&) = delete;
      MappedDownload& operator=(const MappedDownload&) = delete;

      const uint8_t* pixels() const noexcept {
        return pixels_;
      }
    };

  }

  Device::Device(app::HostWindow& window)
    : window_(window),
      sdlWindow_(static_cast<SDL_Window*>(window.nativeHandle())),
      gpu_(SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, nullptr)) {
    if (gpu_ == nullptr) {
      fail("SDL GPU device");
    }

    if (!SDL_ClaimWindowForGPUDevice(gpu_, sdlWindow_)) {
      SDL_DestroyGPUDevice(gpu_);
      fail("SDL GPU claim window");
    }

    if (!SDL_SetGPUSwapchainParameters(gpu_, sdlWindow_, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, SDL_GPU_PRESENTMODE_VSYNC)) {
      SDL_ReleaseWindowFromGPUDevice(gpu_, sdlWindow_);
      SDL_DestroyGPUDevice(gpu_);
      fail("SDL GPU swapchain parameters");
    }

    try {
      renderer_ = std::make_unique<detail::Renderer>(gpu_, TargetFormat);
    } catch (...) {
      SDL_ReleaseWindowFromGPUDevice(gpu_, sdlWindow_);
      SDL_DestroyGPUDevice(gpu_);

      throw;
    }
  }

  Device::~Device() {
    SDL_WaitForGPUIdle(gpu_);
    renderer_.reset();

    if (fence_ != nullptr) {
      SDL_ReleaseGPUFence(gpu_, fence_);
    }

    if (target_ != nullptr) {
      SDL_ReleaseGPUTexture(gpu_, target_);
    }

    if (download_ != nullptr) {
      SDL_ReleaseGPUTransferBuffer(gpu_, download_);
    }

    SDL_ReleaseWindowFromGPUDevice(gpu_, sdlWindow_);
    SDL_DestroyGPUDevice(gpu_);
  }

  SDL_GPUDevice* Device::gpu() const noexcept {
    return gpu_;
  }

  SDL_GPUCommandBuffer* Device::commandBuffer() const noexcept {
    return commandBuffer_;
  }

  SDL_GPUTexture* Device::target() const noexcept {
    return target_;
  }

  SDL_GPUTextureFormat Device::targetFormat() const noexcept {
    return TargetFormat;
  }

  app::Extent Device::targetSize() const noexcept {
    return targetSize_;
  }

  app::Extent Device::logicalSize() const noexcept {
    return window_.logicalSize();
  }

  detail::Renderer& Device::renderer() noexcept {
    return *renderer_;
  }

  void Device::setMeasureGpu(bool measure) noexcept {
    measureGpu_ = measure;
  }

  uint64_t Device::lastGpuNanoseconds() const noexcept {
    return lastGpuNanoseconds_;
  }

  void Device::setVsync(bool enabled) noexcept {
    requestedVsync_ = enabled;
  }

  bool Device::vsync() const noexcept {
    return presentMode_ == SDL_GPU_PRESENTMODE_VSYNC;
  }

  void Device::setFrameReceiver(app::FrameReceiver* receiver) noexcept {
    OLY_ASSERT(receiver == nullptr || receiver_ == nullptr, "setFrameReceiver: a receiver is already set");

    receiver_ = receiver;
  }

  bool Device::beginFrame() {
    collectFence();

    const app::Extent pixels = window_.pixelSize();
    const bool minimized = (SDL_GetWindowFlags(sdlWindow_) & SDL_WINDOW_MINIMIZED) != 0;

    const bool hasNothingToShow = minimized || pixels.width == 0 || pixels.height == 0;

    if (hasNothingToShow) {
      return false;
    }

    if (requestedVsync_ != vsync()) {
      applyPresentMode();
    }

    commandBuffer_ = SDL_AcquireGPUCommandBuffer(gpu_);

    if (commandBuffer_ == nullptr) {
      fail("SDL GPU command buffer");
    }

    swapchain_ = nullptr;

    if (!SDL_WaitAndAcquireGPUSwapchainTexture(commandBuffer_, sdlWindow_, &swapchain_, &swapchainSize_.width, &swapchainSize_.height)) {
      SDL_CancelGPUCommandBuffer(commandBuffer_);
      commandBuffer_ = nullptr;
      fail("SDL GPU swapchain texture");
    }

    // Not an error: SDL gives no texture while the window is hidden or its swapchain is being recreated.
    if (swapchain_ == nullptr) {
      SDL_CancelGPUCommandBuffer(commandBuffer_);
      commandBuffer_ = nullptr;

      return false;
    }

    const bool isTargetStale = target_ == nullptr || targetSize_.width != pixels.width || targetSize_.height != pixels.height;

    if (isTargetStale) {
      recreateTarget(pixels);
    }

    clearTarget();

    return true;
  }

  void Device::present() {
    if (commandBuffer_ == nullptr) {
      return;
    }

    SDL_GPUBlitInfo blit{};
    blit.source.texture = target_;
    blit.source.w = targetSize_.width;
    blit.source.h = targetSize_.height;
    blit.destination.texture = swapchain_;
    blit.destination.w = swapchainSize_.width;
    blit.destination.h = swapchainSize_.height;
    blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
    blit.filter = SDL_GPU_FILTER_NEAREST;

    SDL_BlitGPUTexture(commandBuffer_, &blit);

    const bool isRecording = receiver_ != nullptr;

    if (isRecording) {
      copyTargetToDownload();
    }

    SDL_GPUFence* fence = nullptr;
    bool submitted = false;

    if (measureGpu_ || isRecording) {
      submitted_ = std::chrono::steady_clock::now();
      fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commandBuffer_);
      submitted = fence != nullptr;
    } else {
      submitted = SDL_SubmitGPUCommandBuffer(commandBuffer_);
    }

    commandBuffer_ = nullptr;
    swapchain_ = nullptr;

    if (!submitted) {
      fail("SDL GPU submit");
    }

    if (isRecording) {
      deliverDownload(fence);
    } else {
      fence_ = fence;
    }
  }

  std::optional<SDL_GPUPresentMode> Device::unpacedPresentMode() const {
    // Mailbox first: both modes stop pacing the loop, and mailbox does not tear.
    for (const SDL_GPUPresentMode mode : {SDL_GPU_PRESENTMODE_MAILBOX, SDL_GPU_PRESENTMODE_IMMEDIATE}) {
      if (SDL_WindowSupportsGPUPresentMode(gpu_, sdlWindow_, mode)) {
        return mode;
      }
    }

    return std::nullopt;
  }

  void Device::applyPresentMode() {
    const std::optional<SDL_GPUPresentMode> mode = requestedVsync_ ? SDL_GPU_PRESENTMODE_VSYNC : unpacedPresentMode();

    if (!mode.has_value()) {
      requestedVsync_ = true;
      return;
    }

    if (!SDL_SetGPUSwapchainParameters(gpu_, sdlWindow_, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, *mode)) {
      fail("SDL GPU swapchain parameters");
    }

    presentMode_ = *mode;
  }

  void Device::collectFence() {
    if (fence_ == nullptr) {
      return;
    }

    if (SDL_WaitForGPUFences(gpu_, true, &fence_, 1)) {
      measureSinceSubmit();
    }

    SDL_ReleaseGPUFence(gpu_, fence_);
    fence_ = nullptr;
  }

  void Device::measureSinceSubmit() noexcept {
    const std::chrono::steady_clock::duration elapsed = std::chrono::steady_clock::now() - submitted_;

    lastGpuNanoseconds_ = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count());
  }

  void Device::copyTargetToDownload() {
    const bool isDownloadStale = download_ == nullptr || downloadSize_.width != targetSize_.width || downloadSize_.height != targetSize_.height;

    if (isDownloadStale) {
      if (download_ != nullptr) {
        SDL_ReleaseGPUTransferBuffer(gpu_, download_);
      }

      SDL_GPUTransferBufferCreateInfo info{};
      info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
      info.size = targetSize_.width * targetSize_.height * 4;

      download_ = SDL_CreateGPUTransferBuffer(gpu_, &info);

      if (download_ == nullptr) {
        // SDL forbids canceling a command buffer that has acquired a swapchain texture.
        SDL_SubmitGPUCommandBuffer(commandBuffer_);
        commandBuffer_ = nullptr;
        fail("SDL GPU download buffer");
      }

      downloadSize_ = targetSize_;
    }

    SDL_GPUTextureRegion source{};
    source.texture = target_;
    source.w = targetSize_.width;
    source.h = targetSize_.height;
    source.d = 1;

    SDL_GPUTextureTransferInfo destination{};
    destination.transfer_buffer = download_;

    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commandBuffer_);

    SDL_DownloadFromGPUTexture(pass, &source, &destination);
    SDL_EndGPUCopyPass(pass);
  }

  void Device::deliverDownload(SDL_GPUFence* fence) {
    const bool waited = SDL_WaitForGPUFences(gpu_, true, &fence, 1);

    if (waited && measureGpu_) {
      measureSinceSubmit();
    }

    SDL_ReleaseGPUFence(gpu_, fence);

    if (!waited) {
      fail("SDL GPU fence");
    }

    const MappedDownload mapped(gpu_, download_);
    const uint32_t rowBytes = downloadSize_.width * 4;

    receiver_->receive({
      .pixels = {mapped.pixels(), static_cast<size_t>(rowBytes) * downloadSize_.height},
      .size = downloadSize_,
      .rowBytes = rowBytes,
    });
  }

  void Device::recreateTarget(app::Extent pixels) {
    SDL_WaitForGPUIdle(gpu_);

    if (target_ != nullptr) {
      SDL_ReleaseGPUTexture(gpu_, target_);
      target_ = nullptr;
    }

    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = TargetFormat;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = pixels.width;
    info.height = pixels.height;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;

    target_ = SDL_CreateGPUTexture(gpu_, &info);

    if (target_ == nullptr) {
      // SDL forbids canceling a command buffer that has acquired a swapchain texture.
      SDL_SubmitGPUCommandBuffer(commandBuffer_);
      commandBuffer_ = nullptr;
      fail("SDL GPU target");
    }

    targetSize_ = pixels;
  }

  void Device::clearTarget() {
    SDL_GPUColorTargetInfo color{};
    color.texture = target_;
    color.clear_color = {0.0f, 0.0f, 0.0f, 1.0f};
    color.load_op = SDL_GPU_LOADOP_CLEAR;
    color.store_op = SDL_GPU_STOREOP_STORE;

    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commandBuffer_, &color, 1, nullptr);
    SDL_EndGPURenderPass(pass);
  }

}
