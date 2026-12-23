#include "triangles.hpp"

#include <cstdint>

#include "oly/app/system_parameters.hpp"
#include "oly/core/assert.hpp"
#include "oly/render2d/plugin.hpp"
#include "oly/render2d/triangles.hpp"

namespace oly::render2d::detail {

  namespace {

    struct TrianglesAdded {};

    void clearTriangles(app::ExtractInto<TriangleList> triangles) {
      triangles->vertices.clear();
      triangles->indices.clear();
      triangles->batches.clear();
    }

    void checkTriangles([[maybe_unused]] app::ExtractInto<TriangleList> triangles) {
#if OLY_ENABLE_ASSERTS
      for (const TriangleBatch& batch : triangles->batches) {
        const uint64_t end = static_cast<uint64_t>(batch.firstIndex) + batch.indexCount;

        OLY_ASSERT(end <= triangles->indices.size(), "checkTriangles: a batch with firstIndex={} and indexCount={} goes past the {} indices", batch.firstIndex, batch.indexCount, triangles->indices.size());

        for (uint64_t position = batch.firstIndex; position < end; ++position) {
          OLY_ASSERT(triangles->indices[position] < triangles->vertices.size(), "checkTriangles: index {} names vertex {} of {}", position, triangles->indices[position], triangles->vertices.size());
        }
      }
#endif
    }

  }

  void addTriangles(app::Engine& engine) {
    if (engine.tryFrameResource<TrianglesAdded>() != nullptr) {
      return;
    }

    engine.insertFrameResource(TrianglesAdded{});
    engine.addSnapshot<TriangleList>();
    engine.addPhase<CollectAtlases>(app::Extraction{}).after<app::Extract>();
    engine.addSystem<&clearTriangles>(app::ExtractBefore{}, "render2d.clearTriangles");
    engine.addSystem<&checkTriangles>(CollectAtlases{}, "render2d.checkTriangles");
  }

}
