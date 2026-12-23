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
