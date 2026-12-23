# text2d

[Reference](../../README.md#reference) · [Plugins](README.md)

Text in a game's own TTF font: a font is an asset, and `Writer` draws UTF-8 text on a [`canvas2d`](canvas2d.md) canvas. It works on the CPU alone and has no system. How to use it: [Write text](../../how-to/gameplay/write-text.md).

## Turn it on

`PLUGINS text2d` in `oly_add_game` of a `native` game ([CMake](../cmake.md)). It depends on `essentials2d`, `math`, `render2d` and `canvas2d`.

| | |
|---|---|
| CMake target | `oly::text2d` |
| C++ namespace and headers | `oly::text2d`, `oly/text2d/{font,text,writer,plugin}.hpp` |
| environments | `native`, with the native host; not on `web` |
| install | registers the loaders of `.ttf` |

The library that reads the fonts, `stb_truetype`, is not safe with a file made to attack it: **do not load a font from a source you do not trust**. Its license goes into the package of the game.

## The font asset

```cpp
oly::assets::Handle<oly::text2d::Font> title = assets.load<oly::text2d::Font>("fonts/jost.ttf#96");
oly::assets::Handle<oly::text2d::Font> label = assets.load<oly::text2d::Font>("fonts/jost.ttf#20,0020-00FF,0400-04FF");
```

After `#`:

- the size of the em in pixels, a whole number from 1 to 512 (the size a design tool shows);
- then, optionally, inclusive ranges of code points in hexadecimal; one code point is a range of one (`20AC`). With no range the set is `0020-00FF` (Latin-1). Written ranges replace it, and may overlap.

The set is fixed at load: no character is added while the game runs. Two spellings of one set are two assets.

A font is one size in one atlas. Its atlas is an asset too, its dependency 0, of the type `render2d::Atlas`. The atlas holds at most 4096 × 4096 pixels.

Load the font at the pixels of the largest window the game targets, and pass `size` in canvas units when you write. A canvas of 960 × 540 logical units on a 1920 × 1080 window draws 2 pixels for each unit, so text of size 20 wants `#40` and `.size = 20.0f`.

A load fails, and the message is the load's error ([`AssetServer::error`](../cpp/assets.md)), when:

| Message | Cause |
|---|---|
| `the label "<label>" is not a font size from 1 to 512 with optional ranges, such as "20" or "20,0020-00FF"` | no label, or a malformed one |
| `the file is not a TrueType font` | another format, an empty or a cut file |
| `the label "<label>" is not the atlas of a font: load the Font instead` | a `render2d::Atlas` loaded from a `.ttf` path by hand |
| `the label "<label>": <count> glyphs at <pixels> pixels do not fit in an atlas of 4096 x 4096` | too large a size or too many code points |

With [hot reload](../cpp/assets.md#hot-reload), a changed file reloads the font and its atlas, which may arrive at different moments: wrong letters can show for a few frames. A reload that fails keeps the old font. A reload that reads a half-saved file may update the font and not its atlas, or the other way round: the letters stay wrong until the file changes again.

```cpp
struct Glyph {
  render2d::AtlasRectangle rectangle;
  math::Vector2 offset;
  float advance;
};

struct Font {
  float pixels;
  float ascent;
  float descent;
  float lineHeight;
  std::vector<char32_t> codePoints; // ascending, parallel to glyphs
  std::vector<Glyph> glyphs;
  Glyph missing;

  const Glyph& glyphOf(char32_t codePoint) const noexcept;
};
```

Every number is in font pixels. `ascent` and `descent` are distances from the baseline. `offset` goes from the pen, on the baseline, to the top left of the glyph's rectangle in the atlas; a rectangle of width 0, such as a space's, draws nothing.

`missing` is a hollow box. It stands for a code point outside the set, a code point the font has no glyph for, a control character (`\r` and `\t` included) and each byte that is not valid UTF-8. `glyphOf` returns it for all of them.

## Writing

```cpp
enum class Align : uint8_t { Left, Center, Right };

struct TextStyle {
  std::optional<float> size = std::nullopt;
  Align align = Align::Left;
  float tracking = 0.0f;
  render2d::Color color{255, 255, 255, 255};
  render2d::Sampling sampling = render2d::Sampling::Linear;
};

math::Vector2 measure(const Font& font, std::string_view text, const TextStyle& style);

class Writer {
 public:
  Writer(canvas2d::Canvas& canvas, const assets::AssetServer& server, const assets::Assets<Font>& fonts) noexcept;
  void write(assets::Handle<Font> font, std::string_view text, math::Vector2 position, const TextStyle& style = {});
};
```

A `Writer` is short-lived, like a `Canvas`: it holds its arguments by reference, so make one inside the system that takes them.

| `TextStyle` | |
|---|---|
| `size` | the em in canvas units; `Font::pixels` when empty. A size that is not finite and above 0 stops with `OLY_ASSERT` ([Errors](../errors.md#text2d)) |
| `align` | where each line stands against the `x` of the position |
| `tracking` | canvas units added between two letters, not after the last one |
| `color` | the color of the text |
| `sampling` | `Linear`; `Nearest` for a pixel font |

- `position` is on the baseline of the first line. `\n` starts a line, one line height lower. A Windows line ending, `\r\n`, draws the box before the break: remove the `\r` from text read from a file. Text is not wrapped.
- Layer, blend and space are the canvas's. The sampling is the style's, and `write` gives the canvas back as it was.
- In `Space::Screen` each letter starts on a whole font pixel, so text is sharp when a font pixel is a window pixel; slow text on the screen therefore moves one font pixel at a time. In `Space::World` it does not, so text that follows a moving entity does not jump.
- A font that is null, stale or not loaded, or whose atlas could not load, draws nothing.
- `measure` returns the width of the widest line and the number of lines times the line height; an empty text is `{0, 0}`. It needs no canvas. It ignores the snapping of `Screen`, so a drawn line may differ from it by less than one font pixel.

There is no kerning, no ligature, no right-to-left text and no script that needs shaping.

## `registerFontLoaders`

```cpp
void registerFontLoaders(assets::AssetServer& server);
```

The plugin calls it. A tool or a test with its own `AssetServer` calls it too; when it also loads `.atlas` files it calls [`render2d::registerAtlasLoader`](render2d.md#the-atlas) **before**.
