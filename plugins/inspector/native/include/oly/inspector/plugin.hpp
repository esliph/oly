#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "oly/app/plugin.hpp"
#include "oly/core/reflection.hpp"
#include "oly/ecs/entity.hpp"

namespace oly::inspector {
  enum class WriteError : uint8_t { None,
                                    UnknownPath,
                                    DeadEntity,
                                    DoesNotFit,
                                    UnknownEnumValue,
                                    EntityFieldIsReadOnly };

  enum class RowKind : uint8_t { Type,
                                 Struct,
                                 Array,
                                 Value };

  struct ArchetypeSummary {
    uint32_t id;
    std::vector<std::string_view> components;
    uint32_t rowCount;
  };

  struct Listing {
    std::vector<ArchetypeSummary> archetypes;
    std::vector<const core::TypeDescriptor*> resources;
  };

  struct Page {
    std::vector<ecs::Entity> entities;
    bool stale; // the archetype was removed or its id reused since list(): list again
  };

  struct FieldRow {
    std::string path;
    uint32_t depth;
    RowKind kind;
    core::FieldType type;
    const core::TypeDescriptor* valueType; // the struct or enum descriptor, or a handle's asset descriptor; null otherwise
    std::string text;
    bool writable;
  };

  // Reads and writes the reflected types of the World by path, such as game::Inventory.slots[3].count. Native only. A
  // component or resource whose type the game's reflection table does not hold is not reachable. Installing it registers
  // nothing, so a run with it is the same as a run without it.
  class Plugin final : public app::Plugin {
   private:
    app::Engine* engine_ = nullptr;

   public:
    void install(app::Engine& engine) override;

    // Takes one World::image(): the cost grows with the number of entities.
    Listing list() const;
    // Up to `count` entities of the archetype `archetype` names, from row `first`. Takes one World::image().
    Page page(const ArchetypeSummary& archetype, uint32_t first, uint32_t count) const;
    // Empty for a dead entity.
    std::vector<FieldRow> componentRows(ecs::Entity entity) const;
    std::vector<FieldRow> resourceRows() const;

    // A refused write changes nothing. The text is the one a Value row shows: an integer in decimal, a float as its
    // shortest round trip, an enum as its value name. A field of type entity or handle is never writable.
    WriteError write(ecs::Entity entity, std::string_view path, std::string_view text);
    WriteError writeResource(std::string_view path, std::string_view text);
  };
}
