# The `text2d` plugin: design

Date: 2026-12-23. Written on `feat/text2d`, from `feat/canvas2d` at `0507948`. Stage 3 of
`2026-12-22-game-mechanics-roadmap-design.md` (the roadmap). It builds on `canvas2d` (`2026-12-23-canvas2d-design.md`),
which is still being implemented, so the work starts when the shapes of that stage are done.

Marking: **[user decision]** was approved in the conversation; **[author decision]** was my choice while writing, which the
user may review; **[fact]** was read in the code; **[inference]** is deduced from it.

## 1. Intent

A game writes a HUD, titles and captions in its own TTF font, without copying the font code of another game.

## 2. Goals, non-goals, anti-goals

Goals:

- A TTF font as an asset, with a size and a set of characters.
- UTF-8 text with alignment, letter spacing, explicit line breaks and measurement.
- Text drawn through `canvas2d`: by `layer`, in the world or on the screen, with and without the pipelined mode.

Non-goals:

- Characters added while the game runs **[user decision]**: a font bakes a fixed set. Japanese, Chinese and free player
  input in any language are out.
- One atlas for every size (a signed distance field) **[user decision]**.
- Kerning, ligatures, right-to-left text and scripts that need shaping **[author decision]**: no experiment has them.
- Automatic line wrapping, rotated text and a pose for each letter **[author decision]**. Two experiments (ladeira and
  errata) move letters one by one; it reopens when a game needs it.
- `web`: `render2d` is `native` only. Text as an entity component, and UI.

Anti-goals: a shader or a GPU call in `text2d`; a second type for textures next to `render2d::Atlas`; a change of
`render2d::TriangleBatch`.

Constraints: the rules of the roadmap, §6, and of the repository (`CLAUDE.md`).

## 3. Approaches

**How a letter changes size.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | one atlas for each size, named in the path | sharp at that size, no new shader; blurred when enlarged, jagged when shrunk a lot; one texture and one draw call for each size | **chosen [user decision]** |
| B | one signed distance field for each font | one atlas for all sizes and for zoom, outlines later; new shader and pipeline in `render2d`, rounded corners, worse small letters | rejected |
| C | a tool bakes the atlas before the game runs | no font library in the game; contradicts the roadmap, where the TTF is the asset | rejected |

Reopen when a game has text that changes size a lot, such as a map with zoom. Going to B changes the path of the font, not
the calls that write.

**Which font library [author decision].**

| | Library | Trade-off | Verdict |
|---|---|---|---|
| 1 | `stb_truetype`, from its own repository, at a pinned commit | one header, what the experiments use; no hinting, and its author says it is not safe with untrusted files | **chosen** |
| 2 | FreeType | hinting, robust with bad files; a much larger dependency to build for each platform | rejected |

A font is a file the game ships, so the safety limit is acceptable; the reference page and `limits.md` state it. The copy
inside the Dear ImGui sources is not used.

## 4. The font asset

### The path

```cpp
Handle<text2d::Font> title = assets->load<text2d::Font>("fonts/jost.ttf#96");
Handle<text2d::Font> label = assets->load<text2d::Font>("fonts/jost.ttf#20,0020-00FF,0400-04FF");
```

- After `#`: the size in pixels of the em (the size a design tool shows), a whole number from 1 to 512, then optional
  inclusive ranges of code points in hexadecimal. A single code point is a range of one: `20AC`.
- With no range the set is `0020-00FF` (Latin-1). Written ranges replace it. They may overlap.
- A path with no label or a malformed one fails the load, with an error that names the label. So does a file that is not a
  font.
- Two spellings of one set are two assets.
- Only `.ttf` is registered.

The settings are in the path because a loader reads only its own file **[fact]**, and because the path is what a save
keeps **[fact]**: a restored font comes back with its size and its characters.

### Two assets from one file

`Font` holds the metrics, and names the `Atlas` it depends on, in the same file, with another label:
`fonts/jost.ttf#atlas:96`. The label after `atlas:` is the font's own. The atlas path is internal; the reference page does
not offer it.

- **[fact]** `AssetServer` finds a loader by extension and type, but `registerLoader` refuses a second type on one
  extension. The rule becomes: one loader for each pair of extension and type. The death test and `assets.md` change with
  it. A path still has one type.
- **[inference]** Both loaders compute the same packing from the same bytes, through one shared function with no state, so
  the rectangles of the font match the pixels of the atlas. The file is read twice.
- Hot reload reloads both. They may arrive at different apply points, so a wrong letter can show for a few frames. It is a
  development feature, so this is accepted **[author decision]**.
- **[fact]** `Atlas::revision` comes from a counter private to `atlas.cpp`. `render2d` makes it a public function, so
  another plugin can build a valid `Atlas`.
- **[fact]** `render2d::Plugin` skips its `.atlas` loader when `Assets<Atlas>` already exists. `text2d` depends on
  `render2d`, so it installs after it. A tool that registers loaders by hand calls `registerAtlasLoader` first, and the
  reference page says so.

### The atlas

- White pixels with the coverage in alpha, so the tint gives the color.
- Each glyph's rectangle includes a border of at least one transparent texel, so linear sampling neither cuts the letter
  nor reads a neighbor.
- At most 4096 × 4096 pixels (64 MB in RGBA8). A set that does not fit fails the load, with an error that names the size
  and the number of glyphs.
- Every font also bakes one hollow box. It stands for a code point outside the set, a code point the font has no glyph for,
  and each invalid UTF-8 byte. The text never stops the game.

### `Font`

