#include "oly/input/action_map.hpp"

#include <algorithm>
#include <cmath>

#include "oly/core/assert.hpp"
#include "oly/core/id_registry.hpp"

namespace oly::input {
  namespace {
    constexpr float diagonalScale = 0.70710678f;

    bool contains(const std::vector<PhysicalButton>& buttons, PhysicalButton button) {
      return std::find(buttons.begin(), buttons.end(), button) != buttons.end();
    }

    void erase(std::vector<PhysicalButton>& buttons, PhysicalButton button) {
      buttons.erase(std::remove(buttons.begin(), buttons.end(), button), buttons.end());
    }

    bool axisUses(const Axis2dBinding& binding, PhysicalButton button) {
      return binding.up == button || binding.down == button || binding.left == button || binding.right == button;
    }

    float axisValue(bool positive, bool negative) {
      return (positive ? 1.0f : 0.0f) - (negative ? 1.0f : 0.0f);
    }
  }

  namespace {
    struct ActionRegistry {
      core::IdRegistry ids;
      std::vector<ActionKind> kinds;
    };

    ActionRegistry& registry() {
      static ActionRegistry instance;
      return instance;
    }
  }

  ActionId resolveAction(core::StableId stableId, std::string_view qualifiedName, ActionKind kind) {
    ActionRegistry& actions = registry();
    const uint32_t previousCount = actions.ids.count();
    const ActionId action = actions.ids.resolve(stableId, qualifiedName);

    if (action > previousCount) {
      actions.kinds.push_back(kind);
    }

    OLY_ASSERT(actions.kinds[action - 1] == kind, "resolveAction: action \"%.*s\" is already resolved with kind %u, not kind %u",
               static_cast<int>(qualifiedName.size()), qualifiedName.data(), static_cast<unsigned>(actions.kinds[action - 1]),
               static_cast<unsigned>(kind));

    return action;
  }

  ButtonAction buttonAction(std::string_view qualifiedName) {
    return ButtonAction{resolveAction(core::stableIdOf(qualifiedName), qualifiedName, ActionKind::Button)};
  }

  Axis2dAction axis2dAction(std::string_view qualifiedName) {
    return Axis2dAction{resolveAction(core::stableIdOf(qualifiedName), qualifiedName, ActionKind::Axis2d)};
  }

  PointerAction pointerAction(std::string_view qualifiedName) {
    return PointerAction{resolveAction(core::stableIdOf(qualifiedName), qualifiedName, ActionKind::Pointer)};
  }

  ActionKind actionKind(ActionId action) {
    const ActionRegistry& actions = registry();
    OLY_ASSERT(action >= 1 && action <= actions.kinds.size(), "actionKind: action id %u is not resolved (%zu resolved)", action,
               actions.kinds.size());

    return actions.kinds[action - 1];
  }

  std::string_view actionName(ActionId action) {
    return registry().ids.name(action);
  }

  void ActionMap::declare(ActionId action) {
    OLY_ASSERT(!declarationsLocked_, "declare: action id %u declared during frame", action);
    OLY_ASSERT(action != core::UnresolvedId, "declare: action id 0 is unresolved (a handle read before its initialization)");
    OLY_ASSERT(!declared(action), "declare: action \"%.*s\" already declared in this Engine", static_cast<int>(actionName(action).size()),
               actionName(action).data());

    if (action >= declarations_.size()) {
      declarations_.resize(action + 1);
      snapshot_.resize(action + 1, ActionState{0.0f, 0.0f, 0u});
    }

    declarations_[action].declared = true;
    declarations_[action].kind = actionKind(action);
    ++declaredCount_;
  }

  ButtonAction ActionMap::declareButton(std::string_view qualifiedName) {
    const ButtonAction action = buttonAction(qualifiedName);
    declare(action.id);

    return action;
  }

  Axis2dAction ActionMap::declareAxis2d(std::string_view qualifiedName) {
    const Axis2dAction action = axis2dAction(qualifiedName);
    declare(action.id);

    return action;
  }

  PointerAction ActionMap::declarePointer(std::string_view qualifiedName) {
    const PointerAction action = pointerAction(qualifiedName);
    declare(action.id);

    return action;
  }

  bool ActionMap::declared(ActionId action) const noexcept {
    return action < declarations_.size() && declarations_[action].declared;
  }

  void ActionMap::bind(ButtonAction action, PhysicalButton button) {
    checkKind("bind", action.id, ActionKind::Button);
    OLY_ASSERT(button.usage != 0, "bind: invalid usage 0 (action '%s')", actionName(action.id).data());

    std::vector<PhysicalButton>& buttons = declarations_[action.id].buttons;

    if (!contains(buttons, button)) {
      buttons.push_back(button);
    }
  }

  void ActionMap::bind(Axis2dAction action, const Axis2dBinding& binding) {
    checkKind("bind", action.id, ActionKind::Axis2d);
    OLY_ASSERT(binding.up.usage != 0 && binding.down.usage != 0 && binding.left.usage != 0 && binding.right.usage != 0,
               "bind: invalid usage 0 (action '%s')", actionName(action.id).data());

    std::vector<Axis2dBinding>& axes = declarations_[action.id].axes;

    if (std::find(axes.begin(), axes.end(), binding) == axes.end()) {
      axes.push_back(binding);
    }
  }

  void ActionMap::clearBindings(ActionId action) {
    checkAction("clearBindings", action);

    declarations_[action].buttons.clear();
    declarations_[action].axes.clear();
  }

  bool ActionMap::isBound(PhysicalButton button) const {
    for (const Declaration& declaration : declarations_) {
      if (contains(declaration.buttons, button)) {
        return true;
      }

      for (const Axis2dBinding& binding : declaration.axes) {
        if (axisUses(binding, button)) {
          return true;
        }
      }
    }

    return false;
  }

