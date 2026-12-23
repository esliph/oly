#include "renderer.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_log.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>

#include "oly/render2d/device.hpp"
#include "sprite.frag.spv.h"
#include "sprite.vert.spv.h"
#include "tile.vert.spv.h"
#include "triangle.vert.spv.h"

namespace oly::render2d::detail {

  namespace {

    constexpr uint32_t VerticesPerQuad = 6;
    constexpr uint32_t ChunkBytes = ChunkTiles * sizeof(uint16_t);
    constexpr int32_t NoLayer = std::numeric_limits<int32_t>::max();
    constexpr uint8_t WhitePixel[] = {255, 255, 255, 255};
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

    SDL_GPUShader* createShader(SDL_GPUDevice* gpu, std::span<const unsigned char> code, SDL_GPUShaderStage stage, uint32_t storageBuffers) {
      const bool vertex = stage == SDL_GPU_SHADERSTAGE_VERTEX;

      SDL_GPUShaderCreateInfo info{};
      info.code = code.data();
      info.code_size = code.size();
      info.entrypoint = "main";
      info.format = SDL_GPU_SHADERFORMAT_SPIRV;
      info.stage = stage;
      info.num_samplers = vertex ? 0 : 1;
      info.num_storage_buffers = storageBuffers;
      info.num_uniform_buffers = vertex ? 1 : 0;

      return SDL_CreateGPUShader(gpu, &info);
    }

    struct PipelineDescription {
      std::span<const unsigned char> vertexCode;
      uint32_t storageBuffers = 2;
      SDL_GPUVertexInputState vertexInput{};
      Blend blend = Blend::Alpha;
    };

    SDL_GPUColorTargetBlendState blendState(Blend blend) {
      const bool additive = blend == Blend::Additive;

      SDL_GPUColorTargetBlendState state{};
      state.enable_blend = true;
      state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
      state.dst_color_blendfactor = additive ? SDL_GPU_BLENDFACTOR_ONE : SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
      state.color_blend_op = SDL_GPU_BLENDOP_ADD;
      state.src_alpha_blendfactor = additive ? SDL_GPU_BLENDFACTOR_ZERO : SDL_GPU_BLENDFACTOR_ONE;
      state.dst_alpha_blendfactor = additive ? SDL_GPU_BLENDFACTOR_ONE : SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
      state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

      return state;
    }

