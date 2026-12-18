#pragma once

#include <SDL3/SDL_gpu.h>

#include <array>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

#include "draw_list.hpp"

namespace oly::render2d {
  class Device;
}

namespace oly::render2d::detail {
  class Renderer {
   private:
    struct AtlasTexture {
      SDL_GPUTexture* texture;
      SDL_GPUBuffer* rectangles;
      uint64_t revision;
      uint32_t width;
      uint32_t height;
      uint32_t rectangleCount;
      bool listed = false; // scratch of syncAtlases, false between calls
    };

    struct StagedChunk {
      SDL_GPUBuffer* buffer;
      std::array<uint16_t, ChunkTiles> tiles;
    };

    SDL_GPUDevice* gpu_;
    SDL_GPUGraphicsPipeline* spritePipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* tilePipeline_ = nullptr;
    SDL_GPUSampler* sampler_ = nullptr;
    SDL_GPUBuffer* sprites_ = nullptr;
    SDL_GPUTransferBuffer* spriteTransfer_ = nullptr;
    uint32_t spriteCapacity_ = 0;
    SDL_GPUTransferBuffer* chunkTransfer_ = nullptr;
    uint32_t chunkTransferCapacity_ = 0;
    std::vector<StagedChunk> stagedChunks_;
    std::unordered_map<uint64_t, SDL_GPUBuffer*> chunks_; // keyed by entityKey
    std::unordered_map<uint64_t, AtlasTexture> atlases_; // keyed by the atlas handle
    std::unordered_map<uint64_t, uint64_t> rejectedRevisions_; // by atlas handle: a revision with no texture, not retried
    std::vector<uint32_t> spriteOrder_;
    std::vector<uint32_t> chunkOrder_;

   public:
    // Throws std::runtime_error with SDL's message when a pipeline or the sampler cannot be created.
    Renderer(SDL_GPUDevice* gpu, SDL_GPUTextureFormat targetFormat);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // The tiles reach the GPU in the copy pass of the next draw.
    void upload(ecs::Entity entity, std::span<const uint16_t, ChunkTiles> tiles);
    void free(ecs::Entity entity);
    void draw(Device& device, const DrawList& drawList, const View& view);

   private:
    void release() noexcept;
    void syncAtlases(SDL_GPUCopyPass* pass, const DrawList& drawList);
    void markListedAtlases(const DrawList& drawList);
    void releaseUnlistedAtlases();
    void uploadAtlas(SDL_GPUCopyPass* pass, const ExtractedAtlas& extracted);
    void releaseAtlas(const AtlasTexture& atlas) noexcept;
    void flushChunks(SDL_GPUCopyPass* pass);
    void uploadSprites(SDL_GPUCopyPass* pass, const DrawList& drawList);
    void orderDraws(const DrawList& drawList);
    void drawLayers(Device& device, SDL_GPURenderPass* pass, const DrawList& drawList, const View& view);
    void drawChunk(Device& device, SDL_GPURenderPass* pass, const ExtractedChunk& chunk, const View& view);
    void drawSpriteRun(Device& device, SDL_GPURenderPass* pass, assets::UntypedHandle atlas, const View& view, uint32_t first, uint32_t count);
  };
}
