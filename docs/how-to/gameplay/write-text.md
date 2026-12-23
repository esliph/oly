# Write text

[Docs](../../README.md#how-to-guides)

Write a score on the screen, a centered title and a name that follows an entity, in your own TTF font. It assumes a `native` game made from the template ([The game template](../../reference/game-template.md)) that draws with `render2d` ([render2d](../../reference/plugins/render2d.md)), and a font file in the game's `assets/fonts/`.

## Build and schema

Add `text2d` to `PLUGINS` of `oly_add_game`. Add to `<game>.oly`:

```
resource Score { points: u32 }
component Nameplate { height: f32 }
```

## Load the fonts

In `desktop/main.cpp`, where you own the `Engine`, after the plugins are installed:

```cpp
struct Fonts {
  oly::assets::Handle<oly::text2d::Font> label;
  oly::assets::Handle<oly::text2d::Font> title;
};

engine.insertFrameResource(Fonts{
  .label = engine.assets().load<oly::text2d::Font>("fonts/jost.ttf#40"),
  .title = engine.assets().load<oly::text2d::Font>("fonts/jost.ttf#96"),
});
```

The label covers the canvas size times the window scale: here 20 canvas units on a window twice the logical size. Nothing is drawn until a font has loaded.

## The score and the title, on the screen

A `canvas2d` canvas in `Space::Screen` measures in logical units from the top left.

```cpp
void extractHud(oly::app::Res<const game::Score> score, oly::app::FrameRes<const Fonts> gameFonts, oly::app::Res<const oly::assets::AssetServer> server,
                oly::app::Res<const oly::assets::Assets<oly::text2d::Font>> fonts, oly::app::ExtractInto<oly::render2d::TriangleList> triangles) {
  oly::canvas2d::Canvas canvas(*triangles);
  canvas.setSpace(oly::render2d::Space::Screen);
  canvas.setLayer(100);

  oly::text2d::Writer writer(canvas, *server, *fonts);
  writer.write(gameFonts->label, std::format("PONTUAÇÃO {}", score->points), {24, 40}, {.size = 20.0f, .tracking = 2.0f});
  writer.write(gameFonts->title, "COLHEITA", {480, 120}, {.size = 48.0f, .align = oly::text2d::Align::Center});
}
```

The source file is saved as UTF-8, so the accents reach the font as they are.

## A name that follows an entity

In `Space::World`, the default, the text goes through the view as sprites do.

```cpp
void extractNameplates(oly::app::Query<const oly::essentials2d::WorldTransform, const game::Nameplate> entities, oly::app::FrameRes<const Fonts> gameFonts,
                       oly::app::Res<const oly::assets::AssetServer> server, oly::app::Res<const oly::assets::Assets<oly::text2d::Font>> fonts,
                       oly::app::ExtractInto<oly::render2d::TriangleList> triangles) {
  oly::canvas2d::Canvas canvas(*triangles);
  canvas.setLayer(50);

  oly::text2d::Writer writer(canvas, *server, *fonts);

  entities.each([&](oly::ecs::Entity, const oly::essentials2d::WorldTransform& transform, const game::Nameplate& nameplate) {
    writer.write(gameFonts->label, "Aldeã", {transform.x, transform.y - nameplate.height}, {.size = 14.0f, .align = oly::text2d::Align::Center});
  });
}
```

## Register the systems

```cpp
engine.addSystem<&extractNameplates>(oly::app::Extract{}, "extractNameplates");
engine.addSystem<&extractHud>(oly::app::Extract{}, "extractHud").after<&extractNameplates>();
```

Both systems write the triangle list, so they need an order. Between batches of one layer, the list's order is the draw order.

## See also

- [text2d](../../reference/plugins/text2d.md): the font label, the style and the limits.
- [canvas2d](../../reference/plugins/canvas2d.md): layers, blend and space.
- [Load assets](../load-assets.md).
