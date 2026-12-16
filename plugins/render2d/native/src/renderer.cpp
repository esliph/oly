#include "renderer.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_log.h>

#include <algorithm>
#include <cstring>
#include <numeric>
#include <stdexcept>
#include <string>
#include <tuple>

#include "oly/render2d/device.hpp"
#include "sprite.frag.spv.hpp"
#include "sprite.vert.spv.hpp"
#include "tile.vert.spv.hpp"

namespace oly::render2d::detail {
  namespace {
    constexpr uint32_t VerticesPerQuad = 6;
    constexpr uint32_t ChunkBytes = ChunkTiles * sizeof(uint16_t);
    // SDL's GPU API has no query for the device's limit, and a driver may accept a larger image and misbehave.
    constexpr uint32_t MaxAtlasSide = 16384;

    // The std140 layout of the View block in the vertex shaders.
    struct ViewUniform {
      float centerX;
      float centerY;
      float logicalWidth;
      float logicalHeight;
      float atlasWidth;
      float atlasHeight;
      float originX;
      float originY;
      float zoom;
      float tileSize;
      uint32_t rectangleCount;
      uint32_t padding;
    };

    static_assert(sizeof(ViewUniform) == 48);

    [[noreturn]] void fail(const char* what) {
      throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
    }

    uint64_t handleKey(assets::UntypedHandle handle) noexcept {
      return (static_cast<uint64_t>(handle.slot) << 32) | handle.generation;
    }

    SDL_GPUShader* createShader(SDL_GPUDevice* gpu, std::span<const unsigned char> code, SDL_GPUShaderStage stage) {
      const bool vertex = stage == SDL_GPU_SHADERSTAGE_VERTEX;

      SDL_GPUShaderCreateInfo info{};
      info.code = code.data();
      info.code_size = code.size();
      info.entrypoint = "main";
      info.format = SDL_GPU_SHADERFORMAT_SPIRV;
      info.stage = stage;
      info.num_samplers = vertex ? 0 : 1;
      info.num_storage_buffers = vertex ? 2 : 0;
      info.num_uniform_buffers = vertex ? 1 : 0;

      return SDL_CreateGPUShader(gpu, &info);
    }

    SDL_GPUGraphicsPipeline* createPipeline(SDL_GPUDevice* gpu, std::span<const unsigned char> vertexCode, SDL_GPUTextureFormat targetFormat) {
      SDL_GPUShader* vertex = createShader(gpu, vertexCode, SDL_GPU_SHADERSTAGE_VERTEX);
      SDL_GPUShader* fragment = createShader(gpu, SpriteFragmentSpirv, SDL_GPU_SHADERSTAGE_FRAGMENT);
      SDL_GPUGraphicsPipeline* pipeline = nullptr;

      if (vertex != nullptr && fragment != nullptr) {
        SDL_GPUColorTargetDescription color{};
        color.format = targetFormat;
        color.blend_state.enable_blend = true;
        color.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        color.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        color.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        color.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vertex;
        info.fragment_shader = fragment;
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.target_info.color_target_descriptions = &color;
        info.target_info.num_color_targets = 1;
        pipeline = SDL_CreateGPUGraphicsPipeline(gpu, &info);
      }

      if (vertex != nullptr) {
        SDL_ReleaseGPUShader(gpu, vertex);
      }

      if (fragment != nullptr) {
        SDL_ReleaseGPUShader(gpu, fragment);
      }

      return pipeline;
    }

    SDL_GPUBuffer* createStorageBuffer(SDL_GPUDevice* gpu, uint32_t size) {
      SDL_GPUBufferCreateInfo info{};
      info.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
      info.size = size;

      SDL_GPUBuffer* buffer = SDL_CreateGPUBuffer(gpu, &info);

      if (buffer == nullptr) {
        fail("SDL GPU storage buffer");
      }

      return buffer;
    }

    SDL_GPUTransferBuffer* createUploadBuffer(SDL_GPUDevice* gpu, uint32_t size) {
      SDL_GPUTransferBufferCreateInfo info{};
      info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
      info.size = size;

      SDL_GPUTransferBuffer* buffer = SDL_CreateGPUTransferBuffer(gpu, &info);

      if (buffer == nullptr) {
        fail("SDL GPU transfer buffer");
      }

      return buffer;
    }

