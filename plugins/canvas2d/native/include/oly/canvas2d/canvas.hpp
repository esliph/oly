#pragma once

#include <cstdint>
#include <span>

#include "oly/math/vector.hpp"
#include "oly/render2d/triangles.hpp"

namespace oly::canvas2d {

  struct RibbonPoint {
    math::Vector2 position;
    float width;
    render2d::Color color;
  };

  // Holds the list by reference: make one inside the system that takes it.
  class Canvas {
   private:
    render2d::TriangleList* triangles_;
    int16_t layer_ = 0;
    render2d::Blend blend_ = render2d::Blend::Alpha;
    render2d::Sampling sampling_ = render2d::Sampling::Nearest;
    render2d::Space space_ = render2d::Space::World;

   public:
    explicit Canvas(render2d::TriangleList& triangles) noexcept;

    void setLayer(int16_t layer) noexcept;
    void setBlend(render2d::Blend blend) noexcept;
    void setSampling(render2d::Sampling sampling) noexcept;
    void setSpace(render2d::Space space) noexcept;

    render2d::Sampling sampling() const noexcept;
    render2d::Space space() const noexcept;

    void triangle(const math::Vector2 (&points)[3], const render2d::Color (&colors)[3]);
    void triangle(const math::Vector2 (&points)[3], render2d::Color color);
    void quad(const math::Vector2 (&points)[4], const render2d::Color (&colors)[4]);
    void quad(const math::Vector2 (&points)[4], render2d::Color color);
    // Convex points only: a concave one draws triangles outside its outline.
    void polygon(std::span<const math::Vector2> points, std::span<const render2d::Color> colors);
    void polygon(std::span<const math::Vector2> points, render2d::Color color);
    void ellipse(math::Vector2 center, math::Vector2 radii, render2d::Color color, uint32_t segments = 32);
    void ellipse(math::Vector2 center, math::Vector2 radii, render2d::Color centerColor, render2d::Color edgeColor, uint32_t segments = 32);
    void line(math::Vector2 from, math::Vector2 to, float width, render2d::Color color);
    void line(math::Vector2 from, math::Vector2 to, float width, render2d::Color fromColor, render2d::Color toColor);
    void ribbon(std::span<const RibbonPoint> points);
    // Takes the loaded atlas of atlasHandle: the texture coordinates are computed here.
    void sprite(assets::Handle<render2d::Atlas> atlasHandle, const render2d::Atlas& atlas, uint32_t index, math::Vector2 center, math::Vector2 size, float angle, render2d::Color tint);
    // Takes no loaded atlas and insets no texel. A null atlasHandle draws a solid quad.
    void image(assets::Handle<render2d::Atlas> atlasHandle, const render2d::AtlasRectangle& rectangle, math::Vector2 center, math::Vector2 size, float angle, render2d::Color tint);

   private:
    // The texture coordinates stay inset texels inside the rectangle.
    void appendImage(assets::Handle<render2d::Atlas> atlasHandle, const render2d::AtlasRectangle& rectangle, float inset, math::Vector2 center, math::Vector2 size, float angle, render2d::Color tint);
    // Appends the indices of a fan over the vertices the caller pushes next, and counts them in a batch of the atlas.
    void appendFan(uint32_t pointCount, assets::Handle<render2d::Atlas> atlas);
    void countInBatch(uint32_t indexCount, assets::Handle<render2d::Atlas> atlas);
    void pushVertex(math::Vector2 position, render2d::Color color, math::Vector2 texel = {0.0f, 0.0f});
  };

}
