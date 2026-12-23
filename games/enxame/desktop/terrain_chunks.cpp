#include "terrain_chunks.hpp"

#include <array>

#include "oly/render2d/plugin.hpp"

namespace enxame {

  namespace {

    using oly::essentials2d::Position;
    using oly::render2d::ChunkSide;
    using oly::render2d::TileChunk;

    // Rectangles of the placeholder atlas.
    constexpr uint16_t BaseRectangle = 1;
    constexpr uint16_t BlockedRectangle = 2;

    using Tiles = std::array<uint16_t, oly::render2d::ChunkTiles>;

    Tiles blockTiles(const TileMap& map, TilePosition corner) {
      Tiles tiles{};

      for (uint32_t y = 0; y < ChunkSide; ++y) {
        for (uint32_t x = 0; x < ChunkSide; ++x) {
          tiles[y * ChunkSide + x] = terrainTile(map, {corner.x + static_cast<int32_t>(x), corner.y + static_cast<int32_t>(y)});
        }
      }

      return tiles;
    }

  }

  void createTerrainChunks(oly::app::Engine& engine, oly::assets::Handle<oly::render2d::Atlas> atlas) {
    oly::ecs::World& world = engine.world();
    const TileMap& map = world.resource<TileMap>();

    for (uint32_t y = 0; y < map.height(); y += ChunkSide) {
      for (uint32_t x = 0; x < map.width(); x += ChunkSide) {
        const TilePosition corner{static_cast<int32_t>(x), static_cast<int32_t>(y)};
        const Position position{static_cast<float>(x) * map.tileSize(), static_cast<float>(y) * map.tileSize()};

        world.spawn(position, TileChunk{atlas, map.tileSize(), blockTiles(map, corner), 0});
      }
    }

    world.insertResource(TerrainVersion{map.version()});
  }

  uint16_t terrainTile(const TileMap& map, TilePosition tile) {
    if (tile.x == map.base().x && tile.y == map.base().y) {
      return BaseRectangle;
    }

    return map.blocked(tile) ? BlockedRectangle : oly::render2d::EmptyTile;
  }

  void syncTerrainChunks(oly::app::Res<const TileMap> map, oly::app::Res<TerrainVersion> version, oly::app::Query<const Position, const TileChunk> chunks, oly::app::Lookup<TileChunk> writable) {
    if (version->synced == map->version()) {
      return;
    }

    chunks.each([&](oly::ecs::Entity entity, const Position& position, const TileChunk& chunk) {
      const Tiles tiles = blockTiles(*map, map->tileAt(position.x, position.y));

      if (tiles != chunk.tiles) {
        writable.get(entity).tiles = tiles;
      }
    });

    version->synced = map->version();
  }

}