    void* map(SDL_GPUDevice* gpu, SDL_GPUTransferBuffer* buffer, bool cycle) {
      void* mapped = SDL_MapGPUTransferBuffer(gpu, buffer, cycle);

      if (mapped == nullptr) {
        fail("SDL GPU map transfer buffer");
      }

      return mapped;
    }

    void copyToBuffer(SDL_GPUCopyPass* pass, SDL_GPUTransferBuffer* source, uint32_t offset, SDL_GPUBuffer* destination, uint32_t size, bool cycle) {
      const SDL_GPUTransferBufferLocation from{source, offset};
      const SDL_GPUBufferRegion to{destination, 0, size};

      SDL_UploadToGPUBuffer(pass, &from, &to, cycle);
    }

    ViewUniform viewUniform(const Device& device, const View& view) {
      const app::Extent logical = device.logicalSize();
      const float width = static_cast<float>(logical.width);
      const float height = static_cast<float>(logical.height);
      const ViewCenter center = view.center.value_or(ViewCenter{width / 2.0f, height / 2.0f});

      ViewUniform uniform{};
      uniform.centerX = center.x;
      uniform.centerY = center.y;
      uniform.logicalWidth = width;
      uniform.logicalHeight = height;
      uniform.zoom = view.zoom;

      return uniform;
    }

    void setLetterbox(SDL_GPURenderPass* pass, const Device& device) {
      const app::Viewport area = app::letterbox(device.targetSize(), device.logicalSize());

      const SDL_GPUViewport viewport{area.x, area.y, area.width, area.height, 0.0f, 1.0f};
      const SDL_Rect scissor{static_cast<int>(area.x), static_cast<int>(area.y), static_cast<int>(area.width), static_cast<int>(area.height)};

      SDL_SetGPUViewport(pass, &viewport);
      SDL_SetGPUScissor(pass, &scissor);
    }
  }

  Renderer::Renderer(SDL_GPUDevice* gpu, SDL_GPUTextureFormat targetFormat)
    : gpu_(gpu) {
    spritePipeline_ = createPipeline(gpu, SpriteVertexSpirv, targetFormat);
    tilePipeline_ = createPipeline(gpu, TileVertexSpirv, targetFormat);

    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = SDL_GPU_FILTER_NEAREST;
    info.mag_filter = SDL_GPU_FILTER_NEAREST;
    info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_ = SDL_CreateGPUSampler(gpu, &info);

    if (spritePipeline_ == nullptr || tilePipeline_ == nullptr || sampler_ == nullptr) {
      release();
      fail("SDL GPU render2d pipelines");
    }
  }

  Renderer::~Renderer() {
    release();
  }

  void Renderer::release() noexcept {
    for (const auto& [key, buffer] : chunks_) {
      SDL_ReleaseGPUBuffer(gpu_, buffer);
    }

    for (const auto& [key, atlas] : atlases_) {
      releaseAtlas(atlas);
    }

    if (sprites_ != nullptr) {
      SDL_ReleaseGPUBuffer(gpu_, sprites_);
    }

    if (spriteTransfer_ != nullptr) {
      SDL_ReleaseGPUTransferBuffer(gpu_, spriteTransfer_);
    }

    if (chunkTransfer_ != nullptr) {
      SDL_ReleaseGPUTransferBuffer(gpu_, chunkTransfer_);
    }

    if (sampler_ != nullptr) {
      SDL_ReleaseGPUSampler(gpu_, sampler_);
    }

    if (spritePipeline_ != nullptr) {
      SDL_ReleaseGPUGraphicsPipeline(gpu_, spritePipeline_);
    }

    if (tilePipeline_ != nullptr) {
      SDL_ReleaseGPUGraphicsPipeline(gpu_, tilePipeline_);
    }
  }

  void Renderer::upload(ecs::Entity entity, std::span<const uint16_t, ChunkTiles> tiles) {
    const auto [found, added] = chunks_.try_emplace(entityKey(entity), nullptr);

    if (added) {
      found->second = createStorageBuffer(gpu_, ChunkBytes);
    }

    StagedChunk& staged = stagedChunks_.emplace_back();
    staged.buffer = found->second;
    std::copy(tiles.begin(), tiles.end(), staged.tiles.begin());
  }

  void Renderer::free(ecs::Entity entity) {
    const auto found = chunks_.find(entityKey(entity));
    if (found == chunks_.end()) {
      return;
    }

    SDL_ReleaseGPUBuffer(gpu_, found->second);
    chunks_.erase(found);
  }

