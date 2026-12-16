#include "oly/render2d/plugin.hpp"

#include <memory>
#include <tuple>

#include "chunk_residency.hpp"
#include "extraction.hpp"
#include "oly/app/engine.hpp"
#include "oly/render2d/atlas.hpp"
#include "oly/render2d/device.hpp"

namespace oly::render2d {
  namespace {
    static_assert(std::tuple_size_v<decltype(TileChunk::tiles)> == ChunkTiles);

    void planChunks(app::Extracted<detail::DrawList> drawList, app::FrameRes<detail::ChunkResidency> residency, app::FrameRes<Statistics> statistics) {
      residency->plan(*drawList, *statistics);
    }
  }

  void installWithoutDevice(app::Engine& engine) {
    detail::addExtraction(engine);

    engine.insertFrameResource(View{});
    engine.insertFrameResource(Statistics{});
    engine.insertFrameResource(detail::ChunkResidency{});
    engine.addSystem<&planChunks>(app::Render{}, "render2d.planChunks");
  }

  void Plugin::install(app::Engine& engine) {
    registerAtlasLoader(engine.assets());

    engine.provideFrameService<app::GpuDevice, Device>("render2d", [](app::Engine& owner) -> std::unique_ptr<Device> {
      app::HostWindow* window = owner.frameService<app::HostWindow>();

      if (window == nullptr) {
        return nullptr;
      }

      return std::make_unique<Device>(*window);
    });
  }
}
