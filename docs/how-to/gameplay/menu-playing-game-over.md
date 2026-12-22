# Move between menu, playing and game over

[Docs](../../README.md#how-to-guides)

Open on a menu, start a round on a key, end it when the player dies, and start again from the game-over screen. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration and the drawing go in `desktop/main.cpp`.

## Schema

Add to `<game>.oly`:

```
component Health { value: i32 }
event PlayerDied { entity: entity }
action confirm: button
machine flow { menu, playing, gameOver }
```

`flow` starts in its first state, `menu`, on the first frame. The system that emits `PlayerDied` is in [Apply damage and handle death](health-damage-and-death.md).

## Code

```cpp
#include "oly/app/handler.hpp"
#include "oly/app/state.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "systems.hpp"

void startOnConfirm(oly::app::Res<const oly::input::ActionMap> actions, oly::app::StateRequest<game::Flow> request) {
  if (actions->button(game::confirm).pressed) {
    request.request(game::playing);
  }
}

OLY_SYSTEM(startOnConfirm);

OLY_HANDLER(endRound, game::PlayerDied) {
  context.requestState(game::gameOver);
}

OLY_STATE_HOOK(startRound) {
  context.scopeTo(context.spawn(game::Player{}, oly::essentials2d::Position{320.0f, 180.0f}, game::Health{3}), game::flow);
}
```

A render system in `desktop/main.cpp`, next to the template's `draw`, picks the text by state:

```cpp
void drawStateText(oly::app::FrameRes<oly::sdl_renderer::Device> device, const oly::app::StepInfo& step) {
  const oly::app::State state = step.state(game::flow);
  const char* text = nullptr;

  if (state == game::menu) {
    text = "Press Enter to start";
  } else if (state == game::gameOver) {
    text = "Game over - Enter to play again";
  }

  if (text == nullptr) {
    return;
  }

  SDL_SetRenderDrawColor(device->renderer(), 255, 255, 255, 255);
  SDL_RenderDebugText(device->renderer(), 8.0f, 8.0f, text);
}
```

**Where you own the `Engine`** (native):

```cpp
engine.actions().bind(game::confirm, oly::input::Key::Enter);
engine.addSystem<&startOnConfirm>(oly::app::UpdateBefore{}, "startOnConfirm").inStates({game::menu, game::gameOver});
engine.setHandlerStates(engine.on<game::PlayerDied>("endRound", [](oly::app::HandlerContext& context) { endRound(context, context.events<game::PlayerDied>()); }), {game::playing});
engine.onEnter(game::playing, "startRound", startRound);
engine.addSystem<&drawStateText>(oly::app::Render{}, "drawStateText").after("draw");
```

`.after("draw")` draws over the template's squares, and the device [requires an order](../../reference/plugins/sdl-renderer.md#device).

The hook spawns the player, so remove the template's own `spawn` of the player from `onStart`. Restrict every gameplay system to `playing` with `.inStates({game::playing})`; a system with no restriction runs in every state.

- No code destroys the enemies or cancels the tasks of a round: what the round scoped to `flow` goes when `flow` leaves `playing`.
- To pause inside `playing`, add [Pause the game](pause-screen.md), with its hook that resumes on the way out, and order its message with `.after("drawStateText")` instead of `.after("draw")`.

## In TypeScript

The registrations chain `inState`, and the context requests the state:

```ts
engine.addSystem(Phase.UpdateBefore, "startOnConfirm", (context) => {
  if (context.actions.button(confirm).pressed) {
    context.requestState(playing);
  }
}).inState(menu, gameOver);

engine.on(PlayerDied, "endRound", (context) => context.requestState(gameOver)).inState(playing);

engine.onEnter(playing, "startRound", (context) => {
  context.scopeTo(context.spawn([Player, Position, Health], { "essentials2d::Position": { x: 320, y: 180 }, "game::Health": { value: 3 } }), flow);
});
```

A TypeScript system conflicts with every C++ system of its phase. Order a C++ system against it with the registration `addNativeSystem` returns: `engine.addSystem(Phase.UpdateAfter, "score", score).after(collide)`.

## See also

- [States](../../reference/contract/states.md): one state per machine, when a change applies, restricted systems and scope.
- [States in C++](../../reference/cpp/states.md) and [States in TypeScript](../../reference/typescript/states.md).
- [States and scope](../../explanation/states-and-scope.md).
- [Restart the game](restart-the-game.md).
