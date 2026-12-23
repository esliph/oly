#include "extraction.hpp"

#include <algorithm>
#include <optional>
#include <vector>

#include "chunk_versions.hpp"
#include "draw_list.hpp"
#include "draw_order.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/assets/store.hpp"
#include "oly/essentials2d/schema.generated.hpp"
#include "oly/render2d/atlas.hpp"
#include "oly/render2d/plugin.hpp"
#include "oly/render2d/triangles.hpp"

namespace oly::render2d::detail {

  namespace {

    using essentials2d::WorldTransform;

    // Frame resource: scratch of the extraction, kept so it allocates nothing once warm.
    struct ExtractionScratch {
      std::vector<assets::UntypedHandle> atlases;
      // Every atlas named so far that is still loaded, so one that leaves the screen is neither copied nor uploaded again.
      std::vector<ExtractedAtlas> knownAtlases;
      std::vector<uint8_t> chunkSeen; // by index in DrawList::chunks
    };

    void noteAtlas(std::vector<assets::UntypedHandle>& atlases, assets::UntypedHandle handle) {
      if (std::find(atlases.begin(), atlases.end(), handle) == atlases.end()) {
        atlases.push_back(handle);
      }
    }

    uint32_t packTint(const Sprite& sprite) {
      return static_cast<uint32_t>(sprite.red) | static_cast<uint32_t>(sprite.green) << 8 | static_cast<uint32_t>(sprite.blue) << 16 | static_cast<uint32_t>(sprite.alpha) << 24;
    }

    void extractSprites(app::Query<const Sprite, const WorldTransform>& entities, const assets::Assets<Atlas>& atlases, ExtractionScratch& scratch, DrawList& drawList) {
      drawList.sprites.clear();
      drawList.spriteKeys.clear();

      // Sprites of one atlas tend to sit together in a table, so the lookup runs once per run of them.
      std::optional<assets::UntypedHandle> lastHandle;
      const Atlas* atlas = nullptr;

      entities.each([&](ecs::Entity entity, const Sprite& sprite, const WorldTransform& transform) {
        if (lastHandle != sprite.atlas.untyped) {
          lastHandle = sprite.atlas.untyped;
          atlas = atlases.get(sprite.atlas);

          if (atlas != nullptr) {
            noteAtlas(scratch.atlases, sprite.atlas.untyped);
          }
        }

        if (atlas == nullptr || sprite.index >= atlas->rectangles.size()) {
          return;
        }

        drawList.sprites.push_back(SpriteInstance{transform.x, transform.y, sprite.width * transform.scaleX, sprite.height * transform.scaleY, transform.angle, sprite.index, packTint(sprite), 0.0f});
        drawList.spriteKeys.push_back(SpriteKey{sprite.layer, depthOrder(sprite.depth), sprite.atlas.untyped, entity});
      });
    }

    void copyTiles(ecs::Entity entity, const TileChunk& chunk, ChunkVersions& versions, ExtractedChunk& extracted) {
      extracted.tiles = chunk.tiles;
      extracted.version = versions.versionOf(entity, extracted.tiles);
    }

    void extractChangedChunks(app::Query<const TileChunk, ecs::Changed<TileChunk>>& changed, ChunkVersions& versions, DrawList& drawList) {
      changed.each([&](ecs::Entity entity, const TileChunk& chunk) {
        const auto found = drawList.chunkOfEntity.find(entityKey(entity));

        if (found != drawList.chunkOfEntity.end()) {
          copyTiles(entity, chunk, versions, drawList.chunks[found->second]);
        }
      });
    }

    void removeUnseenChunks(const std::vector<uint8_t>& seen, DrawList& drawList) {
      // Backwards, so the entry a removal moves into the hole was already kept.
      for (size_t index = seen.size(); index-- > 0;) {
        if (seen[index] != 0) {
          continue;
        }

        drawList.chunkOfEntity.erase(entityKey(drawList.chunks[index].entity));

        if (index + 1 != drawList.chunks.size()) {
          drawList.chunks[index] = drawList.chunks.back();
          drawList.chunkOfEntity[entityKey(drawList.chunks[index].entity)] = static_cast<uint32_t>(index);
        }

        drawList.chunks.pop_back();
      }
    }

