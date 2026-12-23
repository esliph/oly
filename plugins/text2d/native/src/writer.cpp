#include "oly/text2d/writer.hpp"

#include <cmath>
#include <cstddef>

#include "line.hpp"
#include "oly/core/assert.hpp"
#include "utf8.hpp"

namespace oly::text2d {

  namespace {

    // The share of a line's width that stays on the left of the position.
    float leftShareOf(Align align) {
      switch (align) {
        case Align::Left:
          return 0.0f;
        case Align::Center:
          return 0.5f;
        case Align::Right:
          return 1.0f;
      }

      return 0.0f;
    }

    // Whole font pixels, so the text on the screen is sharp.
    math::Vector2 snapped(math::Vector2 pen, float scale) {
      return {std::round(pen.x / scale) * scale, std::round(pen.y / scale) * scale};
    }

  }

  Writer::Writer(canvas2d::Canvas& canvas, const assets::AssetServer& server, const assets::Assets<Font>& fonts) noexcept
    : canvas_(canvas),
      server_(server),
      fonts_(fonts) {}

  void Writer::write(assets::Handle<Font> font, std::string_view text, math::Vector2 position, const TextStyle& style) {
    OLY_ASSERT(!style.size || (std::isfinite(*style.size) && *style.size > 0.0f), "write: size={} is not a finite size above 0", *style.size);

    const Font* loaded = fonts_.get(font);

    if (loaded == nullptr) {
      return;
    }

    const assets::Handle<render2d::Atlas> atlas = server_.dependency<render2d::Atlas>(font, 0);

    // A batch with a null atlas is a solid shape, so each letter would be a white block.
    if (atlas.isNull()) {
      return;
    }

    const float scale = style.size.value_or(loaded->pixels) / loaded->pixels;
    const bool isOnScreen = canvas_.space() == render2d::Space::Screen;
    const float leftShare = leftShareOf(style.align);
    const render2d::Sampling canvasSampling = canvas_.sampling();
    float baseline = position.y;
    size_t lineEnd = 0;

    canvas_.setSampling(style.sampling);

    do {
      lineEnd = text.find('\n');
      std::string_view line = text.substr(0, lineEnd);
      math::Vector2 pen{position.x - leftShare * lineWidth(*loaded, line, scale, style.tracking), baseline};

      while (!line.empty()) {
        const Glyph& glyph = loaded->glyphOf(decodeNext(line));

        if (glyph.rectangle.width > 0) {
          const math::Vector2 topLeft = (isOnScreen ? snapped(pen, scale) : pen) + glyph.offset * scale;
          const math::Vector2 size{static_cast<float>(glyph.rectangle.width) * scale, static_cast<float>(glyph.rectangle.height) * scale};

          canvas_.image(atlas, glyph.rectangle, topLeft + size * 0.5f, size, 0.0f, style.color);
        }

        pen.x += glyph.advance * scale + style.tracking;
      }

      baseline += loaded->lineHeight * scale;
      text.remove_prefix(lineEnd == std::string_view::npos ? text.size() : lineEnd + 1);
    } while (lineEnd != std::string_view::npos);

    canvas_.setSampling(canvasSampling);
  }

}
