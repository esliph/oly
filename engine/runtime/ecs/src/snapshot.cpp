#include <algorithm>
#include <cstring>
#include <new>
#include <set>

#include "oly/ecs/world.hpp"

namespace oly::ecs {
  namespace {
    // Over-aligned enough for any schema resource, and the same on delete: a resource slot frees with a function that
    // takes only the pointer.
    constexpr size_t RestoredResourceAlignment = 64;

    void destroyRestoredResource(void* object) noexcept {
      ::operator delete(object, std::align_val_t{RestoredResourceAlignment});
    }

    // Everything restore reads from the image is checked before the first write.
    void validateImage([[maybe_unused]] const WorldImage& image) {
#if OLY_ENABLE_ASSERTS
      const size_t slots = image.generations.size();
      OLY_ASSERT(!image.archetypes.empty() && image.archetypes[0].signature.empty(), "restore: the first archetype of the image is not the empty one");
      OLY_ASSERT(image.archetypes[0].id == 0, "restore: the first archetype of the image has id={}, expected id 0", image.archetypes[0].id);

      std::vector<uint8_t> placed(slots, 0);
      std::set<std::vector<ComponentId>> seen;

      uint32_t previousId = 0;

      for (const ArchetypeImage& archetype : image.archetypes) {
        OLY_ASSERT(&archetype == image.archetypes.data() || archetype.id > previousId, "restore: the archetype ids of the image are not ascending (id={} after id={})", archetype.id, previousId);
        OLY_ASSERT(archetype.id < image.archetypeSlots, "restore: archetype id={} is not below archetypeSlots={}", archetype.id, image.archetypeSlots);
        previousId = archetype.id;
        OLY_ASSERT(!archetype.entities.empty() || archetype.emptySince <= image.collections, "restore: archetype id={} has emptySince={} above collections={}", archetype.id, archetype.emptySince, image.collections);

        OLY_ASSERT(std::is_sorted(archetype.signature.begin(), archetype.signature.end()) && std::adjacent_find(archetype.signature.begin(), archetype.signature.end()) == archetype.signature.end(),
                   "restore: a signature of the image is not sorted and unique");
        OLY_ASSERT(seen.insert(archetype.signature).second, "restore: two archetypes of the image have the same signature");

        std::vector<ComponentId> dataComponents;

        for (const ComponentId component : archetype.signature) {
          OLY_ASSERT(component < registeredTypeCount(), "restore: component id={} is not registered", component);
          const TypeInfo& info = typeInfo(component);
          OLY_ASSERT(info.trivial, "restore: component={} is not trivially copyable", info.name);

          if (!info.tag) {
            dataComponents.push_back(component);
          }
        }

        OLY_ASSERT(archetype.columns.size() == dataComponents.size(), "restore: an archetype of the image has {} columns for {} data components", archetype.columns.size(), dataComponents.size());

        for (size_t column = 0; column < dataComponents.size(); ++column) {
          OLY_ASSERT(archetype.columns[column].component == dataComponents[column], "restore: column {} of an archetype of the image is component id={}, expected {}", column, archetype.columns[column].component, dataComponents[column]);
          OLY_ASSERT(archetype.entities.empty() || archetype.columns[column].data != nullptr, "restore: a column of the image has rows and no data");
        }

        for (const Entity entity : archetype.entities) {
          OLY_ASSERT(entity.index < slots && image.generations[entity.index] == entity.generation && entity.generation != UINT32_MAX, "restore: e={}:{} does not match the generations of the image", entity.index, entity.generation);
          OLY_ASSERT(placed[entity.index] == 0, "restore: e={}:{} is in two rows of the image", entity.index, entity.generation);
          placed[entity.index] = 1;
        }
      }

      for (const uint32_t slot : image.freeList) {
        OLY_ASSERT(slot < slots && placed[slot] == 0 && image.generations[slot] != UINT32_MAX, "restore: free slot={} is not free in the image", slot);
        placed[slot] = 2;
      }

      for (size_t slot = 0; slot < slots; ++slot) {
        OLY_ASSERT(placed[slot] != 0 || image.generations[slot] == UINT32_MAX, "restore: slot={} is neither alive, free nor retired in the image", slot);
      }
#endif
    }
  }