    SDL_GPUGraphicsPipeline* createPipeline(SDL_GPUDevice* gpu, const PipelineDescription& description, SDL_GPUTextureFormat targetFormat) {
      SDL_GPUShader* vertex = createShader(gpu, description.vertexCode, SDL_GPU_SHADERSTAGE_VERTEX, description.storageBuffers);
      SDL_GPUShader* fragment = createShader(gpu, SpriteFragmentSpirv, SDL_GPU_SHADERSTAGE_FRAGMENT, 0);
      SDL_GPUGraphicsPipeline* pipeline = nullptr;

      if (vertex != nullptr && fragment != nullptr) {
        SDL_GPUColorTargetDescription color{};
        color.format = targetFormat;
        color.blend_state = blendState(description.blend);

        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vertex;
        info.fragment_shader = fragment;
        info.vertex_input_state = description.vertexInput;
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

    SDL_GPUGraphicsPipeline* createTrianglePipeline(SDL_GPUDevice* gpu, Blend blend, SDL_GPUTextureFormat targetFormat) {
      const SDL_GPUVertexBufferDescription buffer{0, sizeof(Vertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
      const SDL_GPUVertexAttribute attributes[] = {
        {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(Vertex, x)},
        {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(Vertex, u)},
        {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(Vertex, color)},
      };
      const SDL_GPUVertexInputState vertexInput{&buffer, 1, attributes, 3};

      return createPipeline(gpu, {TriangleVertexSpirv, 0, vertexInput, blend}, targetFormat);
    }

    SDL_GPUSampler* createSampler(SDL_GPUDevice* gpu, SDL_GPUFilter filter) {
      SDL_GPUSamplerCreateInfo info{};
      info.min_filter = filter;
      info.mag_filter = filter;
      info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
      info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
      info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;

      return SDL_CreateGPUSampler(gpu, &info);
    }

    SDL_GPUTexture* createTexture(SDL_GPUDevice* gpu, uint32_t width, uint32_t height) {
      SDL_GPUTextureCreateInfo info{};
      info.type = SDL_GPU_TEXTURETYPE_2D;
      info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
      info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
      info.width = width;
      info.height = height;
      info.layer_count_or_depth = 1;
      info.num_levels = 1;
      info.sample_count = SDL_GPU_SAMPLECOUNT_1;

      return SDL_CreateGPUTexture(gpu, &info);
    }

    SDL_GPUBuffer* createBuffer(SDL_GPUDevice* gpu, uint32_t size, SDL_GPUBufferUsageFlags usage) {
      SDL_GPUBufferCreateInfo info{};
      info.usage = usage;
      info.size = size;

      SDL_GPUBuffer* buffer = SDL_CreateGPUBuffer(gpu, &info);

      if (buffer == nullptr) {
        fail("SDL GPU buffer");
      }

      return buffer;
    }

    SDL_GPUBuffer* createStorageBuffer(SDL_GPUDevice* gpu, uint32_t size) {
      return createBuffer(gpu, size, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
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

    // Submitted on its own, so the texture is ready before the first frame records a draw.
    bool uploadWhitePixel(SDL_GPUDevice* gpu, SDL_GPUTexture* texture) {
      SDL_GPUTransferBuffer* transfer = createUploadBuffer(gpu, sizeof(WhitePixel));

      std::memcpy(map(gpu, transfer, false), WhitePixel, sizeof(WhitePixel));
      SDL_UnmapGPUTransferBuffer(gpu, transfer);

      SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(gpu);
      bool submitted = false;

      if (commands != nullptr) {
        SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);

        SDL_GPUTextureTransferInfo source{};
        source.transfer_buffer = transfer;

        SDL_GPUTextureRegion region{};
        region.texture = texture;
        region.w = 1;
        region.h = 1;
        region.d = 1;

        SDL_UploadToGPUTexture(pass, &source, &region, false);
        SDL_EndGPUCopyPass(pass);
        submitted = SDL_SubmitGPUCommandBuffer(commands);
      }

      SDL_ReleaseGPUTransferBuffer(gpu, transfer);

      return submitted;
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
    spritePipeline_ = createPipeline(gpu, {SpriteVertexSpirv}, targetFormat);
    tilePipeline_ = createPipeline(gpu, {TileVertexSpirv}, targetFormat);
    alphaTrianglePipeline_ = createTrianglePipeline(gpu, Blend::Alpha, targetFormat);
    additiveTrianglePipeline_ = createTrianglePipeline(gpu, Blend::Additive, targetFormat);
    nearestSampler_ = createSampler(gpu, SDL_GPU_FILTER_NEAREST);
    linearSampler_ = createSampler(gpu, SDL_GPU_FILTER_LINEAR);
    whiteTexture_ = createTexture(gpu, 1, 1);

    const bool hasPipelines = spritePipeline_ != nullptr && tilePipeline_ != nullptr && alphaTrianglePipeline_ != nullptr && additiveTrianglePipeline_ != nullptr;
    const bool hasSampledResources = nearestSampler_ != nullptr && linearSampler_ != nullptr && whiteTexture_ != nullptr;
    const bool isComplete = hasPipelines && hasSampledResources && uploadWhitePixel(gpu, whiteTexture_);

    if (!isComplete) {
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

    releaseStream(sprites_);
    releaseStream(vertices_);
    releaseStream(indices_);

    if (chunkTransfer_ != nullptr) {
      SDL_ReleaseGPUTransferBuffer(gpu_, chunkTransfer_);
    }

    for (SDL_GPUSampler* sampler : {nearestSampler_, linearSampler_}) {
      if (sampler != nullptr) {
        SDL_ReleaseGPUSampler(gpu_, sampler);
      }
    }

    if (whiteTexture_ != nullptr) {
      SDL_ReleaseGPUTexture(gpu_, whiteTexture_);
    }

    for (SDL_GPUGraphicsPipeline* pipeline : {spritePipeline_, tilePipeline_, alphaTrianglePipeline_, additiveTrianglePipeline_}) {
      if (pipeline != nullptr) {
        SDL_ReleaseGPUGraphicsPipeline(gpu_, pipeline);
      }
    }
  }

  void Renderer::releaseStream(StreamBuffer& stream) noexcept {
    if (stream.buffer != nullptr) {
      SDL_ReleaseGPUBuffer(gpu_, stream.buffer);
    }

    if (stream.transfer != nullptr) {
      SDL_ReleaseGPUTransferBuffer(gpu_, stream.transfer);
    }

    stream.buffer = nullptr;
    stream.transfer = nullptr;
  }

  void* Renderer::mapStream(StreamBuffer& stream, uint32_t count, uint32_t elementBytes, SDL_GPUBufferUsageFlags usage) {
    if (count > stream.capacity) {
      releaseStream(stream);

      stream.capacity = std::max(count, stream.capacity * 2);
      stream.buffer = createBuffer(gpu_, stream.capacity * elementBytes, usage);
      stream.transfer = createUploadBuffer(gpu_, stream.capacity * elementBytes);
    }

    return map(gpu_, stream.transfer, true);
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

  void Renderer::draw(Device& device, const DrawList& drawList, const TriangleList& triangles, const View& view) {
    orderSprites(drawList, spriteOrder_);
    orderChunks(drawList, chunkOrder_);
    orderBatches(triangles, batchOrder_);

    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(device.commandBuffer());

    syncAtlases(copy, drawList);
    flushChunks(copy);
    uploadSprites(copy, drawList);
    uploadTriangles(copy, triangles);
    SDL_EndGPUCopyPass(copy);

    SDL_GPUColorTargetInfo color{};
    color.texture = device.target();
    color.load_op = SDL_GPU_LOADOP_LOAD;
    color.store_op = SDL_GPU_STOREOP_STORE;

    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(device.commandBuffer(), &color, 1, nullptr);

    setLetterbox(pass, device);
    drawLayers(device, pass, drawList, triangles, view);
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

    SDL_GPUTexture* texture = createTexture(gpu_, extracted.width, extracted.height);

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

    SpriteInstance* mapped = static_cast<SpriteInstance*>(mapStream(sprites_, count, sizeof(SpriteInstance), SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ));

    for (uint32_t position = 0; position < count; ++position) {
      mapped[position] = drawList.sprites[spriteOrder_.indices[position]];
    }

    SDL_UnmapGPUTransferBuffer(gpu_, sprites_.transfer);
    copyToBuffer(pass, sprites_.transfer, 0, sprites_.buffer, count * sizeof(SpriteInstance), true);
  }

  void Renderer::uploadTriangles(SDL_GPUCopyPass* pass, const TriangleList& triangles) {
    if (triangles.vertices.empty() || triangles.indices.empty()) {
      return;
    }

    const uint32_t vertexBytes = static_cast<uint32_t>(triangles.vertices.size() * sizeof(Vertex));
    const uint32_t indexBytes = static_cast<uint32_t>(triangles.indices.size() * sizeof(uint32_t));

    std::memcpy(mapStream(vertices_, static_cast<uint32_t>(triangles.vertices.size()), sizeof(Vertex), SDL_GPU_BUFFERUSAGE_VERTEX), triangles.vertices.data(), vertexBytes);
    SDL_UnmapGPUTransferBuffer(gpu_, vertices_.transfer);
    copyToBuffer(pass, vertices_.transfer, 0, vertices_.buffer, vertexBytes, true);

    std::memcpy(mapStream(indices_, static_cast<uint32_t>(triangles.indices.size()), sizeof(uint32_t), SDL_GPU_BUFFERUSAGE_INDEX), triangles.indices.data(), indexBytes);
    SDL_UnmapGPUTransferBuffer(gpu_, indices_.transfer);
    copyToBuffer(pass, indices_.transfer, 0, indices_.buffer, indexBytes, true);
  }

  // One merge by layer of the three sources; inside a layer the chunks go first, then the sprites, then the batches.
  void Renderer::drawLayers(Device& device, SDL_GPURenderPass* pass, const DrawList& drawList, const TriangleList& triangles, const View& view) {
    size_t chunk = 0;
    size_t sprite = 0;
    size_t batch = 0;

    while (chunk < chunkOrder_.indices.size() || sprite < spriteOrder_.indices.size() || batch < batchOrder_.indices.size()) {
      const int32_t chunkLayer = chunk < chunkOrder_.indices.size() ? drawList.chunks[chunkOrder_.indices[chunk]].layer : NoLayer;
      const int32_t spriteLayer = sprite < spriteOrder_.indices.size() ? drawList.spriteKeys[spriteOrder_.indices[sprite]].layer : NoLayer;
      const int32_t batchLayer = batch < batchOrder_.indices.size() ? triangles.batches[batchOrder_.indices[batch]].layer : NoLayer;

      if (chunkLayer <= spriteLayer && chunkLayer <= batchLayer) {
        drawChunk(device, pass, drawList.chunks[chunkOrder_.indices[chunk]], view);
        ++chunk;

        continue;
      }

      if (batchLayer < spriteLayer) {
        drawBatch(device, pass, triangles.batches[batchOrder_.indices[batch]], view);
        ++batch;

        continue;
      }

      const SpriteKey& first = drawList.spriteKeys[spriteOrder_.indices[sprite]];
      size_t end = sprite + 1;

      while (end < spriteOrder_.indices.size() && drawList.spriteKeys[spriteOrder_.indices[end]].layer == first.layer && drawList.spriteKeys[spriteOrder_.indices[end]].atlas == first.atlas) {
        ++end;
      }

      drawSpriteRun(device, pass, first.atlas, view, static_cast<uint32_t>(sprite), static_cast<uint32_t>(end - sprite));
      sprite = end;
    }
  }

  void Renderer::drawBatch(Device& device, SDL_GPURenderPass* pass, const TriangleBatch& batch, const View& view) {
    if (batch.indexCount == 0) {
      return;
    }

    SDL_GPUTexture* texture = whiteTexture_;
    uint32_t width = 1;
    uint32_t height = 1;

    if (!batch.atlas.isNull()) {
      const auto atlas = atlases_.find(handleKey(batch.atlas.untyped));

      if (atlas == atlases_.end()) {
        return;
      }

      texture = atlas->second.texture;
      width = atlas->second.width;
      height = atlas->second.height;
    }

    const View& space = batch.space == Space::World ? view : View{};
    ViewUniform uniform = viewUniform(device, space);
    uniform.atlasWidth = static_cast<float>(width);
    uniform.atlasHeight = static_cast<float>(height);

    const SDL_GPUBufferBinding vertices{vertices_.buffer, 0};
    const SDL_GPUBufferBinding indices{indices_.buffer, 0};
    const SDL_GPUTextureSamplerBinding sampled{texture, batch.sampling == Sampling::Nearest ? nearestSampler_ : linearSampler_};

    SDL_BindGPUGraphicsPipeline(pass, batch.blend == Blend::Alpha ? alphaTrianglePipeline_ : additiveTrianglePipeline_);
    SDL_BindGPUVertexBuffers(pass, 0, &vertices, 1);
    SDL_BindGPUIndexBuffer(pass, &indices, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    SDL_BindGPUFragmentSamplers(pass, 0, &sampled, 1);
    SDL_PushGPUVertexUniformData(device.commandBuffer(), 0, &uniform, sizeof(uniform));
    SDL_DrawGPUIndexedPrimitives(pass, batch.indexCount, 1, batch.firstIndex, 0, 0);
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
    const SDL_GPUTextureSamplerBinding texture{atlas->second.texture, nearestSampler_};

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

    SDL_GPUBuffer* const buffers[] = {sprites_.buffer, atlas->second.rectangles};
    const SDL_GPUTextureSamplerBinding texture{atlas->second.texture, nearestSampler_};

    SDL_BindGPUGraphicsPipeline(pass, spritePipeline_);
    SDL_BindGPUVertexStorageBuffers(pass, 0, buffers, 2);
    SDL_BindGPUFragmentSamplers(pass, 0, &texture, 1);
    SDL_PushGPUVertexUniformData(device.commandBuffer(), 0, &uniform, sizeof(uniform));
    SDL_DrawGPUPrimitives(pass, VerticesPerQuad, count, 0, first);
  }

}
