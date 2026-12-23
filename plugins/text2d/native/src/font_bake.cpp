#include "font_bake.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <optional>
#include <unordered_map>
#include <utility>

#include "font_label.hpp"

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

namespace oly::text2d {

  namespace {

    constexpr uint32_t MaximumAtlasSide = 4096;
    constexpr uint32_t TrueTypeVersion = 0x00010000;
    constexpr uint32_t AppleTrueTypeVersion = 0x74727565; // "true"
    constexpr size_t DirectoryHeaderBytes = 12;
    constexpr size_t DirectoryEntryBytes = 16;

    struct Size {
      uint32_t width;
      uint32_t height;
    };

    // The border of transparent texels around each glyph, so linear sampling neither cuts it nor reads a neighbor.
    constexpr uint32_t Border = 1;

    // The hollow box that stands for a code point the font does not have, without its border.
    struct Box {
      uint32_t width;
      uint32_t height;
      uint32_t stroke;
    };

    uint32_t readBigEndian(std::span<const std::byte> bytes, size_t offset, size_t length) {
      uint32_t value = 0;

      for (size_t byte = 0; byte < length; ++byte) {
        value = value << 8 | static_cast<uint32_t>(bytes[offset + byte]);
      }

      return value;
    }

    // stb_truetype reads past the end of a cut file, so every table of the directory has to lie inside the bytes. This
    // does not make an untrusted font safe.
    bool holdsItsTables(std::span<const std::byte> bytes) {
      if (bytes.size() < DirectoryHeaderBytes) {
        return false;
      }

      const uint32_t version = readBigEndian(bytes, 0, 4);
      const size_t tableCount = readBigEndian(bytes, 4, 2);

      if ((version != TrueTypeVersion && version != AppleTrueTypeVersion) || (bytes.size() - DirectoryHeaderBytes) / DirectoryEntryBytes < tableCount) {
        return false;
      }

      for (size_t table = 0; table < tableCount; ++table) {
        const size_t entry = DirectoryHeaderBytes + table * DirectoryEntryBytes;
        const uint64_t offset = readBigEndian(bytes, entry + 8, 4);
        const uint64_t length = readBigEndian(bytes, entry + 12, 4);

        if (offset + length > bytes.size()) {
          return false;
        }
      }

      return true;
    }

    std::optional<stbtt_fontinfo> openFont(std::span<const std::byte> bytes) {
      const auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
      stbtt_fontinfo info;

      if (!holdsItsTables(bytes) || stbtt_InitFont(&info, data, 0) == 0) {
        return std::nullopt;
      }

      return info;
    }

    bool isControl(char32_t codePoint) {
      return codePoint <= 0x1F || (codePoint >= 0x7F && codePoint <= 0x9F);
    }

    Box boxOf(uint32_t pixels) {
      const float size = static_cast<float>(pixels);
      const auto side = [](float length) { return static_cast<uint32_t>(std::max(3L, std::lround(length))); };

      return {side(0.5f * size), side(0.7f * size), static_cast<uint32_t>(std::max(1L, std::lround(size / 16.0f)))};
    }

    Glyph boxGlyph(const Box& box) {
      const float stroke = static_cast<float>(box.stroke);
      const math::Vector2 offset{stroke - static_cast<float>(Border), -static_cast<float>(box.height + Border)};
      const render2d::AtlasRectangle rectangle{0, 0, static_cast<uint16_t>(box.width + 2 * Border), static_cast<uint16_t>(box.height + 2 * Border)};

      return {rectangle, offset, static_cast<float>(box.width) + 2.0f * stroke};
    }

