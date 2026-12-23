# The `canvas2d` plugin: design

Date: 2026-12-23. Written on `feat/math-plugin` at `7e47100`. Stage 2 of
`2026-12-22-game-mechanics-roadmap-design.md` (the roadmap). It needs the plugin `math` of stage 1, so the work starts
from that branch.

Marking: **[user decision]** was approved in the conversation; **[author decision]** was my choice while writing, which the
user may review; **[fact]** was read in the code.

## 1. Intent

A game draws free shapes with `render2d`, mixed with its sprites and tile map, instead of writing its own triangle batch.

## 2. Goals, non-goals, anti-goals

Goals:

- Quad, triangle, convex polygon, ellipse, line, ribbon and atlas sprite, with a color per vertex.
- Alpha and additive blending, nearest and linear sampling, world or screen coordinates.
- A canvas drawing sits between sprites and tile chunks by `layer` **[user decision]**.
- The same code works with and without the pipelined mode, and in a headless run.

Non-goals:

- Bloom, vignette, light masks, mipmaps, antialiasing, custom shaders.
- `web`: `render2d` is `native` only.
- Text: stage 3.
- A `depth` key that sorts a shape among the sprites of one layer.
- Concave polygons **[author decision]**.

Anti-goals: GPU code in `canvas2d`; a second drawing layer over `sdl_renderer`; an SDL type in the new public API of
`render2d`.

Constraints: the rules of the roadmap, §6, and of the repository (`CLAUDE.md`).

## 3. Approaches

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| 1 | `render2d` draws public triangle batches; `canvas2d` only makes triangles on the CPU | exposes data, not the GPU; tests need no window; each new pipeline effect changes `render2d` | **chosen [user decision]** |
| 2 | `canvas2d` owns shaders and buffers, and `render2d` calls it back at each layer | `render2d` stays small; publishes the render pass and pipeline state as a contract, and needs a second path to the atlas textures | rejected |

Reopen when a second plugin needs its own shader or vertex format between two layers.

How canvas drawings mix with sprites: by `layer` (chosen), or only below or above all of `render2d`, which would force a
game to draw its characters through the canvas to put a shadow under them.

## 4. `render2d`: the triangle list

A new public header, `oly/render2d/triangles.hpp`. Names are final; layout details are the builder's.

```cpp
struct Color {
  uint8_t red;
  uint8_t green;
  uint8_t blue;
  uint8_t alpha;
};

enum class Blend : uint8_t { Alpha, Additive };
enum class Sampling : uint8_t { Nearest, Linear };
enum class Space : uint8_t { World, Screen };

struct Vertex {
  float x;
  float y;
  float u;
  float v;
  Color color;
};

struct TriangleBatch {
  assets::Handle<Atlas> atlas;
  uint32_t firstIndex;
  uint32_t indexCount;
  int16_t layer;
  Blend blend;
  Sampling sampling;
  Space space;
};

struct TriangleList {
  std::vector<Vertex> vertices;
  std::vector<uint32_t> indices;
  std::vector<TriangleBatch> batches;
};
```

- `u` and `v` are pixels of the atlas. A batch with a default (null) atlas is solid: its color is the vertex color.
- `World` goes through `View`, as sprites do. `Screen` is logical units, origin at the top left. Both are clipped by the
  letterbox.
- A batch whose atlas is not loaded is not drawn. A batch with an index past `indices`, or an index past `vertices`, is a
  contract error (`OLY_ASSERT`) **[author decision]**.
- Order: `layer`; inside one layer the chunks, then the sprites, then the batches in the order of the list
  **[author decision]**.
- Additive: the source color times its alpha is added to the target **[author decision]**.

### The snapshot and its writers

- `TriangleList` is a snapshot that `render2d` adds. A game's `Extract` system takes
  `app::ExtractInto<render2d::TriangleList>`.
- `render2d` empties the back instance each frame in a phase of the extraction that runs before `app::Extract`, so a game
  never clears it. The vectors keep their capacity.
- `render2d` collects the atlases that batches name in a phase after `app::Extract`, so they reach the GPU. **[fact]**
  Today only `Sprite` and `TileChunk` name atlases (`extraction.cpp`). An atlas that leaves the list stays resident while
  it is loaded, as today.
- Two game systems that write the list need an order between them, the existing rule for `ExtractInto<T>`. That order is
  the drawing order inside a layer.