  void Renderer::draw(Device& device, const DrawList& drawList, const View& view) {
    orderDraws(drawList);

    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(device.commandBuffer());
    syncAtlases(copy, drawList);
    flushChunks(copy);
    uploadSprites(copy, drawList);
    SDL_EndGPUCopyPass(copy);

    SDL_GPUColorTargetInfo color{};
    color.texture = device.target();
    color.load_op = SDL_GPU_LOADOP_LOAD;
    color.store_op = SDL_GPU_STOREOP_STORE;

    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(device.commandBuffer(), &color, 1, nullptr);
    setLetterbox(pass, device);
    drawLayers(device, pass, drawList, view);
    SDL_EndGPURenderPass(pass);
  }

  void Renderer::syncAtlases(SDL_GPUCopyPass* pass, const DrawList& drawList) {
    markListedAtlases(drawList);
    releaseUnlistedAtlases();

    for (const ExtractedAtlas& extracted : drawList.atlases) {
      const uint64_t key = handleKey(extracted.handle);
      const auto rejected = rejectedRevisions_.find(key);
      const bool known = atlases_.contains(key) || (rejected != rejectedRevisions_.end() && rejected->second == extracted.revision);

      if (!known && !extracted.pixels->empty()) {
        uploadAtlas(pass, extracted);
      }
    }
  }

  void Renderer::markListedAtlases(const DrawList& drawList) {
    for (const ExtractedAtlas& extracted : drawList.atlases) {
      const auto found = atlases_.find(handleKey(extracted.handle));

      if (found != atlases_.end() && found->second.revision == extracted.revision) {
        found->second.listed = true;
      }
    }
  }

  void Renderer::releaseUnlistedAtlases() {
    std::erase_if(atlases_, [&](auto& entry) {
      AtlasTexture& atlas = entry.second;

      if (atlas.listed) {
        atlas.listed = false;

        return false;
      }

      releaseAtlas(atlas);

      return true;
    });
  }

  void Renderer::uploadAtlas(SDL_GPUCopyPass* pass, const ExtractedAtlas& extracted) {
    const uint32_t rectangleCount = static_cast<uint32_t>(extracted.rectangles.size());
    // A buffer of size 0 is invalid, so an atlas with no rectangles keeps one that no index reaches.
    const uint32_t rectangleBytes = std::max(rectangleCount, 1u) * 4 * sizeof(float);
    const uint32_t pixelBytes = static_cast<uint32_t>(extracted.pixels->size());

    if (extracted.width > MaxAtlasSide || extracted.height > MaxAtlasSide) {
      SDL_LogError(SDL_LOG_CATEGORY_RENDER, "render2d: an atlas of %u x %u pixels is not drawn: the limit is %u a side", extracted.width, extracted.height, MaxAtlasSide);
      rejectedRevisions_[handleKey(extracted.handle)] = extracted.revision;

      return;
    }

    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = extracted.width;
    info.height = extracted.height;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;

    SDL_GPUTexture* texture = SDL_CreateGPUTexture(gpu_, &info);

    if (texture == nullptr) {
      SDL_LogError(SDL_LOG_CATEGORY_RENDER, "render2d: an atlas of %u x %u pixels is not drawn: %s", extracted.width, extracted.height, SDL_GetError());
      rejectedRevisions_[handleKey(extracted.handle)] = extracted.revision;

      return;
    }

    SDL_GPUBuffer* rectangles = createStorageBuffer(gpu_, rectangleBytes);
    atlases_.emplace(handleKey(extracted.handle), AtlasTexture{texture, rectangles, extracted.revision, extracted.width, extracted.height, rectangleCount});

    SDL_GPUTransferBuffer* transfer = createUploadBuffer(gpu_, rectangleBytes + pixelBytes);
    uint8_t* mapped = static_cast<uint8_t*>(map(gpu_, transfer, false));
    float* values = reinterpret_cast<float*>(mapped);

    for (const AtlasRectangle& rectangle : extracted.rectangles) {
      *values++ = static_cast<float>(rectangle.x);
      *values++ = static_cast<float>(rectangle.y);
      *values++ = static_cast<float>(rectangle.width);
      *values++ = static_cast<float>(rectangle.height);
    }

    std::memcpy(mapped + rectangleBytes, extracted.pixels->data(), pixelBytes);
    SDL_UnmapGPUTransferBuffer(gpu_, transfer);

    copyToBuffer(pass, transfer, 0, rectangles, rectangleBytes, false);

    SDL_GPUTextureTransferInfo source{};
    source.transfer_buffer = transfer;
    source.offset = rectangleBytes;

    SDL_GPUTextureRegion region{};
    region.texture = texture;
    region.w = extracted.width;
    region.h = extracted.height;
    region.d = 1;

    SDL_UploadToGPUTexture(pass, &source, &region, false);
    SDL_ReleaseGPUTransferBuffer(gpu_, transfer);
  }

