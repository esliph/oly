#include "oly/sdl_renderer/device.hpp"

#include <SDL3/SDL.h>

#include <stdexcept>
#include <string>

namespace oly::sdl_renderer {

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
    SDL_RenderPresent(renderer_);
  }

  void Device::applyVsync() {
    if (SDL_SetRenderVSync(renderer_, requestedVsync_ ? 1 : 0)) {
      vsync_ = requestedVsync_;
    } else {
      requestedVsync_ = vsync_;
    }
  }

}