  WorldImage World::image() const {
    OLY_ASSERT(iterationDepth() == 0, "image: called during iteration={}", iterationDepth());

    WorldImage result;
    result.generations.resize(store_.slotCount());

    for (uint32_t slot = 0; slot < store_.slotCount(); ++slot) {
      result.generations[slot] = store_.record(slot).generation;
    }

    result.freeList = store_.freeList();
    result.archetypeSlots = static_cast<uint32_t>(archetypes_.size());
    result.collections = collections_;

#if OLY_ENABLE_ASSERTS
    std::vector<uint8_t> isFree(store_.slotCount(), 0);

    for (const uint32_t slot : store_.freeList()) {
      isFree[slot] = 1;
    }

    for (uint32_t slot = 0; slot < store_.slotCount(); ++slot) {
      const detail::EntityRecord& record = store_.record(slot);
      OLY_ASSERT(record.archetype != nullptr || isFree[slot] != 0 || record.generation == UINT32_MAX, "image: e={}:{} is reserved, flush the command buffer first", slot, record.generation);
    }
#endif

    result.archetypes.reserve(archetypes_.size());

    for (const auto& owned : archetypes_) {
      if (!owned) {
        continue;
      }

      ArchetypeImage archetype;
      archetype.id = owned->id;
      archetype.emptySince = owned->emptySince;
      archetype.signature = owned->signature;
      archetype.entities = owned->table.entities();

      for (uint16_t column = 0; column < owned->table.columnCount(); ++column) {
        archetype.columns.push_back(ColumnImage{owned->table.columnTypes()[column], owned->table.column(column).data});
      }

      result.archetypes.push_back(std::move(archetype));
    }

    return result;
  }

  void World::restore(const WorldImage& image) {
    OLY_ASSERT(iterationDepth() == 0, "restore: called during iteration={}", iterationDepth());
    OLY_ASSERT(store_.slotCount() == 0, "restore: the World already held an entity (slotCount={})", store_.slotCount());
    OLY_ASSERT(archetypes_.size() == 1, "restore: the World already has {} archetypes, only the empty one is allowed", archetypes_.size());
    validateImage(image);

    store_.reset(image.generations, image.freeList);
    collections_ = image.collections;
    archetypes_.resize(image.archetypeSlots);

    for (size_t index = 0; index < image.archetypes.size(); ++index) {
      const ArchetypeImage& source = image.archetypes[index];
      detail::Archetype* archetype = index == 0 ? &root() : createArchetype(source.id, detail::Signature(source.signature.begin(), source.signature.end()));

      if (index != 0 && source.entities.empty()) {
        archetype->emptySince = source.emptySince;
      }

      std::vector<const std::byte*> blocks;
      blocks.reserve(source.columns.size());

      for (const ColumnImage& column : source.columns) {
        blocks.push_back(column.data);
      }

      archetype->table.appendBlock(source.entities, blocks, changeTick_);

      for (uint32_t row = 0; row < source.entities.size(); ++row) {
        detail::EntityRecord& record = store_.record(source.entities[row].index);
        record.archetype = archetype;
        record.row = row;
      }
    }

    freeIds_.clear();

    for (size_t id = archetypes_.size(); id > 0; --id) {
      if (!archetypes_[id - 1]) {
        freeIds_.push_back(static_cast<detail::ArchetypeId>(id - 1));
      }
    }
  }

  void World::restoreResource(ResourceId id, std::span<const std::byte> bytes) {
    OLY_ASSERT(id < registeredResourceCount(), "restoreResource: resource id={} is not registered", id);

    const ResourceInfo& info = resourceInfo(id);
    OLY_ASSERT(info.stableId != core::NoStableId, "restoreResource: resource={} has no stable id", info.name);
    OLY_ASSERT(info.trivial, "restoreResource: resource={} is not trivially copyable", info.name);
    OLY_ASSERT(bytes.size() == info.size, "restoreResource: resource={} expects {} bytes, got {}", info.name, info.size, bytes.size());
    OLY_ASSERT(info.alignment <= RestoredResourceAlignment, "restoreResource: resource={} has alignment {}, above {}", info.name, info.alignment, RestoredResourceAlignment);

    if (void* existing = resources_.find(id)) {
      std::memcpy(existing, bytes.data(), info.size);
      return;
    }

    void* object = ::operator new(info.size, std::align_val_t{RestoredResourceAlignment});
    std::memcpy(object, bytes.data(), info.size);

    if (!resources_.adopt(id, object, destroyRestoredResource)) {
      destroyRestoredResource(object);
    }
  }
}
