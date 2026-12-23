# Input in C++

[Reference](../../README.md#reference) · Contract: [Input](../contract/input.md) · TypeScript: [Input in TypeScript](../typescript/input.md)

Headers: `oly/input/action_map.hpp` for `ActionMap`, the handles and the state types, and `oly/input/physical_button.hpp` for `Key`, `MouseButton` and `PhysicalButton`. When input is captured and when each value is true: [Input](../contract/input.md). A system reads the map as `Res<const oly::input::ActionMap>`, a context with `context.actions()`, and the code that owns the `Engine` with `engine.actions()`.

## Action kinds and ids

The schema declares the actions ([Schema in C++](schema.md)), and `setUpGame` declares them in the `Engine`'s `ActionMap`.

### `ActionKind`

```cpp
enum class ActionKind : uint8_t { Button, Axis2d, Pointer };

using ActionId = uint32_t;
```

`ActionKind` is the kind of an action. `ActionId` is its id in the process, from 1: the first time the program names an action by its qualified name, it takes the next id, the same in every `Engine` of the process. It is not saved and does not depend on the order an `Engine` declares its actions in.

### `ButtonAction`, `Axis2dAction`, `PointerAction`

```cpp
struct ButtonAction { ActionId id; };
struct Axis2dAction { ActionId id; };
struct PointerAction { ActionId id; };
```

Typed handles, one per kind: the generated `game::shoot`, `game::move` and `game::aim` are values of them, resolved when the program starts. A call that takes a handle of the wrong kind does not compile. A handle read before its initialization has the id 0, and a call with it stops with `OLY_ASSERT` (`<operation>: action id 0 is unresolved (a handle read before its initialization)`).

### `resolveAction`

```cpp
ActionId resolveAction(core::StableId stableId, std::string_view qualifiedName, ActionKind kind);
ButtonAction buttonAction(std::string_view qualifiedName);
Axis2dAction axis2dAction(std::string_view qualifiedName);
PointerAction pointerAction(std::string_view qualifiedName);
ActionKind actionKind(ActionId action);
std::string_view actionName(ActionId action);
```

`resolveAction` gives the id of a qualified name, taking the next one on the first call. The generated handles call `buttonAction("game::shoot")` and its siblings. The same qualified name with another kind stops with `OLY_ASSERT` (`resolveAction: action "<name>" is already resolved with kind <a>, not kind <b>`). `actionKind` and `actionName` return the kind and the qualified name of a resolved id; another id stops `actionKind` (`actionKind: action id <id> is not resolved (<n> resolved)`).

### `Engine::actions`

```cpp
auto& actions(this auto& self) noexcept; // input::ActionMap&, const on a const Engine
void declareAction(input::ActionId action);
```

The `Engine`'s `ActionMap`. An `Engine` uses only the actions it declares, and `setUpGame` declares those of the schema; `declareAction` declares one more resolved action. Stops with `OLY_ASSERT` inside `frame` (`declare: action id <id> declared during frame`) and for an action declared twice (`declare: action "<name>" already declared in this Engine`). Any other call on an action the `Engine` did not declare stops with `<operation>: action "<name>" is not declared in this Engine`.

### `ActionMap::declared`

```cpp
bool declared(ActionId action) const noexcept;
uint32_t actionCount() const noexcept;
```

`declared` tells whether this `Engine` declared the action; `actionCount()` is the number it declared.

## Bind buttons

Buttons are `oly::input::Key` and `oly::input::MouseButton` values, which convert to `PhysicalButton`. The list of buttons is `oly/input/physical_button.hpp`.

### `ActionMap::bind`

```cpp
void bind(ButtonAction action, PhysicalButton button);
void bind(Axis2dAction action, const Axis2dBinding& binding);
```

Binds a button to a button action, or four buttons to a 2D axis. Binding the same button or the same `Axis2dBinding` again does nothing. The change applies from the next capture ([Bindings](../contract/input.md#bindings)). An action of another kind stops with `OLY_ASSERT` (`bind: action "<name>" has kind <n>, expected <n>`), with the kind as its number in `ActionKind`.

**Where you own the `Engine`** (native):

```cpp
using oly::input::Key;
using oly::input::MouseButton;

engine.actions().bind(game::shoot, MouseButton::Left);
engine.actions().bind(game::jump, Key::Space);
engine.actions().bind(game::jump, Key::W);
engine.actions().bind(game::move, oly::input::Axis2dBinding{Key::W, Key::S, Key::A, Key::D});
engine.actions().bind(game::move, oly::input::Axis2dBinding{Key::ArrowUp, Key::ArrowDown, Key::ArrowLeft, Key::ArrowRight});
```

**On the web**, the client binds them: [TypeScript](../typescript/input.md).

### `Axis2dBinding`

```cpp
struct Axis2dBinding {
  PhysicalButton up;
  PhysicalButton down;
  PhysicalButton left;
  PhysicalButton right;
};
```

The four buttons of one binding of a 2D axis ([The 2D axis](../contract/input.md#the-2d-axis)).

### `ActionMap::clearBindings`

```cpp
void clearBindings(ActionId action);
```

Removes every button and axis binding of the action. To change a key: [Rebind a key](../../how-to/gameplay/rebind-a-key.md).

### `ActionMap::isBound`

```cpp
bool isBound(PhysicalButton button) const;
```

`true` when an action uses the button, alone or in an axis.

### `isKey`

```cpp
constexpr bool isKey(uint32_t usage) noexcept;
```

`true` when `usage` is one of the `Key` values, `false` for a `MouseButton`.

## Deliver host input

A host, a test or a replay calls these on `engine.actions()` between two `frame` calls; the next step captures them ([When input is captured](../contract/input.md#when-input-is-captured)). The native host calls them from the window events ([Native host](../native-host.md)). To step a game yourself: [Drive the loop yourself](../../how-to/drive-the-loop-yourself.md).

### `ActionMap::buttonDown` and `ActionMap::buttonUp`

```cpp
void buttonDown(PhysicalButton button);
void buttonUp(PhysicalButton button);
```

The player pressed or released the button. A button already in that state is ignored.

```cpp
engine.actions().buttonDown(oly::input::Key::Space);
engine.frame(1.0 / 60.0);
engine.actions().buttonUp(oly::input::Key::Space);
```

### `ActionMap::pointerMove`

```cpp
void pointerMove(float x, float y);
```

The pointer is at `(x, y)`, in the host's units ([The pointer](../contract/input.md#the-pointer)). A value that is not finite stops with `OLY_ASSERT` (`pointerMove: non-finite value (x=<x>, y=<y>)`).

### `ActionMap::releaseAll`

```cpp
void releaseAll();
```

Releases every held button, as one `buttonUp` per button. `Engine::setHidden(true)` and `Engine::restore` call it.

### `Engine::hostInput`

```cpp
input::InputQueue& hostInput() noexcept;
```

A queue that records `buttonDown`, `buttonUp`, `pointerMove` and `releaseAll` (`oly::input::InputQueue`) in arrival order and never waits. The `Engine` replays it into `actions()` at the start of the next `frame` (also when the `Engine` is hidden), then reads the action state for the steps of that frame. A host feeds this queue instead of `actions()`: each step gets the same input with the pipelined mode on or off, and the events overlap the steps that run. `Engine::setHidden(true)` replays the queue before it releases the buttons. `actions()` still works for bindings, tests and a game that does not run pipelined ([`Engine::waitForSimulation`](engine-and-systems.md#enginewaitforsimulation)).

## Read actions in systems

Each call returns the value captured at the start of the step ([When a button action is true](../contract/input.md#when-a-button-action-is-true)). An action of another kind stops with `OLY_ASSERT` (`button: action "<name>" has kind <n>, expected <n>`, and the same with `axis2d` and `pointer`).

```cpp
void steerPlayer(oly::app::Query<game::Velocity, oly::ecs::With<game::Player>> players, oly::app::Res<const oly::input::ActionMap> actions) {
  auto [player, velocity] = players.single();
  const oly::input::Axis2dState direction = actions->axis2d(game::move);

  velocity = game::Velocity{direction.x * 220.0f, direction.y * 220.0f};
}

OLY_SYSTEM(steerPlayer);
```

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&steerPlayer>(oly::app::UpdateBefore{}, "steerPlayer");
```

**On the web**, the client registers it by name: [TypeScript](../typescript/input.md).

### `ActionMap::button`

```cpp
ButtonState button(ButtonAction action) const;
```

The state of a button action in this step.

### `ButtonState`

```cpp
struct ButtonState {
  bool pressed;
  bool held;
  bool released;
};
```

`pressed` in the step the action went down, `held` in every step it is down, `released` in the step it went up ([When a button action is true](../contract/input.md#when-a-button-action-is-true)).

### `ActionMap::axis2d`

```cpp
Axis2dState axis2d(Axis2dAction action) const;
```

The direction of a 2D axis in this step ([The 2D axis](../contract/input.md#the-2d-axis)).

### `Axis2dState`

```cpp
struct Axis2dState {
  float x;
  float y;
};
```

### `ActionMap::pointer`

```cpp
PointerState pointer(PointerAction action) const;
```

The pointer position captured for this step.

### `PointerState`

```cpp
struct PointerState {
  float x;
  float y;
  bool valid;
};
```

`valid` is `false` until a pointer position has arrived ([The pointer](../contract/input.md#the-pointer)).
