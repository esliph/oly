# Time a round

[Docs](../../README.md#how-to-guides)

End the round after 60 seconds of play, and show the seconds left. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration and the drawing go in `desktop/main.cpp`.

## Schema

Add to `<game>.oly`:

```
component Round { endTime: f64 }
machine flow { menu, playing, gameOver }
```

## Code

On entering `playing`, a hook records when the round ends and schedules the end. Both are scoped to `flow`: a round that ends earlier, by a death for example, takes the task and the `Round` entity with it.

```cpp
#include "oly/app/state.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/task_context.hpp"
#include "systems.hpp"

namespace {
  constexpr double RoundSeconds = 60.0;

  void endRound(oly::app::TaskContext& context) {
    context.requestState(game::gameOver);
  }
}

OLY_STATE_HOOK(startClock) {
  context.scopeTo(context.spawn(game::Round{context.time() + RoundSeconds}), game::flow);
  context.schedule().scopeTo(context.schedule().after(RoundSeconds, endRound), game::flow);
}
```

A render system shows the seconds left. It cannot read the World, so an `Extract` system copies the end time into a snapshot first. In `desktop/main.cpp`, next to the template's `draw`:

```cpp
struct ClockSnapshot {
  std::optional<double> endTime;
};

void extractClock(oly::app::Query<const game::Round> rounds, oly::app::ExtractInto<ClockSnapshot> snapshot) {
  snapshot->endTime.reset();
  rounds.each([&](const game::Round& round) { snapshot->endTime = round.endTime; });
}

void drawClock(oly::app::Extracted<ClockSnapshot> snapshot, oly::app::FrameRes<oly::sdl_renderer::Device> device, const oly::app::StepInfo& step) {
  if (!snapshot->endTime) {
    return;
  }

  const double remaining = std::max(0.0, *snapshot->endTime - step.time);
  char text[16];

  std::snprintf(text, sizeof(text), "%.0f", std::ceil(remaining));
  SDL_SetRenderDrawColor(device->renderer(), 255, 255, 255, 255);
  SDL_RenderDebugText(device->renderer(), 8.0f, 8.0f, text);
}
```

It needs `<algorithm>`, `<cmath>`, `<cstdio>` and `<optional>`.

**Where you own the `Engine`** (native):

```cpp
engine.onEnter(game::playing, "startClock", startClock);
engine.addSnapshot<ClockSnapshot>();
engine.addSystem<&extractClock>(oly::app::Extract{}, "extractClock");
engine.addSystem<&drawClock>(oly::app::Render{}, "drawClock").after("draw");
```

`.after("draw")` draws over the template's squares, and the device [requires an order](../../reference/plugins/sdl-renderer.md#device).

The task and `step.time` both run on the game clock, so the round stops while the game is paused.

## In TypeScript

The end time can live in a closure variable instead of a component:

```ts
const RoundSeconds = 60;
let roundEnd = 0;

engine.onEnter(playing, "startClock", (context) => {
  roundEnd = context.time + RoundSeconds;
  context.schedule.scopeTo(context.schedule.after(RoundSeconds, (task) => task.requestState(gameOver)), flow);
});
```

A TypeScript system of `Phase.Extract` reads `Math.max(0, roundEnd - context.time)` while `context.state(flow) === playing`.

## See also

- [Schedule](../../reference/contract/schedule.md): `after`, the game clock and scope.
- [States](../../reference/contract/states.md): when a requested state applies.
- [The game clock](../../explanation/game-clock.md).
- [Run a sequence of timed steps](sequence-of-timed-steps.md).
