#pragma once

#include <cstdint>
#include <vector>

#include "oly/assets/handle.hpp"
#include "oly/render2d/atlas.hpp"

namespace oly::render2d {

  struct Color {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t alpha;

    friend bool operator==(const Color&, const Color&) = default;
  };

  // Additive adds the source color times its alpha to the target.
  enum class Blend : uint8_t { Alpha,
                               Additive };

  enum class Sampling : uint8_t { Nearest,
                                  Linear };

  // World goes through the View, as sprites do; Screen is logical units from the top left.
  enum class Space : uint8_t { World,
                               Screen };

  struct Vertex {
    float x;
    float y;
    float u; // in pixels of the atlas, as v
    float v;
    Color color;
  };

  // A null atlas draws the vertex colors alone. A batch whose atlas is not loaded is not drawn.
  struct TriangleBatch {
    assets::Handle<Atlas> atlas;
    uint32_t firstIndex;
    uint32_t indexCount;
    int16_t layer;
    Blend blend;
    Sampling sampling;
    Space space;
  };

  // A snapshot the plugin adds and empties before app::Extract of each frame. Batches are drawn by layer and, inside one, in
  // the order of the list, above the chunks and sprites of that layer.
  struct TriangleList {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<TriangleBatch> batches;
  };

}
