# canvas2d

[Reference](../../README.md#reference) · [Plugins](README.md)

Free shapes for a 2D game: it turns them into triangles of the [triangle list](render2d.md#the-triangle-list) that `render2d` draws, mixed by `layer` with its sprites and tile chunks. It works on the CPU alone and has no system.

## Turn it on

`PLUGINS canvas2d` in `oly_add_game` of a `native` game ([CMake](../cmake.md)). It depends on `math` and `render2d`.

| | |
|---|---|
| CMake target | `oly::canvas2d` |
| C++ namespace and headers | `oly::canvas2d`, `oly/canvas2d/canvas.hpp` |
| environments | `native`, with the native host; not on `web` |
| install | none: the plugin has no `plugin.hpp`, so `setUpGame` installs nothing |

## `Canvas`

```cpp
explicit Canvas(render2d::TriangleList& triangles) noexcept;

void setLayer(int16_t layer) noexcept;
void setBlend(render2d::Blend blend) noexcept;
void setSampling(render2d::Sampling sampling) noexcept;
void setSpace(render2d::Space space) noexcept;

render2d::Sampling sampling() const noexcept;
render2d::Space space() const noexcept;
```

A short-lived writer over a `TriangleList`: an `Extract` system makes one on the list it takes. A new `Canvas` draws on layer 0, with `Blend::Alpha`, `Sampling::Nearest`, `Space::World` and no atlas. Shapes with the same state share a batch, also across two `Canvas` objects; indices a game appended to the list by itself are never absorbed.

```cpp
void extractShadows(oly::app::Query<const Position> positions, oly::app::ExtractInto<oly::render2d::TriangleList> triangles) {
  oly::canvas2d::Canvas canvas(*triangles);
  canvas.setLayer(1);

  positions.each([&](oly::ecs::Entity, const Position& position) {
    canvas.ellipse({position.x, position.y}, {12.0f, 5.0f}, {0, 0, 0, 90});
  });
}
```

## Filled shapes

| Call | Draws |
|---|---|
| `triangle(points, colors)` | 3 points; an overload takes one color |
| `quad(points, colors)` | 4 points in order around the shape; an overload takes one color |
| `polygon(points, colors)` | a convex polygon, as a fan from the first point; an overload takes one color |
| `ellipse(center, radii, color, segments)` | `segments` defaults to 32; an overload takes a center color and an edge color |

Points are `math::Vector2`. A polygon of fewer than 3 points, a number of colors that differs from the number of points and an ellipse of fewer than 3 segments stop with `OLY_ASSERT` ([Errors](../errors.md#canvas2d)).

## Lines, ribbons, sprites and images

```cpp
struct RibbonPoint {
  math::Vector2 position;
  float width;
  render2d::Color color;
};
```

| Call | Draws |
|---|---|
| `line(from, to, width, color)` | a quad along the segment, `width` across it; an overload takes one color per end; `from == to` draws nothing |
| `ribbon(points)` | a strip through the points, each with its width and color; fewer than 2 points draw nothing |
| `sprite(atlasHandle, atlas, index, center, size, angle, tint)` | rectangle `index` of the atlas, `size` world units, centered and turned as a [`Sprite`](render2d.md#sprites-and-tile-chunks); an `index` past the rectangles draws nothing |
| `image(atlasHandle, rectangle, center, size, angle, tint)` | the texels of an `AtlasRectangle`, placed and turned as `sprite`; a null `atlasHandle` draws a solid quad |

A ribbon is mitred by the average of the directions of the two neighbor segments and keeps `width / 2` on each side of the point: it does not lengthen the corner, so a sharp turn is thinner there and never makes a spike. A segment of zero length gives no direction, and a full turn back keeps the direction that arrives.

`sprite` takes the loaded `Atlas` because it computes the texture coordinates on the CPU. With `Sampling::Linear` they move half a texel inwards, so a neighbor rectangle does not bleed in. A game's own triangles with `Linear` need a padded atlas.

`image` needs no loaded `Atlas` and moves no texel inwards, so its rectangle needs a border of transparent texels for `Sampling::Linear`.
