#pragma once

#include <cstdint>
#include <vector>

#include "draw_list.hpp"
#include "oly/render2d/triangles.hpp"

namespace oly::render2d::detail {

  // Integers that sort as the depths do: -0.0 equals 0.0, and every NaN is one value above +infinity.
  uint32_t depthOrder(float depth) noexcept;

  // Lives from frame to frame: a frame starts from the order of the last one, which few changes put out of order.
  struct DrawOrder {
    std::vector<uint32_t> indices; // into the DrawList, in draw order
    std::vector<uint32_t> displaced; // scratch, kept so a warm frame allocates nothing
  };

  void orderSprites(const DrawList& drawList, DrawOrder& order);
  void orderChunks(const DrawList& drawList, DrawOrder& order);
  void orderBatches(const TriangleList& triangles, DrawOrder& order);

}