    void extractMembership(app::Query<const TileChunk, const WorldTransform>& entities, ChunkVersions& versions, ExtractionScratch& scratch, DrawList& drawList) {
      scratch.chunkSeen.assign(drawList.chunks.size(), 0);

      entities.each([&](ecs::Entity entity, const TileChunk& chunk, const WorldTransform& transform) {
        const auto [found, added] = drawList.chunkOfEntity.try_emplace(entityKey(entity), static_cast<uint32_t>(drawList.chunks.size()));

        if (added) {
          drawList.chunks.emplace_back();
          drawList.chunks.back().entity = entity;
          copyTiles(entity, chunk, versions, drawList.chunks.back());
          scratch.chunkSeen.push_back(0);
        }

        ExtractedChunk& extracted = drawList.chunks[found->second];
        extracted.atlas = chunk.atlas.untyped;
        extracted.originX = transform.x;
        extracted.originY = transform.y;
        extracted.tileSize = chunk.tileSize;
        extracted.layer = chunk.layer;
        scratch.chunkSeen[found->second] = 1;

        noteAtlas(scratch.atlases, extracted.atlas);
      });

      removeUnseenChunks(scratch.chunkSeen, drawList);
      versions.forgetAllExcept(drawList);
    }

    void refreshKnownAtlas(assets::UntypedHandle handle, const Atlas& atlas, std::vector<ExtractedAtlas>& known) {
      auto found = std::find_if(known.begin(), known.end(), [&](const ExtractedAtlas& extracted) { return extracted.handle == handle; });

      if (found == known.end()) {
        known.push_back(ExtractedAtlas{handle, 0, 0, 0, nullptr, {}});
        found = known.end() - 1;
      }

      if (found->revision != atlas.revision) {
        found->revision = atlas.revision;
        found->width = atlas.width;
        found->height = atlas.height;
        found->pixels = std::make_shared<const std::vector<uint8_t>>(atlas.pixels);
        found->rectangles = atlas.rectangles;
      }
    }

    void copyKnownAtlases(const assets::Assets<Atlas>& atlases, ExtractionScratch& scratch, DrawList& drawList) {
      std::vector<ExtractedAtlas>& known = scratch.knownAtlases;

      std::erase_if(known, [&](const ExtractedAtlas& extracted) { return atlases.get(assets::typed<Atlas>(extracted.handle)) == nullptr; });

      for (const assets::UntypedHandle handle : scratch.atlases) {
        if (const Atlas* atlas = atlases.get(assets::typed<Atlas>(handle))) {
          refreshKnownAtlas(handle, *atlas, known);
        }
      }

      for (const ExtractedAtlas& extracted : known) {
        refreshKnownAtlas(extracted.handle, *atlases.get(assets::typed<Atlas>(extracted.handle)), known);
      }

      const bool current = std::ranges::equal(drawList.atlases, known, [](const ExtractedAtlas& left, const ExtractedAtlas& right) static { return left.handle == right.handle && left.revision == right.revision; });

      if (!current) {
        drawList.atlases = known;
      }
    }

    void extractDrawList(app::Query<const Sprite, const WorldTransform> sprites, app::Query<const TileChunk, ecs::Changed<TileChunk>> changedChunks, app::Query<const TileChunk, const WorldTransform> chunks, app::Res<const assets::Assets<Atlas>> atlases, app::FrameRes<ChunkVersions> versions, app::FrameRes<ExtractionScratch> scratch, app::ExtractInto<DrawList> drawList) {
      scratch->atlases.clear();

      extractSprites(sprites, *atlases, *scratch, *drawList);
      extractChangedChunks(changedChunks, *versions, *drawList);
      extractMembership(chunks, *versions, *scratch, *drawList);
    }

    void extractAtlases(app::Res<const assets::Assets<Atlas>> atlases, app::ExtractInto<TriangleList> triangles, app::FrameRes<ExtractionScratch> scratch, app::ExtractInto<DrawList> drawList) {
      for (const TriangleBatch& batch : triangles->batches) {
        if (!batch.atlas.isNull()) {
          noteAtlas(scratch->atlases, batch.atlas.untyped);
        }
      }

      copyKnownAtlases(*atlases, *scratch, *drawList);
    }

  }

  void addExtraction(app::Engine& engine) {
    engine.addSnapshot<DrawList>();
    engine.insertFrameResource(ChunkVersions{});
    engine.insertFrameResource(ExtractionScratch{});
    engine.addSystem<&extractDrawList>(app::Extract{}, "render2d.extractDrawList");
    engine.addSystem<&extractAtlases>(CollectAtlases{}, "render2d.extractAtlases").after("render2d.checkTriangles");
  }

}