    // The rectangle has its size and no position yet.
    Glyph glyphAt(const stbtt_fontinfo& info, int glyphIndex, float scale) {
      int advance = 0;
      stbtt_GetGlyphHMetrics(&info, glyphIndex, &advance, nullptr);

      Glyph glyph{{}, {0.0f, 0.0f}, static_cast<float>(advance) * scale};

      int left = 0;
      int top = 0;
      int right = 0;
      int bottom = 0;
      stbtt_GetGlyphBitmapBox(&info, glyphIndex, scale, scale, &left, &top, &right, &bottom);

      if (stbtt_IsGlyphEmpty(&info, glyphIndex) != 0 || right <= left || bottom <= top) {
        return glyph;
      }

      glyph.rectangle.width = static_cast<uint16_t>(right - left + 2 * static_cast<int>(Border));
      glyph.rectangle.height = static_cast<uint16_t>(bottom - top + 2 * static_cast<int>(Border));
      glyph.offset = {static_cast<float>(left - static_cast<int>(Border)), static_cast<float>(top - static_cast<int>(Border))};

      return glyph;
    }

    // Puts the rectangles in rows from left to right and returns the height used, or nothing when one is wider than the atlas.
    std::optional<uint32_t> placeInRows(std::span<render2d::AtlasRectangle* const> rectangles, uint32_t atlasWidth) {
      uint32_t x = 0;
      uint32_t y = 0;
      uint32_t rowHeight = 0;

      for (render2d::AtlasRectangle* rectangle : rectangles) {
        if (rectangle->width > atlasWidth) {
          return std::nullopt;
        }

        if (x + rectangle->width > atlasWidth) {
          y += rowHeight;
          x = 0;
          rowHeight = 0;
        }

        if (y + rectangle->height > MaximumAtlasSide) {
          return std::nullopt;
        }

        rectangle->x = static_cast<uint16_t>(x);
        rectangle->y = static_cast<uint16_t>(y);

        x += rectangle->width;
        rowHeight = std::max<uint32_t>(rowHeight, rectangle->height);
      }

      return y + rowHeight;
    }

    // Places every rectangle of the font in the smallest atlas with power-of-two sides. Code points of one glyph share its
    // rectangle.
    std::optional<Size> pack(Font& font, std::span<const int> glyphIndices) {
      std::vector<render2d::AtlasRectangle*> rectangles{&font.missing.rectangle};
      std::unordered_map<int, size_t> firstOfGlyph;
      // Pairs of a code point and the earlier one with its glyph.
      std::vector<std::pair<size_t, size_t>> repeats;

      for (size_t index = 0; index < font.glyphs.size(); ++index) {
        const auto [first, isNew] = firstOfGlyph.try_emplace(glyphIndices[index], index);

        if (!isNew) {
          repeats.emplace_back(index, first->second);
        } else if (font.glyphs[index].rectangle.width > 0) {
          rectangles.push_back(&font.glyphs[index].rectangle);
        }
      }

      // Tall ones first, so a row wastes little height.
      std::ranges::stable_sort(rectangles, std::greater<>{}, [](const render2d::AtlasRectangle* rectangle) { return rectangle->height; });

      std::optional<Size> smallest;
      const auto area = [](const Size& size) { return static_cast<uint64_t>(size.width) * size.height; };

      for (uint32_t width = 1; width <= MaximumAtlasSide; width *= 2) {
        const std::optional<uint32_t> usedHeight = placeInRows(rectangles, width);

        if (!usedHeight) {
          continue;
        }

        const Size size{width, std::bit_ceil(*usedHeight)};
        const bool isSmaller = !smallest || area(size) < area(*smallest) || (area(size) == area(*smallest) && std::max(size.width, size.height) < std::max(smallest->width, smallest->height));

        if (isSmaller) {
          smallest = size;
        }
      }

      // The positions left in the rectangles are those of the last try.
      if (smallest) {
        placeInRows(rectangles, smallest->width);
      }

      for (const auto& [repeat, first] : repeats) {
        font.glyphs[repeat].rectangle = font.glyphs[first].rectangle;
      }

      return smallest;
    }

    uint8_t& alphaAt(render2d::Atlas& atlas, uint32_t x, uint32_t y) {
      return atlas.pixels[(static_cast<size_t>(y) * atlas.width + x) * 4 + 3];
    }

