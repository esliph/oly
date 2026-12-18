# Run a sequence of timed steps

[Docs](../../README.md#how-to-guides)

Count down "3, 2, 1" one second apart before a round starts, then start it. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration and the drawing go in `desktop/main.cpp`.

## Schema

Add to `<game>.oly`:

```
component Banner { number: u8 }
machine flow { menu, countdown, playing, gameOver }
```

## Code

Each task does its step and schedules the next one. Every task and the banner are scoped to `flow`, so leaving `countdown` early stops the chain.

```cpp
#include <cstdint>
#include <tuple>

#include "oly/app/state.hpp"
#include "oly/app/state_context.hpp"
#include "oly/app/task_context.hpp"
#include "systems.hpp"

namespace {
  constexpr double StepSeconds = 1.0;

  void scheduleNext(oly::app::DirectContext& context, oly::app::TaskFunction next) {
    context.schedule().scopeTo(context.schedule().after(StepSeconds, next), game::flow);
  }

  void setBanner(oly::app::DirectContext& context, uint8_t number) {
    std::get<1>(context.query<game::Banner>().single()).number = number;
  }

  void startRound(oly::app::TaskContext& context) {
    context.requestState(game::playing);
  }

  void showOne(oly::app::TaskContext& context) {
    setBanner(context, 1);
    scheduleNext(context, startRound);
  }

  void showTwo(oly::app::TaskContext& context) {
    setBanner(context, 2);
    scheduleNext(context, showOne);
  }
}

OLY_STATE_HOOK(startCountdown) {
  context.scopeTo(context.spawn(game::Banner{3}), game::flow);
  scheduleNext(context, showTwo);
}
```

A render system in `desktop/main.cpp`, next to the template's `draw`, shows the number:

```cpp
void drawBanner(oly::app::Query<const game::Banner> banners, oly::app::FrameRes<oly::sdl_renderer::Device> device) {
  auto banner = banners.trySingle();

  if (!banner) {
    return;
  }

  char text[4];

  std::snprintf(text, sizeof(text), "%u", static_cast<unsigned>(std::get<1>(*banner).number));
  SDL_SetRenderDrawColor(device->renderer(), 255, 255, 255, 255);
  SDL_RenderDebugText(device->renderer(), LogicalWidth / 2.0f, LogicalHeight / 2.0f, text);
}
```

**Where you own the `Engine`** (native):

```cpp
engine.onEnter(game::countdown, "startCountdown", startCountdown);
engine.addSystem<&drawBanner>(oly::app::Render{}, "drawBanner");
```

The menu requests `countdown` instead of `playing`. A task created inside another task runs from the next step on, so a chain cannot loop within one step.

A sequence driven by gameplay, not by time, is a machine with one state per step: [Move between menu, playing and game over](menu-playing-game-over.md).

## In TypeScript

The chain nests closures, and the banner can be a plain object:

```ts
engine.onEnter(countdown, "startCountdown", (context) => {
  banner.text = "3";
  context.schedule.scopeTo(context.schedule.after(1, (first) => {
    banner.text = "2";
    first.schedule.scopeTo(first.schedule.after(1, (second) => {
      banner.text = "1";
      second.schedule.scopeTo(second.schedule.after(1, (third) => third.requestState(playing)), flow);
    }), flow);
  }), flow);
});
```

## See also

- [Schedule](../../reference/contract/schedule.md): when a task created in a task runs.
- [Schedule in C++](../../reference/cpp/schedule.md): `after`, `scopeTo` and `TaskContext`.
- [Time a round](round-timer.md).
- [The game clock](../../explanation/game-clock.md).