A public struct with `pixels`, `ascent`, `descent`, `lineHeight` and the glyph table, in font pixels. `ascent` and
`descent` are positive distances from the baseline. A glyph has its rectangle, its offset from the pen and its advance. A
space has an advance and no rectangle.

## 5. Writing

```cpp
void extractHud(oly::app::Res<const Score> score, oly::app::Res<const Fonts> gameFonts, oly::app::Res<const oly::assets::AssetServer> server,
                oly::app::Res<const oly::assets::Assets<oly::text2d::Font>> fonts, oly::app::ExtractInto<oly::render2d::TriangleList> triangles) {
  oly::canvas2d::Canvas canvas(*triangles);
  canvas.setSpace(oly::render2d::Space::Screen);
  canvas.setLayer(100);

  oly::text2d::Writer writer(canvas, *server, *fonts);
  writer.write(gameFonts->label, std::format("PONTUAÇÃO {}", score->points), {24, 40}, {.size = 20.0f, .tracking = 2.0f});
}
```

`Fonts` and `Score` are the game's own resources.

```cpp
enum class Align : uint8_t { Left, Center, Right };

struct TextStyle {
  std::optional<float> size;
  Align align = Align::Left;
  float tracking = 0.0f;
  render2d::Color color{255, 255, 255, 255};
  render2d::Sampling sampling = render2d::Sampling::Linear;
};

math::Vector2 measure(const Font& font, std::string_view text, const TextStyle& style);
```

- `Writer` is short-lived, like `Canvas`. It gets the atlas of a font with `AssetServer::dependency`.
- The position is on the baseline of the first line. `align` places each line against `x`.
- `size` is the em in canvas units. With no `size` it is `Font::pixels`. A size that is not above 0 is a contract error.
- **[fact]** The logical area is scaled to the window, so text of size 20 in a 960 × 540 area covers 40 pixels at 1080p.
  The reference page tells the game to load the font at the pixels of the largest window it targets, and to pass `size`.
- `tracking` is added between two letters, in canvas units, not after the last one.
- `\n` starts a line, `lineHeight` lower. `measure` returns the width of the widest line, and the number of lines times
  the line height; an empty text is `{0, 0}`. It needs no canvas, so a game can lay out in any system.
- Layer, blend and space are the canvas's. The sampling is the style's, and `write` gives the canvas back as it was.
  `Nearest` is for pixel fonts.
- In `Screen` space the glyph origins snap to whole font pixels, so text is sharp when a font pixel is a window pixel. In
  `World` they do not, so text that follows a moving entity does not jump **[author decision]**. Slow text on the screen
  therefore moves one font pixel at a time.
- `measure` ignores the snapping, so a drawn line may differ from it by less than one font pixel **[author decision]**.
- A control character other than `\n` is a character outside the set: it draws the box **[author decision]**.
- A font that is null, stale or not loaded, or whose atlas dependency is a null handle, draws nothing. The null handle must
  be tested: a batch with a null atlas is a solid shape **[fact]**, so each letter would become a white block.
- A font whose atlas is still loading adds its batches, and `render2d` skips them **[fact]**.

`canvas2d` gains three things:

- `image(atlasHandle, rectangle, center, size, angle, tint)`, with an `AtlasRectangle` and no half-texel inset. It needs no
  loaded `Atlas`.
- `sprite` is built over the same code and keeps its own inset.
- Read access to its sampling and space.

## 6. The plugin

`text2d` is `native`, with the native host. It depends on `core ecs assets app` and on `canvas2d math render2d`. Its `.oly`
declares the asset type `Font`. The plugin registers the two loaders and adds no system. A public
`registerFontLoaders(server)` serves tools and tests, like `registerAtlasLoader`.

The license of `stb_truetype` goes into the package and the distributed game, by the mechanism that
`inspector_imgui` uses (`OLY_PLUGIN_LICENSE_<name>`).

## 7. Tests and measurement

With no window, over a `MemorySource` and one small font with a free license, kept in the tests with its license:

- The path: sizes, default set, ranges, each malformed form.
- The rectangles of `Font` lie inside the atlas, do not overlap, and hold ink where the glyph has a shape.
- UTF-8 of one to four bytes, truncated and invalid sequences, characters outside the set.
- `measure` and `write` agree; alignment, tracking, lines, snapping; the canvas state after `write`.
- Not loaded, null atlas dependency, save and restore of a font handle.
- `assets`: two types on one extension; the same pair twice still stops.
- `render2d`: one capture test that text is drawn in its color, on a layer over a sprite.

A benchmark records the load time of Latin-1 at 20, 40 and 96 pixels, and the time of `write` for 1 000 and 10 000 letters
in a frame, in `docs/reference/benchmarks/`. No target is set.

## 8. Delivery

- Docs: the `text2d` reference page, `canvas2d.md`, `render2d.md`, `assets.md`, `errors.md`, `limits.md`, the glossary, a
  how-to guide, `CHANGELOG.md` (skill `add-plugin`).
- The stage closes when `pulsar` writes its text through `text2d` and its calls to SDL's debug font are deleted (roadmap,
  rule 2). It needs the port of stage 2 first, and a TTF file. The port happens outside this repository, which never names
  it outside `docs/superpowers/`.

## 9. Risks

- `pulsar` writes ASCII only. The accents are proved by the tests, not by the port.
- `canvas2d` may still change before this stage starts. The plan is written against its final code.
- An atlas is RGBA8 where one byte would do: four times the memory. It keeps one texture type. Reopen when a game's fonts
  weigh on its memory.

## 10. Left to the builder

File layout, the packing algorithm, the layout of the glyph table and its lookup, the names of internal types, and the
split of the work into commits.
