# Restart the game

[Docs](../../README.md#how-to-guides)

Start a fresh round with one key, from the game-over screen or in the middle of a round, with no code that finds and destroys what the last round created. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`.

## Schema

Add to `<game>.oly`:

```
component Health { value: i32 }
component Score { kills: i32 }
action restart: button
machine flow { menu, playing, gameOver }
```

## Code

Restarting is a request for `playing`. A request for the state the machine is already in is a full change: the `onExit` hooks run, the scope of `flow` is cleaned up, then the `onEnter` hooks run. So the hook that starts a round is the only start-up code, and everything it scopes to `flow` goes away on the next change.

```cpp
#include <tuple>

#include "oly/app/state.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "systems.hpp"

void restartOnPress(oly::app::Res<const oly::input::ActionMap> actions, oly::app::StateRequest<game::Flow> request) {
  if (actions->button(game::restart).pressed) {
    request.request(game::playing);
  }
}

OLY_SYSTEM(restartOnPress);

OLY_STATE_HOOK(startRound) {
  std::get<1>(context.query<game::Score>().single()).kills = 0;
  context.scopeTo(context.spawn(game::Player{}, oly::essentials2d::Position{320.0f, 180.0f}, game::Health{3}), game::flow);
}
```

**Where you own the `Engine`** (native):

```cpp
engine.actions().bind(game::restart, oly::input::Key::R);
engine.addSystem<&restartOnPress>(oly::app::UpdateBefore{}, "restartOnPress").inStates({game::playing, game::gameOver});
engine.onEnter(game::playing, "startRound", startRound);

engine.world().spawn(game::Score{0});
```

The hook spawns the player, so remove the template's own `spawn` of the player from `onStart`. The `Score` entity is not scoped: it outlives the round, so the game-over screen can still read it, and the hook resets it.

One system restricted to both states, instead of one per state, keeps a single writer of `StateRequest<game::Flow>` in the phase: two writers would need a constraint between them.

## In TypeScript

The request goes through the context, and the score can be a plain object the hook resets:

```ts
engine.addSystem(Phase.UpdateBefore, "restartOnPress", (context) => {
  if (context.actions.button(restart).pressed) {
    context.requestState(playing);
  }
}).inState(playing, gameOver);

engine.onEnter(playing, "startRound", (context) => {
  score.kills = 0;
  context.scopeTo(context.spawn([Player, Position, Health], { "essentials2d::Position": { x: 320, y: 180 }, "game::Health": { value: 3 } }), flow);
});
```

## See also

- [States](../../reference/contract/states.md): when a change applies, hooks and scope.
- [States in C++](../../reference/cpp/states.md): `StateRequest`, `onEnter` and `scopeTo`.
- [Move between menu, playing and game over](menu-playing-game-over.md): the whole flow.
- [States and scope](../../explanation/states-and-scope.md).
