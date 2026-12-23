# Draw free shapes

[Docs](../../README.md#how-to-guides)

Draw a shadow under each character, a glow that adds light and a health bar fixed on the screen, mixed with the sprites and tile chunks of [`render2d`](../../reference/plugins/render2d.md). It assumes a `native` game with `DIMENSION 2d`.

## Turn it on

```cmake
PLUGINS canvas2d
```

The plugin brings `render2d` and `math` ([canvas2d](../../reference/plugins/canvas2d.md)).

## Schema

Add to `<game>.oly`:

```
component Character {}
component Torch { radius: f32 }
component Health { current: f32  maximum: f32 }
```

## Code

Each `Extract` system takes the triangle list and draws on it with a `Canvas`.

```cpp
void extractShadows(oly::app::Query<const oly::essentials2d::WorldTransform, oly::ecs::With<game::Character>> characters, oly::app::ExtractInto<oly::render2d::TriangleList> triangles) {
  oly::canvas2d::Canvas canvas(*triangles);
  canvas.setLayer(1);

  characters.each([&](const oly::essentials2d::WorldTransform& transform) { canvas.ellipse({transform.x, transform.y + 8.0f}, {12.0f, 5.0f}, {0, 0, 0, 90}); });
}

void extractGlows(oly::app::Query<const oly::essentials2d::WorldTransform, const game::Torch> torches, oly::app::ExtractInto<oly::render2d::TriangleList> triangles) {
  oly::canvas2d::Canvas canvas(*triangles);
  canvas.setLayer(3);
  canvas.setBlend(oly::render2d::Blend::Additive);

  torches.each([&](const oly::essentials2d::WorldTransform& transform, const game::Torch& torch) { canvas.ellipse({transform.x, transform.y}, {torch.radius, torch.radius}, {255, 160, 60, 160}, {255, 160, 60, 0}); });
}

void extractHealthBar(oly::app::Query<const game::Health> players, oly::app::ExtractInto<oly::render2d::TriangleList> triangles) {
  oly::canvas2d::Canvas canvas(*triangles);
  canvas.setLayer(10);
  canvas.setSpace(oly::render2d::Space::Screen);

  players.each([&](const game::Health& health) {
    const float right = 8.0f + 64.0f * health.current / health.maximum;

    canvas.quad({{8.0f, 8.0f}, {right, 8.0f}, {right, 14.0f}, {8.0f, 14.0f}}, {220, 40, 40, 255});
  });
}
```

It needs `oly/canvas2d/canvas.hpp`.

- Inside one layer the batches are drawn over the sprites, so the shadow goes on a layer below the one of the characters. Here the tiles are on layer 0, the shadows on 1 and the characters on 2.
- `Screen` ignores the [`View`](../../reference/plugins/render2d.md#view): the bar stays at the top left while the camera moves.

## Register

Two systems that write the list need an order between them. That order is also the drawing order inside a layer.

```cpp
engine.addSystem<&extractShadows>(oly::app::Extract{}, "extractShadows");
engine.addSystem<&extractGlows>(oly::app::Extract{}, "extractGlows").after("extractShadows");
engine.addSystem<&extractHealthBar>(oly::app::Extract{}, "extractHealthBar").after("extractGlows");
```

## See also

- [The triangle list](../../reference/plugins/render2d.md#the-triangle-list): the data the canvas writes.
- [The draw order](../../reference/plugins/render2d.md#the-draw-order).