  void Renderer::releaseAtlas(const AtlasTexture& atlas) noexcept {
    SDL_ReleaseGPUTexture(gpu_, atlas.texture);
    SDL_ReleaseGPUBuffer(gpu_, atlas.rectangles);
  }

  void Renderer::flushChunks(SDL_GPUCopyPass* pass) {
    if (stagedChunks_.empty()) {
      return;
    }

    const uint32_t count = static_cast<uint32_t>(stagedChunks_.size());

    if (count > chunkTransferCapacity_) {
      if (chunkTransfer_ != nullptr) {
        SDL_ReleaseGPUTransferBuffer(gpu_, chunkTransfer_);
        chunkTransfer_ = nullptr;
      }

      chunkTransferCapacity_ = std::max(count, chunkTransferCapacity_ * 2);
      chunkTransfer_ = createUploadBuffer(gpu_, chunkTransferCapacity_ * ChunkBytes);
    }

    uint8_t* mapped = static_cast<uint8_t*>(map(gpu_, chunkTransfer_, true));

    for (uint32_t index = 0; index < count; ++index) {
      std::memcpy(mapped + index * ChunkBytes, stagedChunks_[index].tiles.data(), ChunkBytes);
    }

    SDL_UnmapGPUTransferBuffer(gpu_, chunkTransfer_);

    for (uint32_t index = 0; index < count; ++index) {
      copyToBuffer(pass, chunkTransfer_, index * ChunkBytes, stagedChunks_[index].buffer, ChunkBytes, true);
    }

    stagedChunks_.clear();
  }

  void Renderer::uploadSprites(SDL_GPUCopyPass* pass, const DrawList& drawList) {
    const uint32_t count = static_cast<uint32_t>(drawList.sprites.size());
    if (count == 0) {
      return;
    }

    if (count > spriteCapacity_) {
      if (sprites_ != nullptr) {
        SDL_ReleaseGPUBuffer(gpu_, sprites_);
        SDL_ReleaseGPUTransferBuffer(gpu_, spriteTransfer_);
        sprites_ = nullptr;
        spriteTransfer_ = nullptr;
      }

      spriteCapacity_ = std::max(count, spriteCapacity_ * 2);
      sprites_ = createStorageBuffer(gpu_, spriteCapacity_ * sizeof(SpriteInstance));
      spriteTransfer_ = createUploadBuffer(gpu_, spriteCapacity_ * sizeof(SpriteInstance));
    }

    SpriteInstance* mapped = static_cast<SpriteInstance*>(map(gpu_, spriteTransfer_, true));

    for (uint32_t position = 0; position < count; ++position) {
      mapped[position] = drawList.sprites[spriteOrder_[position]].instance;
    }

    SDL_UnmapGPUTransferBuffer(gpu_, spriteTransfer_);
    copyToBuffer(pass, spriteTransfer_, 0, sprites_, count * sizeof(SpriteInstance), true);
  }

  void Renderer::orderDraws(const DrawList& drawList) {
    spriteOrder_.resize(drawList.sprites.size());
    std::iota(spriteOrder_.begin(), spriteOrder_.end(), 0u);

    const auto spriteBefore = [&](uint32_t left, uint32_t right) {
      const DrawnSprite& first = drawList.sprites[left];
      const DrawnSprite& second = drawList.sprites[right];

      return std::tuple(first.layer, handleKey(first.atlas), left) < std::tuple(second.layer, handleKey(second.atlas), right);
    };

    if (!std::is_sorted(spriteOrder_.begin(), spriteOrder_.end(), spriteBefore)) {
      std::sort(spriteOrder_.begin(), spriteOrder_.end(), spriteBefore);
    }

    chunkOrder_.resize(drawList.chunks.size());
    std::iota(chunkOrder_.begin(), chunkOrder_.end(), 0u);

    const auto chunkBefore = [&](uint32_t left, uint32_t right) {
      return std::tuple(drawList.chunks[left].layer, left) < std::tuple(drawList.chunks[right].layer, right);
    };

    if (!std::is_sorted(chunkOrder_.begin(), chunkOrder_.end(), chunkBefore)) {
      std::sort(chunkOrder_.begin(), chunkOrder_.end(), chunkBefore);
    }
  }

