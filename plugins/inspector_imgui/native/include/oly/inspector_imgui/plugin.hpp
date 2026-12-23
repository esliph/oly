#pragma once

#include <memory>

#include "oly/app/plugin.hpp"

namespace oly::inspector_imgui {

  namespace detail {

    class Frontend;

  }

  // The extraction phase that builds the panel, after render2d::CollectAtlases: buildPanel reads and edits the World, so it takes the whole
  // World and no other extraction system may run beside it.
  struct Panel {};

  // The render phase that draws the panel, after Render.
  struct Overlay {};

  // A Dear ImGui panel over the game, drawn in window pixels, for the desktop host. Without a native_host::Window frame
  // resource (a headless run) it registers nothing. It draws on the render2d::Device, so the game declares render2d;
  // the panel builds on the first frame, when the device exists. A click or a key the panel takes does not reach the action map.
  class Plugin final : public app::Plugin {
   private:
    std::unique_ptr<detail::Frontend> frontend_;

   public:
    Plugin();
    ~Plugin() override;

    void install(app::Engine& engine) override;
  };

}
