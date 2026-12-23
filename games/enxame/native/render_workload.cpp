#include "render_workload.hpp"

#include "draw_snapshot.hpp"
#include "oly/app/system_parameters.hpp"

namespace enxame {

  namespace {

    void writeVertices(oly::app::Extracted<DrawSnapshot> snapshot, oly::app::FrameRes<VertexBuffer> buffer) {
      std::vector<Vertex>& vertices = buffer->vertices;

      vertices.resize(snapshot->sprites.size() * 4);

      Vertex* out = vertices.data();

      for (const Sprite& sprite : snapshot->sprites) {
        const float half = sprite.size / 2.0f;
        const Color color = sprite.color;

        out[0] = {sprite.x - half, sprite.y - half, color.red, color.green, color.blue, 255};
        out[1] = {sprite.x + half, sprite.y - half, color.red, color.green, color.blue, 255};
        out[2] = {sprite.x + half, sprite.y + half, color.red, color.green, color.blue, 255};
        out[3] = {sprite.x - half, sprite.y + half, color.red, color.green, color.blue, 255};
        out += 4;
      }
    }

  }

  void addRenderWorkload(oly::app::Engine& engine, uint32_t expectedSprites) {
    addDrawExtraction(engine);
    engine.insertFrameResource(VertexBuffer{}).vertices.reserve(4ull * expectedSprites);
    engine.addSystem<&writeVertices>(oly::app::Render{}, "writeVertices");
  }

}