  void Renderer::drawLayers(Device& device, SDL_GPURenderPass* pass, const DrawList& drawList, const View& view) {
    size_t chunk = 0;
    size_t sprite = 0;

    while (chunk < chunkOrder_.size() || sprite < spriteOrder_.size()) {
      const bool chunkNext = sprite == spriteOrder_.size() || (chunk < chunkOrder_.size() && drawList.chunks[chunkOrder_[chunk]].layer <= drawList.sprites[spriteOrder_[sprite]].layer);

      if (chunkNext) {
        drawChunk(device, pass, drawList.chunks[chunkOrder_[chunk]], view);
        ++chunk;

        continue;
      }

      const DrawnSprite& first = drawList.sprites[spriteOrder_[sprite]];
      size_t end = sprite + 1;

      while (end < spriteOrder_.size() && drawList.sprites[spriteOrder_[end]].layer == first.layer && drawList.sprites[spriteOrder_[end]].atlas == first.atlas) {
        ++end;
      }

      drawSpriteRun(device, pass, first.atlas, view, static_cast<uint32_t>(sprite), static_cast<uint32_t>(end - sprite));
      sprite = end;
    }
  }

  void Renderer::drawChunk(Device& device, SDL_GPURenderPass* pass, const ExtractedChunk& chunk, const View& view) {
    const auto atlas = atlases_.find(handleKey(chunk.atlas));
    const auto tiles = chunks_.find(entityKey(chunk.entity));
    if (atlas == atlases_.end() || tiles == chunks_.end()) {
      return;
    }

    ViewUniform uniform = viewUniform(device, view);
    uniform.atlasWidth = static_cast<float>(atlas->second.width);
    uniform.atlasHeight = static_cast<float>(atlas->second.height);
    uniform.originX = chunk.originX;
    uniform.originY = chunk.originY;
    uniform.tileSize = chunk.tileSize;
    uniform.rectangleCount = atlas->second.rectangleCount;

    SDL_GPUBuffer* const buffers[] = {tiles->second, atlas->second.rectangles};
    const SDL_GPUTextureSamplerBinding texture{atlas->second.texture, sampler_};

    SDL_BindGPUGraphicsPipeline(pass, tilePipeline_);
    SDL_BindGPUVertexStorageBuffers(pass, 0, buffers, 2);
    SDL_BindGPUFragmentSamplers(pass, 0, &texture, 1);
    SDL_PushGPUVertexUniformData(device.commandBuffer(), 0, &uniform, sizeof(uniform));
    SDL_DrawGPUPrimitives(pass, VerticesPerQuad, ChunkTiles, 0, 0);
  }

  void Renderer::drawSpriteRun(Device& device, SDL_GPURenderPass* pass, assets::UntypedHandle handle, const View& view, uint32_t first, uint32_t count) {
    const auto atlas = atlases_.find(handleKey(handle));
    if (atlas == atlases_.end()) {
      return;
    }

    ViewUniform uniform = viewUniform(device, view);
    uniform.atlasWidth = static_cast<float>(atlas->second.width);
    uniform.atlasHeight = static_cast<float>(atlas->second.height);
    uniform.rectangleCount = atlas->second.rectangleCount;

    SDL_GPUBuffer* const buffers[] = {sprites_, atlas->second.rectangles};
    const SDL_GPUTextureSamplerBinding texture{atlas->second.texture, sampler_};

    SDL_BindGPUGraphicsPipeline(pass, spritePipeline_);
    SDL_BindGPUVertexStorageBuffers(pass, 0, buffers, 2);
    SDL_BindGPUFragmentSamplers(pass, 0, &texture, 1);
    SDL_PushGPUVertexUniformData(device.commandBuffer(), 0, &uniform, sizeof(uniform));
    SDL_DrawGPUPrimitives(pass, VerticesPerQuad, count, 0, first);
  }
}
