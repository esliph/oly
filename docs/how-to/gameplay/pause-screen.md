# Pause the game

[Docs](../../README.md#how-to-guides)

Pause and resume the game with one key while it is in `playing`, show a message while paused, and never leave `playing` paused. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration and the drawing go in `desktop/main.cpp`.

## Schema

Add to `<game>.oly`:

```
action pause: button
machine flow { menu, playing, gameOver }
```

## Code

While paused, the fixed step runs only the systems marked `whilePaused`, so resuming needs a system of its own.

```cpp
#include "oly/app/state.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "systems.hpp"

void pauseOnPress(oly::app::Res<const oly::input::ActionMap> actions, oly::app::Res<oly::app::PauseRequest> pauseRequest) {
  if (actions->button(game::pause).pressed) {
    pauseRequest->pause();
  }
}

OLY_SYSTEM(pauseOnPress);

void resumeOnPress(oly::app::Res<const oly::input::ActionMap> actions, oly::app::Res<oly::app::PauseRequest> pauseRequest) {
  if (actions->button(game::pause).pressed) {
    pauseRequest->resume();
  }
}

OLY_SYSTEM(resumeOnPress);

OLY_STATE_HOOK(resumeOnExit) {
  context.resume();
}
```

The message is a render system in `desktop/main.cpp`, next to the template's `draw`:

```cpp
void drawPauseMessage(oly::app::FrameRes<oly::sdl_renderer::Device> device, const oly::app::StepInfo& step) {
  if (!step.paused) {
    return;
  }

  SDL_SetRenderDrawColor(device->renderer(), 255, 255, 255, 255);
  SDL_RenderDebugText(device->renderer(), 8.0f, 24.0f, "Paused - Esc to continue");
}
```

**Where you own the `Engine`** (native):

```cpp
engine.actions().bind(game::pause, oly::input::Key::Escape);
engine.addSystem<&pauseOnPress>(oly::app::UpdateBefore{}, "pauseOnPress").inStates({game::playing});
engine.addSystem<&resumeOnPress>(oly::app::UpdateBefore{}, "resumeOnPress").whilePaused().inStates({game::playing}).after<&pauseOnPress>();
engine.onExit(game::playing, "resumeOnExit", resumeOnExit);
engine.addSystem<&drawPauseMessage>(oly::app::Render{}, "drawPauseMessage").after("draw");
```

- `pauseOnPress` and `resumeOnPress` both write `PauseRequest` in one phase, so they need a constraint, even though they never run in the same step.
- A pause stays on through a change of state. `resumeOnExit` lifts it when the game leaves `playing`; without it, the next state would start frozen.
- `after("draw")` draws the message over the game.

## In TypeScript

The context pauses and resumes the engine; the registration chains `whilePaused` and `inState`:

```ts
engine.addSystem(Phase.UpdateBefore, "pauseOnPress", (context) => {
  if (context.actions.button(pause).pressed) {
    context.pause();
  }
}).inState(playing);

engine.addSystem(Phase.UpdateBefore, "resumeOnPress", (context) => {
  if (context.actions.button(pause).pressed) {
    context.resume();
  }
}).whilePaused().inState(playing);

engine.onExit(playing, "resumeOnExit", (context) => context.resume());
```

## See also

- [Loop](../../reference/contract/loop.md): pause and which systems run in a paused step.
- [States](../../reference/contract/states.md): restricting a system to states.
- [Engine and systems in C++](../../reference/cpp/engine-and-systems.md): `whilePaused`, `inStates` and `PauseRequest`.
- [The loop](../../explanation/the-loop.md).
