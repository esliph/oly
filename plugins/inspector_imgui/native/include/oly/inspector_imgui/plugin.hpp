#pragma once

#include <memory>

#include "oly/app/plugin.hpp"

namespace oly::inspector_imgui {
  namespace detail {
    class Frontend;
  }

  // The frame phase that draws the panel, after Render.
  struct Overlay {};

  // A Dear ImGui panel over the game, drawn in window pixels, for the desktop host. Without a native_host::Surface in the
  // World (a headless run) it registers nothing. A click or a key the panel takes does not reach the action map.
  class Plugin final : public app::Plugin {
   private:
    std::unique_ptr<detail::Frontend> frontend_;

   public:
    Plugin();
    ~Plugin() override;

    void install(app::Engine& engine) override;
  };
}
