#include "oly/text2d/font.hpp"

#include <algorithm>
#include <expected>
#include <string>
#include <string_view>
#include <utility>

#include "font_bake.hpp"
#include "oly/assets/loader.hpp"

namespace oly::text2d {

  namespace {

    // The label of the atlas path a font depends on; what follows it is the font's own label.
    constexpr std::string_view AtlasPrefix = "atlas:";

    std::expected<void, std::string> loadFont(assets::LoadContext& context, Font& font) {
      const auto bytes = context.readAll();

      if (!bytes) {
        return std::unexpected(bytes.error());
      }

      std::expected<FontPlan, std::string> plan = planFont(*bytes, context.label());

      if (!plan) {
        return std::unexpected(plan.error());
      }

      const std::string_view file = context.path().substr(0, context.path().find('#'));

      context.dependOn<render2d::Atlas>(std::string(file) + "#" + std::string(AtlasPrefix) + std::string(context.label()));
      font = std::move(plan->font);

      return {};
    }

    std::expected<void, std::string> loadFontAtlas(assets::LoadContext& context, render2d::Atlas& atlas) {
      const auto bytes = context.readAll();

      if (!bytes) {
        return std::unexpected(bytes.error());
      }

      std::string_view label = context.label();

      if (!label.starts_with(AtlasPrefix)) {
        return std::unexpected("the label \"" + std::string(label) + "\" is not the atlas of a font: load the Font instead");
      }

      label.remove_prefix(AtlasPrefix.size());

      const std::expected<FontPlan, std::string> plan = planFont(*bytes, label);

      if (!plan) {
        return std::unexpected(plan.error());
      }

      bakePixels(*bytes, *plan, atlas);
      atlas.revision = render2d::nextAtlasRevision();

      return {};
    }

  }

  const Glyph& Font::glyphOf(char32_t codePoint) const noexcept {
    const auto found = std::ranges::lower_bound(codePoints, codePoint);

    if (found == codePoints.end() || *found != codePoint) {
      return missing;
    }

    return glyphs[static_cast<size_t>(found - codePoints.begin())];
  }

  void registerFontLoaders(assets::AssetServer& server) {
    server.registerLoader<Font>(".ttf", &loadFont);
    server.registerLoader<render2d::Atlas>(".ttf", &loadFontAtlas);
  }

}