- The snapshot and both phases are installed also with no window. **[fact]** Today `Plugin::install` returns before
  anything is added, so a game's canvas system would stop the first frame of a headless run. `installWithoutDevice` adds
  them too. With no window, `Plugin::install` adds only the triangle pieces, and a later `installWithoutDevice` on the
  same engine does not add them twice.

### Drawing

- One draw call per batch. The merge of chunks and sprites by layer gets the batches as a third source.
- One pipeline per blend, one sampler per sampling, one new vertex shader; solid batches sample a 1 × 1 white texture
  **[author decision]**.
- `Statistics` gains `triangleVertices` and `triangleBatches`, counted also with no device.

## 5. `canvas2d`: making triangles

A plugin with no system, no `.oly` component and nothing to install beyond being turned on, like `math`. It depends on
`math` and `render2d`.

`Canvas` is a short-lived writer over a `TriangleList`. It holds the current layer, blend, sampling and space, and appends
to the last batch while they and the atlas do not change.

```cpp
void extractShadows(oly::app::Query<const Position> positions, oly::app::ExtractInto<oly::render2d::TriangleList> triangles) {
  oly::canvas2d::Canvas canvas(*triangles);
  canvas.setLayer(1);

  positions.each([&](oly::ecs::Entity, const Position& position) {
    canvas.ellipse({position.x, position.y}, {12.0f, 5.0f}, {0, 0, 0, 90});
  });
}
```

A new `Canvas` starts at layer 0, `Alpha`, `Nearest`, `World`. Points are `math::Vector2`.

| Call | Draws |
|---|---|
| `triangle(points, colors)` | 3 points; an overload takes one color |
| `quad(points, colors)` | 4 points in order around the shape; an overload takes one color |
| `polygon(points, colors)` | convex, a fan from the first point; fewer than 3 points, or a different number of colors, is a contract error; an overload takes one color |
| `ellipse(center, radii, color, segments)` | `segments` defaults to 32, at least 3; an overload takes a center color and an edge color |
| `line(from, to, width, color)` | a quad along the segment; an overload takes one color per end; `from == to` draws nothing |
| `ribbon(points)` | a strip through points of `{position, width, color}`, mitred by the average of the two neighbor directions; fewer than 2 points draws nothing |
| `sprite(atlasHandle, atlas, index, center, size, angle, tint)` | rectangle `index` of the atlas, centered; `index` past the rectangles draws nothing, as for `Sprite` |

`sprite` takes the loaded `Atlas` because the texture coordinates are computed on the CPU. With `Linear`, the coordinates
move half a texel inwards, so a neighbor rectangle does not bleed in. A game's own triangles with `Linear` need a padded
atlas; the reference page says so.

## 6. Tests and measurement

- `canvas2d`: every shape checked against vertices and indices, with no device; batch splitting and joining.
- `render2d`: capture tests for the order by layer and kind, additive and alpha, world and screen, linear against nearest,
  an atlas named only by a batch; a headless run; the same picture inputs with the pipelined mode on.
- A benchmark fills, uploads and draws 10³ to 10⁶ vertices a frame and records extraction time and
  `renderNanoseconds` in `docs/reference/benchmarks/`. No target is set. The cost of rebuilding all vertices each frame
  is unknown until then. Docker draws on a CPU Vulkan driver, so GPU times stay "not measured yet" until someone runs
  the benchmark on real hardware.

## 7. Delivery

- Docs: the `canvas2d` reference page, `render2d.md`, `limits.md`, a how-to guide, `CHANGELOG.md` (skill `add-plugin`).
- The stage closes when `pulsar` draws through `canvas2d` and its own batch is deleted (roadmap, rule 2). The port
  happens outside this repository, after the plugin is done. The repository never names it outside `docs/superpowers/`.

## 8. Risks and what stage 3 finds

- A batch names a `Handle<Atlas>`, and only a loader fills `Assets<Atlas>`, one asset type per file extension
  **[fact]**. Stage 3 decides how `text2d` gives its glyphs to a batch. It may have to change this field.
- `pulsar` uses no sprite or tile chunk, so its port does not prove the mixing by layer. The capture tests do.

## 9. Left to the builder

File layout, the names of the two phases and systems, the vertex layout sent to the GPU, buffer growth, and the split of
the work into commits.
