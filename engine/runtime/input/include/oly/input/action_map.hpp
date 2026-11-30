#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "oly/core/stable_id.hpp"
#include "oly/input/physical_button.hpp"

namespace oly::input {
  using ActionId = uint32_t;

  enum class ActionKind : uint8_t { Button,
                                    Axis2d,
                                    Pointer };

  struct ButtonAction {
    ActionId id;
  };

  struct Axis2dAction {
    ActionId id;
  };

  struct PointerAction {
    ActionId id;
  };

  struct ButtonState {
    bool pressed;
    bool held;
    bool released;

    constexpr bool operator==(const ButtonState&) const noexcept = default;
  };

  struct Vector2 {
    float x;
    float y;
  };

  struct PointerState {
    float x;
    float y;
    bool valid;
  };

  struct Axis2dBinding {
    PhysicalButton up;
    PhysicalButton down;
    PhysicalButton left;
    PhysicalButton right;

    constexpr bool operator==(const Axis2dBinding&) const noexcept = default;
  };

  constexpr uint32_t ActionPressed = 1u << 0;
  constexpr uint32_t ActionHeld = 1u << 1;
  constexpr uint32_t ActionReleased = 1u << 2;
  constexpr uint32_t ActionValid = 1u << 3;

  // Layout read by TS straight from the WASM heap: 12 B per action, without crossing the boundary.
  struct ActionState {
    float x;
    float y;
    uint32_t flags;
  };

  static_assert(sizeof(ActionState) == 12);
  static_assert(offsetof(ActionState, x) == 0);
  static_assert(offsetof(ActionState, y) == 4);
  static_assert(offsetof(ActionState, flags) == 8);

  // Per process, from 1. The same qualified name with another kind is a contract error (OLY_ASSERT).
  ActionId resolveAction(core::StableId stableId, std::string_view qualifiedName, ActionKind kind);
  ButtonAction buttonAction(std::string_view qualifiedName);
  Axis2dAction axis2dAction(std::string_view qualifiedName);
  PointerAction pointerAction(std::string_view qualifiedName);
  ActionKind actionKind(ActionId action); // of a resolved action
  std::string_view actionName(ActionId action); // its qualified name

  class ActionMap {
   private:
    struct Declaration {
      bool declared = false;
      ActionKind kind = ActionKind::Button;
      std::vector<PhysicalButton> buttons;
      std::vector<Axis2dBinding> axes;
    };

    struct Edge {
      PhysicalButton button;
      bool down;
    };

    // Indexed by ActionId, up to the highest declared: an undeclared slot is empty and all zero in the snapshot.
    std::vector<Declaration> declarations_;
    std::vector<ActionState> snapshot_;
    std::vector<Edge> edges_;
    // Host state: changes at call time and decides what enters the queue.
    std::vector<PhysicalButton> hostPressed_;
    // State replayed by the capture; at the end of every capture it equals the host state.
    std::vector<PhysicalButton> capturedPressed_;
    float pointerX_ = 0.0f;
    float pointerY_ = 0.0f;
    bool pointerValid_ = false;
    bool declarationsLocked_ = false;
    uint32_t declaredCount_ = 0;

   public:
    // A resolved action; declaring it twice is an OLY_ASSERT.
    void declare(ActionId action);
    // Resolve, then declare.
    ButtonAction declareButton(std::string_view qualifiedName);
    Axis2dAction declareAxis2d(std::string_view qualifiedName);
    PointerAction declarePointer(std::string_view qualifiedName);
    bool declared(ActionId action) const noexcept;

    void bind(ButtonAction action, PhysicalButton button);
    void bind(Axis2dAction action, const Axis2dBinding& binding);
    void clearBindings(ActionId action);
    bool isBound(PhysicalButton button) const;

    void buttonDown(PhysicalButton button);
    void buttonUp(PhysicalButton button);
    void pointerMove(float x, float y);
    void releaseAll();

    void capture();

    ButtonState button(ButtonAction action) const;
    Vector2 axis2d(Axis2dAction action) const;
    PointerState pointer(PointerAction action) const;
    // One entry per ActionId from 0 to the highest declared, an undeclared slot all zero.
    std::span<const ActionState> snapshot() const noexcept;

    // Declared actions.
    uint32_t actionCount() const noexcept;
    void setDeclarationsLocked(bool locked) noexcept;

   private:
    void checkAction(const char* operation, ActionId action) const;
    void checkKind(const char* operation, ActionId action, ActionKind expected) const;
    bool anyPressed(const std::vector<PhysicalButton>& buttons) const;
  };
}
