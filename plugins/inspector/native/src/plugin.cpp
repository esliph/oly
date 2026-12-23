#include "oly/inspector/plugin.hpp"

#include <algorithm>
#include <cstring>
#include <ranges>
#include <span>
#include <utility>

#include "oly/app/engine.hpp"
#include "oly/ecs/component.hpp"
#include "oly/ecs/resource.hpp"
#include "oly/ecs/snapshot.hpp"
#include "oly/ecs/world.hpp"
#include "path.hpp"
#include "text.hpp"

namespace oly::inspector {

  namespace {

    constexpr size_t LargestScalarBytes = 8;

    const core::TypeDescriptor* findByName(std::span<const core::TypeDescriptor> table, std::string_view qualifiedName, bool resource) {
      for (const core::TypeDescriptor& descriptor : table) {
        const bool isResource = descriptor.kind == core::DescriptorKind::Resource;
        const bool isComponent = descriptor.kind == core::DescriptorKind::Component || descriptor.kind == core::DescriptorKind::Tag;
        const bool isWantedKind = resource ? isResource : isComponent;

        if (descriptor.qualifiedName == qualifiedName && isWantedKind) {
          return &descriptor;
        }
      }

      return nullptr;
    }

    void appendFields(const app::Engine& engine, std::vector<FieldRow>& rows, const std::string& path, uint32_t depth, const core::TypeDescriptor& owner, const std::byte* base);

    void appendElement(const app::Engine& engine, std::vector<FieldRow>& rows, const std::string& path, uint32_t depth, const core::FieldDescriptor& field, const core::TypeDescriptor* valueType, const std::byte* at) {
      if (field.type == core::FieldType::Struct) {
        rows.push_back({path, depth, RowKind::Struct, field.type, valueType, {}, false});
        appendFields(engine, rows, path, depth + 1, *valueType, at);

        return;
      }

      std::string text = formatValue(at, field.type, valueType, engine.assets());
      const bool writable = field.type != core::FieldType::Entity && field.type != core::FieldType::Handle;

      rows.push_back({path, depth, RowKind::Value, field.type, valueType, std::move(text), writable});
    }

    void appendFields(const app::Engine& engine, std::vector<FieldRow>& rows, const std::string& path, uint32_t depth, const core::TypeDescriptor& owner, const std::byte* base) {
      for (const core::FieldDescriptor& field : owner.fields) {
        const core::TypeDescriptor* valueType = field.typeId == core::NoStableId ? nullptr : core::findTypeDescriptor(engine.reflection(), field.typeId);

        if (!isInspectable(field.type, valueType)) {
          continue;
        }

        const std::string fieldPath = path + "." + std::string(field.name);
        const std::byte* at = base + field.offset;

        if (field.arrayLength == 0) {
          appendElement(engine, rows, fieldPath, depth, field, valueType, at);
          continue;
        }

        rows.push_back({fieldPath, depth, RowKind::Array, field.type, valueType, {}, false});

        const uint32_t stride = elementSize(field.type, valueType);

        for (uint32_t index = 0; index < field.arrayLength; ++index) {
          const std::string elementPath = fieldPath + "[" + std::to_string(index) + "]";

          appendElement(engine, rows, elementPath, depth + 1, field, valueType, at + index * stride);
        }
      }
    }

    void appendType(const app::Engine& engine, std::vector<FieldRow>& rows, const core::TypeDescriptor& descriptor, const std::byte* base) {
      const std::string path(descriptor.qualifiedName);

      rows.push_back({path, 0, RowKind::Type, core::FieldType::Struct, &descriptor, {}, false});
      appendFields(engine, rows, path, 1, descriptor, base);
    }

    WriteError writeField(std::span<const core::TypeDescriptor> table, const core::TypeDescriptor& descriptor, std::byte* object, std::string_view fieldPath, std::string_view text) {
      const std::optional<ResolvedField> field = resolve(table, descriptor, fieldPath);

      if (!field) {
        return WriteError::UnknownPath;
      }

      const uint32_t size = elementSize(field->type, field->valueType);
      std::byte value[LargestScalarBytes];
      const WriteError error = parseValue(text, field->type, field->valueType, std::span<std::byte>(value, size));

      if (error != WriteError::None) {
        return error;
      }

      std::memcpy(object + field->offset, value, size);

      return WriteError::None;
    }

    std::string_view componentName(ecs::ComponentId component) {
      return ecs::typeInfo(component).name;
    }

    bool sameComponents(const ecs::ArchetypeImage& archetype, const std::vector<std::string_view>& components) {
      return std::ranges::equal(archetype.signature, components, {}, componentName);
    }

    std::pair<std::string_view, std::string_view> splitPath(std::string_view path) {
      const size_t end = path.find_first_of(".[");

      if (end == std::string_view::npos) {
        return {path, {}};
      }

      return {path.substr(0, end), path.substr(end)};
    }

  }

