#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>
#include <vector>

#include "oly/core/identity.hpp"
#include "oly/core/stable_id.hpp"
#include "oly/core/type_name.hpp"

namespace oly::ecs {

  using ResourceId = uint32_t;

  struct ResourceInfo {
    std::string_view name; // the qualified name for a schema resource, the C++ name otherwise
    core::StableId stableId; // NoStableId outside the schema
    uint32_t size;
    uint32_t alignment;
    bool trivial; // trivially copyable and destructible: only these are restored from bytes
  };

  // `id` must be less than registeredResourceCount() (not checked). The reference stays valid until the end of the
  // process.
  const ResourceInfo& resourceInfo(ResourceId id);
  std::string_view resourceName(ResourceId id);
  uint32_t registeredResourceCount() noexcept;

  // The ResourceId of a registered resource with that stable id. A schema resource registers on its first resourceId<T>().
  std::optional<ResourceId> findResourceId(core::StableId stableId) noexcept;

  namespace detail {

    ResourceId registerResource(const ResourceInfo& info, std::string_view cppName);

    template <class U>
    ResourceInfo makeResourceInfo() {
      ResourceInfo info{};
      info.name = core::typeName<U>();
      info.stableId = core::NoStableId;
      info.size = static_cast<uint32_t>(sizeof(U));
      info.alignment = static_cast<uint32_t>(alignof(U));
      info.trivial = std::is_trivially_copyable_v<U> && std::is_trivially_destructible_v<U>;

      if constexpr (core::HasIdentity<U>) {
        info.name = core::Identity<U>::qualifiedName;
        info.stableId = core::stableIdOf(info.name);
      }

      return info;
    }

    // The static lives in U (already without cvref) so that resourceId<const A&> and resourceId<A> share the ID.
    template <class U>
    ResourceId resourceIdOf() {
      static const ResourceId id = registerResource(makeResourceInfo<U>(), core::typeName<U>());
      return id;
    }

    struct ResourceSlot {
      void* object = nullptr;
      void (*destroy)(void* object) noexcept = nullptr;
    };

    // Owns one object per ResourceId. The objects never move; the destructor destroys them in reverse insertion order.
    class ResourceStore {
     private:
      std::vector<ResourceSlot> slots_;
      std::vector<ResourceId> insertionOrder_;

     public:
      ResourceStore() = default;
      ResourceStore(const ResourceStore&) = delete;
      ResourceStore& operator=(const ResourceStore&) = delete;
      ~ResourceStore();

      void* find(ResourceId id) const noexcept {
        return id < slots_.size() ? slots_[id].object : nullptr;
      }

      // Takes ownership only when it returns true. When `id` already has an object it keeps that one and returns false, and
      // when it throws, the caller still owns `object`.
      [[nodiscard]] bool adopt(ResourceId id, void* object, void (*destroy)(void* object) noexcept);

      const std::vector<ResourceSlot>& slots() const noexcept {
        return slots_;
      }

      const std::vector<ResourceId>& insertionOrder() const noexcept {
        return insertionOrder_;
      }
    };

  }

  // Dense ID, assigned on the first call for each type: it depends on the order of those calls,
  // so it is not suitable for persisting. Ignores const, volatile and reference.
  template <class T>
  ResourceId resourceId() {
    return detail::resourceIdOf<std::remove_cvref_t<T>>();
  }

}
