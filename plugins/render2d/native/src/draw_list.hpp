#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "oly/assets/handle.hpp"
#include "oly/ecs/entity.hpp"
#include "oly/render2d/atlas.hpp"
#include "oly/render2d/plugin.hpp"

namespace oly::render2d::detail {

  // The layout of the std430 struct the sprite shader reads.
  struct SpriteInstance {
    float x;
    float y;
    float width;
    float height;
    float angle;
    uint32_t rectangle;
    uint32_t color; // RGBA8, red in the low byte
    float padding;
  };

  static_assert(sizeof(SpriteInstance) == 32);

  // Apart from the instance, so the sort reads 24 bytes a sprite and not 56.
  struct SpriteKey {
    int16_t layer;
    uint32_t depthOrder;
    assets::UntypedHandle atlas;
    ecs::Entity entity;
  };

  static_assert(sizeof(SpriteKey) == 24);

  struct ExtractedChunk {
    ecs::Entity entity;
    assets::UntypedHandle atlas;
    float originX;
    float originY;
    float tileSize;
    int16_t layer;
    uint64_t version;
    std::array<uint16_t, ChunkTiles> tiles;
  };

  struct ExtractedAtlas {
    assets::UntypedHandle handle;
    uint64_t revision;
    uint32_t width;
    uint32_t height;
    // Shared by both instances of the snapshot: a revision's content never changes.
    std::shared_ptr<const std::vector<uint8_t>> pixels;
    std::vector<AtlasRectangle> rectangles;
  };

  struct DrawList {
    std::vector<SpriteInstance> sprites;
    std::vector<SpriteKey> spriteKeys; // by index in sprites
    std::vector<ExtractedChunk> chunks;
    std::unordered_map<uint64_t, uint32_t> chunkOfEntity; // keyed by entityKey, the index in chunks
    std::vector<ExtractedAtlas> atlases;
  };

  inline uint64_t entityKey(ecs::Entity entity) noexcept {
    return (static_cast<uint64_t>(entity.index) << 32) | entity.generation;
  }

}
