#include "target_capture.hpp"

#include <doctest/doctest.h>

#include <cstring>

namespace render2d_testing {

  void captureTarget(oly::app::FrameRes<oly::render2d::Device> device, oly::app::FrameRes<TargetCapture> capture) {
    SDL_GPUDevice* gpu = device->gpu();

    if (capture->buffer != nullptr) {
      SDL_ReleaseGPUTransferBuffer(gpu, capture->buffer);
    }

    const oly::app::Extent size = device->targetSize();

    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = size.width * size.height * 4;

    capture->buffer = SDL_CreateGPUTransferBuffer(gpu, &info);
    capture->size = size;

    REQUIRE(capture->buffer != nullptr);

    SDL_GPUTextureRegion region{};
    region.texture = device->target();
    region.w = size.width;
    region.h = size.height;
    region.d = 1;

    SDL_GPUTextureTransferInfo destination{};
    destination.transfer_buffer = capture->buffer;

    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(device->commandBuffer());

    SDL_DownloadFromGPUTexture(pass, &region, &destination);
    SDL_EndGPUCopyPass(pass);
  }

  Rgba capturedPixel(oly::app::Engine& engine, uint32_t x, uint32_t y) {
    TargetCapture& capture = engine.frameResource<TargetCapture>();

    if (capture.buffer != nullptr) {
      SDL_GPUDevice* gpu = engine.frameResource<oly::render2d::Device>().gpu();

      SDL_WaitForGPUIdle(gpu);

      const size_t bytes = static_cast<size_t>(capture.size.width) * capture.size.height * 4;
      const void* mapped = SDL_MapGPUTransferBuffer(gpu, capture.buffer, false);

      REQUIRE(mapped != nullptr);

      capture.pixels.resize(bytes);
      std::memcpy(capture.pixels.data(), mapped, bytes);
      SDL_UnmapGPUTransferBuffer(gpu, capture.buffer);

      SDL_ReleaseGPUTransferBuffer(gpu, capture.buffer);
      capture.buffer = nullptr;
    }

    REQUIRE(x < capture.size.width);
    REQUIRE(y < capture.size.height);

    const uint8_t* texel = capture.pixels.data() + (static_cast<size_t>(y) * capture.size.width + x) * 4;

    return {texel[0], texel[1], texel[2], texel[3]};
  }

}