  void ActionMap::buttonDown(PhysicalButton button) {
    OLY_ASSERT(button.usage != 0, "buttonDown: invalid usage 0");

    if (contains(hostPressed_, button)) {
      return;
    }

    hostPressed_.push_back(button);
    edges_.push_back(Edge{button, true});
  }

  void ActionMap::buttonUp(PhysicalButton button) {
    OLY_ASSERT(button.usage != 0, "buttonUp: invalid usage 0");

    if (!contains(hostPressed_, button)) {
      return;
    }

    erase(hostPressed_, button);
    edges_.push_back(Edge{button, false});
  }

  void ActionMap::pointerMove(float x, float y) {
    OLY_ASSERT(std::isfinite(x) && std::isfinite(y), "pointerMove: non-finite value (x=%f, y=%f)", x, y);

    pointerX_ = x;
    pointerY_ = y;
    pointerValid_ = true;
  }

  void ActionMap::releaseAll() {
    for (const PhysicalButton button : hostPressed_) {
      edges_.push_back(Edge{button, false});
    }

    hostPressed_.clear();
  }

  void ActionMap::capture() {
    for (std::size_t index = 0; index < declarations_.size(); ++index) {
      const Declaration& declaration = declarations_[index];
      ActionState& state = snapshot_[index];

      if (declaration.kind == ActionKind::Button) {
        state.flags = anyPressed(declaration.buttons) ? ActionHeld : 0u;
      }
    }

    for (const Edge& edge : edges_) {
      if (edge.down) {
        capturedPressed_.push_back(edge.button);
      } else {
        erase(capturedPressed_, edge.button);
      }

      for (std::size_t index = 0; index < declarations_.size(); ++index) {
        const Declaration& declaration = declarations_[index];

        if (declaration.kind != ActionKind::Button || !contains(declaration.buttons, edge.button)) {
          continue;
        }

        ActionState& state = snapshot_[index];
        const bool held = (state.flags & ActionHeld) != 0;
        const bool now = anyPressed(declaration.buttons);

        if (!held && now) {
          state.flags |= ActionPressed;
        }

        if (held && !now) {
          state.flags |= ActionReleased;
        }

        state.flags = now ? (state.flags | ActionHeld) : (state.flags & ~ActionHeld);
      }
    }

    edges_.clear();

    for (std::size_t index = 0; index < declarations_.size(); ++index) {
      const Declaration& declaration = declarations_[index];
      ActionState& state = snapshot_[index];

      if (declaration.kind == ActionKind::Axis2d) {
        bool up = false;
        bool down = false;
        bool left = false;
        bool right = false;

        for (const Axis2dBinding& binding : declaration.axes) {
          up = up || contains(capturedPressed_, binding.up);
          down = down || contains(capturedPressed_, binding.down);
          left = left || contains(capturedPressed_, binding.left);
          right = right || contains(capturedPressed_, binding.right);
        }

        float x = axisValue(right, left);
        float y = axisValue(down, up);

        if (x != 0.0f && y != 0.0f) {
          x *= diagonalScale;
          y *= diagonalScale;
        }

        state = ActionState{x, y, 0u};
      } else if (declaration.kind == ActionKind::Pointer) {
        state = ActionState{pointerX_, pointerY_, pointerValid_ ? ActionValid : 0u};
      }
    }
  }

  ButtonState ActionMap::button(ButtonAction action) const {
    checkKind("button", action.id, ActionKind::Button);

    const uint32_t flags = snapshot_[action.id].flags;
    return ButtonState{(flags & ActionPressed) != 0, (flags & ActionHeld) != 0, (flags & ActionReleased) != 0};
  }

  Vector2 ActionMap::axis2d(Axis2dAction action) const {
    checkKind("axis2d", action.id, ActionKind::Axis2d);

    return Vector2{snapshot_[action.id].x, snapshot_[action.id].y};
  }

  PointerState ActionMap::pointer(PointerAction action) const {
    checkKind("pointer", action.id, ActionKind::Pointer);

    const ActionState& state = snapshot_[action.id];
    return PointerState{state.x, state.y, (state.flags & ActionValid) != 0};
  }

  std::span<const ActionState> ActionMap::snapshot() const noexcept {
    return snapshot_;
  }

  uint32_t ActionMap::actionCount() const noexcept {
    return declaredCount_;
  }

  void ActionMap::setDeclarationsLocked(bool locked) noexcept {
    declarationsLocked_ = locked;
  }

  void ActionMap::checkAction([[maybe_unused]] const char* operation, [[maybe_unused]] ActionId action) const {
    OLY_ASSERT(action != core::UnresolvedId, "%s: action id 0 is unresolved (a handle read before its initialization)", operation);
    OLY_ASSERT(declared(action), "%s: action \"%.*s\" is not declared in this Engine", operation,
               static_cast<int>(actionName(action).size()), actionName(action).data());
  }

  void ActionMap::checkKind(const char* operation, ActionId action, [[maybe_unused]] ActionKind expected) const {
    checkAction(operation, action);
    OLY_ASSERT(declarations_[action].kind == expected, "%s: action \"%.*s\" has kind %u, expected %u", operation,
               static_cast<int>(actionName(action).size()), actionName(action).data(),
               static_cast<unsigned>(declarations_[action].kind), static_cast<unsigned>(expected));
  }

  bool ActionMap::anyPressed(const std::vector<PhysicalButton>& buttons) const {
    for (const PhysicalButton button : buttons) {
      if (contains(capturedPressed_, button)) {
        return true;
      }
    }

    return false;
  }
}
