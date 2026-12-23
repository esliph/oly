#pragma once

#include <cstdint>
#include <vector>

#include "oly/app/engine.hpp"

namespace enxame {

  struct Vertex {
    float x;
    float y;
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t alpha;
  };

  // What a renderer would upload: four vertices per sprite. A frame resource, so it lives outside the World.
  struct VertexBuffer {
    std::vector<Vertex> vertices;
  };

  // The CPU half of a draw, frozen as the render workload of the benchmarks: the sprite snapshot, then writeVertices in app::Render.
  // It draws nothing and reads no World, so it costs the frame what a draw's CPU side costs.
  void addRenderWorkload(oly::app::Engine& engine, uint32_t expectedSprites);

}
