#pragma once

#include <cstdint>
#include <optional>

#include "oly/app/plugin.hpp"

namespace oly::render2d {

  inline constexpr uint32_t ChunkSide = 32;
  inline constexpr uint32_t ChunkTiles = ChunkSide * ChunkSide;
  inline constexpr uint16_t EmptyTile = 0xFFFF;

  // The extraction phase after app::Extract: the plugin checks the TriangleList there and copies the atlases it names.
  struct CollectAtlases {};

  struct ViewCenter {
    float x;
    float y;
  };

  // A frame resource. World point center lands on the logical area's center, scaled by zoom; with no center the logical
  // area's center is used, so world units are logical units.
  struct View {
    float zoom = 1.0f;
    std::optional<ViewCenter> center;
  };

  // A frame resource, rewritten by each frame's render: what that frame drew and uploaded.
  struct Statistics {
    uint32_t sprites = 0;
    uint32_t chunksUploaded = 0;
    uint64_t bytesUploaded = 0;
    uint32_t chunksFreed = 0;
    uint32_t residentChunks = 0;
    uint64_t renderNanoseconds = 0;
    bool measureGpu = false;
    uint64_t gpuNanoseconds = 0;
    uint32_t triangleVertices = 0;
    uint32_t triangleBatches = 0;
  };

  // For tests and tools: nothing reaches a GPU and Statistics still counts what would be uploaded. Call it after the atlas
  // loader is registered (the Plugin or registerAtlasLoader), which is what inserts Assets<Atlas>.
  void installWithoutDevice(app::Engine& engine);

  // Provides the GpuDevice role as "render2d". The device opens on the HostWindow when the role resolves; with no HostWindow
  // (a headless run) the role has no provider and the frames run unbracketed.
  class Plugin final : public app::Plugin {
   public:
    void install(app::Engine& engine) override;
  };

}
