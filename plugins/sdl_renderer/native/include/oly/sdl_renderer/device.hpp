#pragma once

#include "oly/app/host_devices.hpp"

struct SDL_Renderer;

namespace oly::sdl_renderer {

  // The GpuDevice over an SDL_Renderer on the window of the HostWindow. A draw system takes FrameRes<sdl_renderer::Device> and
  // draws on renderer(); it is mutable, so two draw systems of one phase need an order.
  class Device final : public app::GpuDevice {
   private:
    app::HostWindow& window_;
    SDL_Renderer* renderer_;
    app::FrameReceiver* receiver_ = nullptr;
    app::Extent appliedLogicalSize_{0, 0};
    bool requestedVsync_ = true;
    bool vsync_ = false;

   public:
    // Throws std::runtime_error with SDL's message when SDL cannot create the renderer.
    explicit Device(app::HostWindow& window);
    ~Device() override;
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    SDL_Renderer* renderer() const noexcept;

    // The Engine passes DisplaySettings::vsync here before the first beginFrame and whenever it changes; a game that calls this directly leaves the device and DisplaySettings disagreeing. A mode the driver refuses is
    // dropped: vsync() is the mode in effect.
    void setVsync(bool enabled) noexcept override;
    bool vsync() const noexcept override;

    // The image is the whole window, whatever viewport, clip, scale or render target a draw system left; they are still there after
    // the frame.
    void setFrameReceiver(app::FrameReceiver* receiver) noexcept override;

    // False when the window is minimized or has no pixels. Otherwise applies the window's logical size, if it changed, and clears.
    bool beginFrame() override;
    // Throws std::runtime_error with SDL's message when the frame cannot be read for the receiver.
    void present() override;

   private:
    void applyVsync();
  };

}
