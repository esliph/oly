#include "oly/sdl_renderer/device.hpp"

#include <SDL3/SDL.h>

#include <memory>
#include <stdexcept>
#include <string>

#include "oly/core/assert.hpp"

namespace oly::sdl_renderer {

  namespace {

    struct SurfaceDeleter {
      void operator()(SDL_Surface* surface) const noexcept {
        SDL_DestroySurface(surface);
      }
    };

    using Surface = std::unique_ptr<SDL_Surface, SurfaceDeleter>;

    // SDL reads only the current viewport of the current target: both are widened to the whole window for the read and put back.
    Surface readWindow(SDL_Renderer* renderer) {
      SDL_Texture* target = SDL_GetRenderTarget(renderer);

      SDL_SetRenderTarget(renderer, nullptr);

      int logicalWidth = 0;
      int logicalHeight = 0;
      SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
      SDL_Rect viewport{};
      // Restored as unset when it was: a viewport set to the window's size would stop following the window.
      const bool hasViewport = SDL_RenderViewportSet(renderer);

      SDL_GetRenderLogicalPresentation(renderer, &logicalWidth, &logicalHeight, &mode);
      SDL_GetRenderViewport(renderer, &viewport);
      SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
      SDL_SetRenderViewport(renderer, nullptr);

      Surface surface(SDL_RenderReadPixels(renderer, nullptr));

      if (surface != nullptr && surface->format != SDL_PIXELFORMAT_RGBA32) {
        surface.reset(SDL_ConvertSurface(surface.get(), SDL_PIXELFORMAT_RGBA32));
      }

      SDL_SetRenderLogicalPresentation(renderer, logicalWidth, logicalHeight, mode);
      SDL_SetRenderViewport(renderer, hasViewport ? &viewport : nullptr);
      SDL_SetRenderTarget(renderer, target);

      if (surface == nullptr) {
        throw std::runtime_error(std::string("SDL read pixels: ") + SDL_GetError());
      }

      return surface;
    }

  }

  Device::Device(app::HostWindow& window)
    : window_(window),
      renderer_(SDL_CreateRenderer(static_cast<SDL_Window*>(window.nativeHandle()), nullptr)) {
    if (renderer_ == nullptr) {
      throw std::runtime_error(std::string("SDL renderer: ") + SDL_GetError());
    }

    // Where the driver has no vsync, the dummy driver included, SDL emulates it by sleeping in present until the display's
    // refresh interval (60 Hz with no display): a headless run is paced too until setVsync(false).
    applyVsync();
  }

  Device::~Device() {
    SDL_DestroyRenderer(renderer_);
  }

  SDL_Renderer* Device::renderer() const noexcept {
    return renderer_;
  }

  void Device::setVsync(bool enabled) noexcept {
    requestedVsync_ = enabled;
  }

  bool Device::vsync() const noexcept {
    return vsync_;
  }

  void Device::setFrameReceiver(app::FrameReceiver* receiver) noexcept {
    OLY_ASSERT(receiver == nullptr || receiver_ == nullptr, "setFrameReceiver: a receiver is already set");

    receiver_ = receiver;
  }

  bool Device::beginFrame() {
    const app::Extent pixels = window_.pixelSize();
    const bool minimized = (SDL_GetWindowFlags(static_cast<SDL_Window*>(window_.nativeHandle())) & SDL_WINDOW_MINIMIZED) != 0;

    const bool hasNothingToShow = minimized || pixels.width == 0 || pixels.height == 0;

    if (hasNothingToShow) {
      return false;
    }

    if (requestedVsync_ != vsync_) {
      applyVsync();
    }

    const app::Extent logical = window_.logicalSize();

    if (logical.width != appliedLogicalSize_.width || logical.height != appliedLogicalSize_.height) {
      if (!SDL_SetRenderLogicalPresentation(renderer_, static_cast<int>(logical.width), static_cast<int>(logical.height), SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
        throw std::runtime_error(std::string("SDL logical presentation: ") + SDL_GetError());
      }

      appliedLogicalSize_ = logical;
    }

    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);

    return true;
  }

  void Device::present() {
    if (receiver_ == nullptr) {
      SDL_RenderPresent(renderer_);

      return;
    }

    // Read before the present, which leaves the back buffer undefined, and delivered after it: an exception of the receiver finds
    // the frame presented.
    const Surface surface = readWindow(renderer_);

    SDL_RenderPresent(renderer_);

    const size_t bytes = static_cast<size_t>(surface->pitch) * static_cast<size_t>(surface->h);

    receiver_->receive({
      .pixels = {static_cast<const uint8_t*>(surface->pixels), bytes},
      .size = {static_cast<uint32_t>(surface->w), static_cast<uint32_t>(surface->h)},
      .rowBytes = static_cast<uint32_t>(surface->pitch),
    });
  }

  void Device::applyVsync() {
    if (SDL_SetRenderVSync(renderer_, requestedVsync_ ? 1 : 0)) {
      vsync_ = requestedVsync_;
    } else {
      requestedVsync_ = vsync_;
    }
  }

}
