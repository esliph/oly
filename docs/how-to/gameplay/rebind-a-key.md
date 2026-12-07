# Rebind a key

[Docs](../../README.md#how-to-guides)

Let the player press a button to rebind `jump`, then take the next key they press as its new binding, unless another action already uses it. It assumes a game made from the template ([The game template](../../reference/game-template.md)) on the desktop: all the code goes in `desktop/main.cpp`.

## Schema

Add to `<game>.oly`:

```
action jump: button
action rebindJump: button
```

## Code

A binding changes at any time and applies from the next capture. The rebinding is a World resource: a system starts it, and an event filter of the window takes the next key press before the action map sees it.

```cpp
#include <optional>

#include "oly/native_host/keys.hpp"
#include "oly/native_host/surface.hpp"

struct JumpRebinding {
  oly::input::ActionMap* actions;
  bool waiting = false;
};

void startRebinding(oly::app::Res<const oly::input::ActionMap> actions, oly::app::Res<JumpRebinding> rebinding) {
  if (actions->button(game::rebindJump).pressed) {
    rebinding->waiting = true;
  }
}

bool takeJumpKey(void* userData, const SDL_Event& event) {
  JumpRebinding& rebinding = *static_cast<JumpRebinding*>(userData);

  if (!rebinding.waiting || event.type != SDL_EVENT_KEY_DOWN) {
    return false;
  }

  const std::optional<oly::input::PhysicalButton> button = oly::native_host::keyButtonOf(event.key.scancode);

  if (!button || rebinding.actions->isBound(*button)) {
    return true;
  }

  rebinding.actions->clearBindings(game::jump.id);
  rebinding.actions->bind(game::jump, *button);
  rebinding.waiting = false;

  return true;
}
```

The filter returns `true` for every key press while it waits, so the key the player picks does not also reach the game.

**Where you own the `Engine`** (native), in `onStart`:

```cpp
engine.actions().bind(game::jump, oly::input::Key::Space);
engine.actions().bind(game::rebindJump, oly::input::Key::F1);

JumpRebinding& rebinding = engine.world().insertResource(JumpRebinding{&engine.actions()});
engine.world().resource<oly::native_host::Surface>().addEventFilter(takeJumpKey, &rebinding);
engine.addSystem<&startRebinding>(oly::app::UpdateBefore{}, "startRebinding");
```

To rebind from code with no input, such as loading saved settings, call `clearBindings` and `bind` on `engine.actions()` before the first frame.

## In TypeScript

The browser gives the next key through a DOM listener, and `isButtonName` checks that the engine knows it:

```ts
function rebind(engine: Engine, action: ButtonAction, button: ButtonName): void {
  engine.actions.clearBindings(action);
  engine.actions.bind(action, button);
}

window.addEventListener("keydown", function capture(event) {
  if (!isButtonName(event.code) || engine.actions.isBound(event.code)) {
    return;
  }

  rebind(engine, jump, event.code);
  window.removeEventListener("keydown", capture);
});
```

## See also

- [Input](../../reference/contract/input.md): when a binding applies and when input is captured.
- [Input in C++](../../reference/cpp/input.md): `bind`, `clearBindings` and `isBound`.
- [Native host](../../reference/native-host.md): `Surface` and event filters.
- [Input](../../explanation/input.md): why actions instead of keys.
