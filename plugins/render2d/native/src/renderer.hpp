#pragma once

#include <SDL3/SDL_gpu.h>

#include <array>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

#include "draw_list.hpp"
#include "draw_order.hpp"
#include "oly/render2d/triangles.hpp"

namespace oly::render2d {

  class Device;

}

namespace oly::render2d::detail {

  // A GPU buffer and the transfer buffer that feeds it, grown together and reused from frame to frame.
  struct StreamBuffer {
    SDL_GPUBuffer* buffer = nullptr;
    SDL_GPUTransferBuffer* transfer = nullptr;
    uint32_t capacity = 0; // in elements
  };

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
    SDL_GPUGraphicsPipeline* alphaTrianglePipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* additiveTrianglePipeline_ = nullptr;
    SDL_GPUSampler* nearestSampler_ = nullptr;
    SDL_GPUSampler* linearSampler_ = nullptr;
    SDL_GPUTexture* whiteTexture_ = nullptr;
    StreamBuffer sprites_;
    StreamBuffer vertices_;
    StreamBuffer indices_;
    SDL_GPUTransferBuffer* chunkTransfer_ = nullptr;
    uint32_t chunkTransferCapacity_ = 0;
    std::vector<StagedChunk> stagedChunks_;
    std::unordered_map<uint64_t, SDL_GPUBuffer*> chunks_; // keyed by entityKey
    std::unordered_map<uint64_t, AtlasTexture> atlases_; // keyed by the atlas handle
    std::unordered_map<uint64_t, uint64_t> rejectedRevisions_; // by atlas handle: a revision with no texture, not retried
    DrawOrder spriteOrder_;
    DrawOrder chunkOrder_;
    DrawOrder batchOrder_;

   public:
    // Throws std::runtime_error with SDL's message when a pipeline, a sampler or the white texture cannot be created.
    Renderer(SDL_GPUDevice* gpu, SDL_GPUTextureFormat targetFormat);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // The tiles reach the GPU in the copy pass of the next draw.
    void upload(ecs::Entity entity, std::span<const uint16_t, ChunkTiles> tiles);
    void free(ecs::Entity entity);
    void draw(Device& device, const DrawList& drawList, const TriangleList& triangles, const View& view);

   private:
    void release() noexcept;
    void syncAtlases(SDL_GPUCopyPass* pass, const DrawList& drawList);
    void markListedAtlases(const DrawList& drawList);
    void releaseUnlistedAtlases();
    void uploadAtlas(SDL_GPUCopyPass* pass, const ExtractedAtlas& extracted);
    void releaseAtlas(const AtlasTexture& atlas) noexcept;
    void flushChunks(SDL_GPUCopyPass* pass);
    void uploadSprites(SDL_GPUCopyPass* pass, const DrawList& drawList);
    void uploadTriangles(SDL_GPUCopyPass* pass, const TriangleList& triangles);
    void* mapStream(StreamBuffer& stream, uint32_t count, uint32_t elementBytes, SDL_GPUBufferUsageFlags usage);
    void releaseStream(StreamBuffer& stream) noexcept;
    void drawLayers(Device& device, SDL_GPURenderPass* pass, const DrawList& drawList, const TriangleList& triangles, const View& view);
    void drawBatch(Device& device, SDL_GPURenderPass* pass, const TriangleBatch& batch, const View& view);
    void drawChunk(Device& device, SDL_GPURenderPass* pass, const ExtractedChunk& chunk, const View& view);
    void drawSpriteRun(Device& device, SDL_GPURenderPass* pass, assets::UntypedHandle atlas, const View& view, uint32_t first, uint32_t count);
  };

}
