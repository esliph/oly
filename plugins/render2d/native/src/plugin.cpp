#include "oly/render2d/plugin.hpp"

#include <chrono>
#include <memory>
#include <tuple>

#include "chunk_residency.hpp"
#include "extraction.hpp"
#include "oly/app/engine.hpp"
#include "oly/native_host/window.hpp"
#include "oly/render2d/atlas.hpp"
#include "oly/render2d/device.hpp"
#include "oly/render2d/triangles.hpp"
#include "renderer.hpp"
#include "triangles.hpp"

namespace oly::render2d {

  namespace {

    static_assert(std::tuple_size_v<decltype(TileChunk::tiles)> == ChunkTiles);

    void planChunks(app::Extracted<detail::DrawList> drawList, app::Extracted<TriangleList> triangles, app::FrameRes<detail::ChunkResidency> residency, app::FrameRes<Statistics> statistics) {
      residency->plan(*drawList, *statistics);
      statistics->triangleVertices = static_cast<uint32_t>(triangles->vertices.size());
      statistics->triangleBatches = static_cast<uint32_t>(triangles->batches.size());
    }

    void drawFrame(app::FrameRes<Device> device, app::Extracted<detail::DrawList> drawList, app::Extracted<TriangleList> triangles, app::FrameRes<detail::ChunkResidency> residency, app::FrameRes<const View> view, app::FrameRes<Statistics> statistics) {
      const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
      detail::Renderer& renderer = device->renderer();

      device->setMeasureGpu(statistics->measureGpu);
      statistics->gpuNanoseconds = device->lastGpuNanoseconds();

      for (const ecs::Entity entity : residency->frees()) {
        renderer.free(entity);
      }

      for (const uint32_t index : residency->uploads()) {
        const detail::ExtractedChunk& chunk = drawList->chunks[index];

        renderer.upload(chunk.entity, chunk.tiles);
      }

      renderer.draw(*device, *drawList, *triangles, *view);

      const std::chrono::steady_clock::duration elapsed = std::chrono::steady_clock::now() - start;

      statistics->renderNanoseconds = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count());
    }

  }

  void installWithoutDevice(app::Engine& engine) {
    detail::addTriangles(engine);
    detail::addExtraction(engine);

    engine.insertFrameResource(View{});
    engine.insertFrameResource(Statistics{});
    engine.insertFrameResource(detail::ChunkResidency{});
    engine.addSystem<&planChunks>(app::Render{}, "render2d.planChunks");
  }

  void Plugin::install(app::Engine& engine) {
    if (engine.world().tryResource<assets::Assets<Atlas>>() == nullptr) {
      registerAtlasLoader(engine.assets());
    }

    engine.provideFrameService<app::GpuDevice, Device>("render2d", [](app::Engine& owner) -> std::unique_ptr<Device> {
      app::HostWindow* window = owner.frameService<app::HostWindow>();

      if (window == nullptr) {
        return nullptr;
      }

      return std::make_unique<Device>(*window);
    });

    if (engine.tryFrameResource<native_host::Window>() == nullptr) {
      detail::addTriangles(engine);
      return;
    }

    installWithoutDevice(engine);
    engine.addSystem<&drawFrame>(app::Render{}, "render2d.drawFrame").after<&planChunks>();
  }

}