    void drawBox(render2d::Atlas& atlas, const render2d::AtlasRectangle& rectangle, const Box& box) {
      for (uint32_t y = 0; y < box.height; ++y) {
        for (uint32_t x = 0; x < box.width; ++x) {
          const bool isStroke = x < box.stroke || y < box.stroke || x + box.stroke >= box.width || y + box.stroke >= box.height;

          if (isStroke) {
            alphaAt(atlas, rectangle.x + Border + x, rectangle.y + Border + y) = 255;
          }
        }
      }
    }

  }

  std::expected<FontPlan, std::string> planFont(std::span<const std::byte> bytes, std::string_view label) {
    const std::expected<FontLabel, std::string> parsed = parseFontLabel(label);

    if (!parsed) {
      return std::unexpected(parsed.error());
    }

    const std::optional<stbtt_fontinfo> info = openFont(bytes);

    if (!info) {
      return std::unexpected("the file is not a TrueType font");
    }

    const float scale = stbtt_ScaleForMappingEmToPixels(&*info, static_cast<float>(parsed->pixels));
    int ascent = 0;
    int descent = 0;
    int lineGap = 0;
    stbtt_GetFontVMetrics(&*info, &ascent, &descent, &lineGap);

    FontPlan plan;
    plan.font.pixels = static_cast<float>(parsed->pixels);
    plan.font.ascent = static_cast<float>(ascent) * scale;
    plan.font.descent = static_cast<float>(-descent) * scale;
    plan.font.lineHeight = static_cast<float>(ascent - descent + lineGap) * scale;
    plan.font.missing = boxGlyph(boxOf(parsed->pixels));

    for (const CodeRange& range : parsed->ranges) {
      for (char32_t codePoint = range.first; codePoint <= range.last; ++codePoint) {
        const int glyphIndex = isControl(codePoint) ? 0 : stbtt_FindGlyphIndex(&*info, static_cast<int>(codePoint));

        if (glyphIndex == 0) {
          continue;
        }

        plan.font.codePoints.push_back(codePoint);
        plan.font.glyphs.push_back(glyphAt(*info, glyphIndex, scale));
        plan.glyphIndices.push_back(glyphIndex);
      }
    }

    const std::optional<Size> size = pack(plan.font, plan.glyphIndices);

    if (!size) {
      return std::unexpected("the label \"" + std::string(label) + "\": " + std::to_string(plan.font.codePoints.size()) + " glyphs at " + std::to_string(parsed->pixels) + " pixels do not fit in an atlas of 4096 x 4096");
    }

    plan.atlasWidth = size->width;
    plan.atlasHeight = size->height;

    return plan;
  }

  void bakePixels(std::span<const std::byte> bytes, const FontPlan& plan, render2d::Atlas& atlas) {
    const std::optional<stbtt_fontinfo> info = openFont(bytes);
    const float scale = stbtt_ScaleForMappingEmToPixels(&*info, plan.font.pixels);

    atlas.width = plan.atlasWidth;
    atlas.height = plan.atlasHeight;
    // White also where it is transparent: linear sampling would darken the edges of the letters otherwise.
    atlas.pixels.assign(static_cast<size_t>(atlas.width) * atlas.height * 4, 255);

    for (size_t byte = 3; byte < atlas.pixels.size(); byte += 4) {
      atlas.pixels[byte] = 0;
    }

    std::vector<uint8_t> coverage;

    for (size_t index = 0; index < plan.glyphIndices.size(); ++index) {
      const render2d::AtlasRectangle& rectangle = plan.font.glyphs[index].rectangle;

      if (rectangle.width == 0) {
        continue;
      }

      const uint32_t width = rectangle.width - 2 * Border;
      const uint32_t height = rectangle.height - 2 * Border;

      coverage.assign(static_cast<size_t>(width) * height, 0);
      stbtt_MakeGlyphBitmap(&*info, coverage.data(), static_cast<int>(width), static_cast<int>(height), static_cast<int>(width), scale, scale, plan.glyphIndices[index]);

      for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
          alphaAt(atlas, rectangle.x + Border + x, rectangle.y + Border + y) = coverage[static_cast<size_t>(y) * width + x];
        }
      }
    }

    drawBox(atlas, plan.font.missing.rectangle, boxOf(static_cast<uint32_t>(plan.font.pixels)));
  }

}
