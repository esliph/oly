#pragma once

#include <string_view>

#include "oly/assets/server.hpp"
#include "oly/assets/store.hpp"
#include "oly/canvas2d/canvas.hpp"
#include "oly/math/vector.hpp"
#include "oly/text2d/font.hpp"
#include "oly/text2d/text.hpp"

namespace oly::text2d {

  // Holds its arguments by reference: make one inside the system that takes them.
  class Writer {
   private:
    canvas2d::Canvas& canvas_;
    const assets::AssetServer& server_;
    const assets::Assets<Font>& fonts_;

   public:
    Writer(canvas2d::Canvas& canvas, const assets::AssetServer& server, const assets::Assets<Font>& fonts) noexcept;

    // position is on the baseline of the first line. Layer, blend and space are the canvas's, and its sampling is given
    // back. A font that is not loaded, or with no atlas, draws nothing; a size that is not finite and above 0 stops with OLY_ASSERT.
    void write(assets::Handle<Font> font, std::string_view text, math::Vector2 position, const TextStyle& style = {});
  };

}
