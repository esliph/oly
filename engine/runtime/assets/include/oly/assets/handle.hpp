#pragma once

#include <cstdint>
#include <type_traits>

namespace oly::assets {

  struct UntypedHandle {
    uint32_t slot = 0;
    uint32_t generation = 0;

    bool isNull() const noexcept {
      return slot == 0 && generation == 0;
    }

    friend bool operator==(UntypedHandle left, UntypedHandle right) noexcept {
      return left.slot == right.slot && left.generation == right.generation;
    }
  };

  // T is only a tag: a handle compiles while T is incomplete.
  template <class T>
  struct Handle {
    UntypedHandle untyped;

    bool isNull() const noexcept {
      return untyped.isNull();
    }

    friend bool operator==(Handle left, Handle right) noexcept {
      return left.untyped == right.untyped;
    }
  };

  template <class T>
  Handle<T> typed(UntypedHandle untyped) {
    return Handle<T>{untyped};
  }

  // A component that holds a handle must stay trivially copyable.
  static_assert(std::is_trivially_copyable_v<UntypedHandle> && sizeof(UntypedHandle) == 8 && alignof(UntypedHandle) == 4);
  static_assert(std::is_trivially_copyable_v<Handle<struct IncompleteAsset>> && sizeof(Handle<struct IncompleteAsset>) == 8 && alignof(Handle<struct IncompleteAsset>) == 4);

}