  void Plugin::install(app::Engine& engine) {
    engine_ = &engine;
  }

  Listing Plugin::list() const {
    const ecs::WorldImage image = engine_->world().image();

    Listing listing;
    listing.archetypes.reserve(image.archetypes.size());

    for (const ecs::ArchetypeImage& archetype : image.archetypes) {
      std::vector<std::string_view> components = archetype.signature | std::views::transform(componentName) | std::ranges::to<std::vector>();

      listing.archetypes.push_back({archetype.id, std::move(components), static_cast<uint32_t>(archetype.entities.size())});
    }

    for (const ecs::ResourceId resource : engine_->world().insertedResources()) {
      const core::StableId stableId = ecs::resourceInfo(resource).stableId;
      const core::TypeDescriptor* descriptor = stableId == core::NoStableId ? nullptr : core::findTypeDescriptor(engine_->reflection(), stableId);

      if (descriptor != nullptr && descriptor->kind == core::DescriptorKind::Resource) {
        listing.resources.push_back(descriptor);
      }
    }

    return listing;
  }

  Page Plugin::page(const ArchetypeSummary& archetype, uint32_t first, uint32_t count) const {
    const ecs::WorldImage image = engine_->world().image();
    const auto found = std::ranges::find(image.archetypes, archetype.id, &ecs::ArchetypeImage::id);

    if (found == image.archetypes.end() || !sameComponents(*found, archetype.components)) {
      return {{}, true};
    }

    if (first >= found->entities.size()) {
      return {{}, false};
    }

    const std::span<const ecs::Entity> entities = found->entities.subspan(first);
    const size_t pageSize = std::min<size_t>(count, entities.size());

    return {std::vector<ecs::Entity>(entities.begin(), entities.begin() + pageSize), false};
  }

  std::vector<FieldRow> Plugin::componentRows(ecs::Entity entity) const {
    ecs::World& world = engine_->world();
    std::vector<FieldRow> rows;

    if (!world.isAlive(entity)) {
      return rows;
    }

    for (ecs::ComponentId component = 0; component < ecs::registeredTypeCount(); ++component) {
      const core::StableId stableId = ecs::typeInfo(component).stableId;

      if (stableId == core::NoStableId || !world.hasById(entity, component)) {
        continue;
      }

      const core::TypeDescriptor* descriptor = core::findTypeDescriptor(engine_->reflection(), stableId);

      if (descriptor != nullptr) {
        const void* object = std::as_const(world).tryGetById(entity, component);

        appendType(*engine_, rows, *descriptor, static_cast<const std::byte*>(object));
      }
    }

    return rows;
  }

  std::vector<FieldRow> Plugin::resourceRows() const {
    ecs::World& world = engine_->world();
    std::vector<FieldRow> rows;

    for (const ecs::ResourceId resource : world.insertedResources()) {
      const core::StableId stableId = ecs::resourceInfo(resource).stableId;
      const core::TypeDescriptor* descriptor = stableId == core::NoStableId ? nullptr : core::findTypeDescriptor(engine_->reflection(), stableId);

      if (descriptor != nullptr && descriptor->kind == core::DescriptorKind::Resource) {
        appendType(*engine_, rows, *descriptor, static_cast<const std::byte*>(world.tryResourceById(resource)));
      }
    }

    return rows;
  }

  WriteError Plugin::write(ecs::Entity entity, std::string_view path, std::string_view text) {
    ecs::World& world = engine_->world();

    if (!world.isAlive(entity)) {
      return WriteError::DeadEntity;
    }

    const auto [typeName, fieldPath] = splitPath(path);
    const core::TypeDescriptor* descriptor = findByName(engine_->reflection(), typeName, false);

    const std::optional<ecs::ComponentId> component = descriptor == nullptr ? std::nullopt : ecs::findComponentId(descriptor->stableId);
    void* object = component ? world.tryGetById(entity, *component) : nullptr;

    if (object == nullptr) {
      return WriteError::UnknownPath;
    }

    return writeField(engine_->reflection(), *descriptor, static_cast<std::byte*>(object), fieldPath, text);
  }

  WriteError Plugin::writeResource(std::string_view path, std::string_view text) {
    const auto [typeName, fieldPath] = splitPath(path);
    const core::TypeDescriptor* descriptor = findByName(engine_->reflection(), typeName, true);

    const std::optional<ecs::ResourceId> resource = descriptor == nullptr ? std::nullopt : ecs::findResourceId(descriptor->stableId);
    void* object = resource ? engine_->world().tryResourceById(*resource) : nullptr;

    if (object == nullptr) {
      return WriteError::UnknownPath;
    }

    return writeField(engine_->reflection(), *descriptor, static_cast<std::byte*>(object), fieldPath, text);
  }

}
