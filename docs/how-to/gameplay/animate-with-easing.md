# Animate with easing

[Docs](../../README.md#how-to-guides)

Make an entity appear by growing from nothing to its full size, a `Scale` of 1, in 0.4 s. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`. It also assumes `PLUGINS math` in `cmake/game.cmake` ([math](../../reference/plugins/math.md)).

## Schema

Add to `<game>.oly`:

```
component Appearing { elapsed: f32 }
```

## Code

The component counts the time. The system turns it into a size with a curve, and removes it at the end.

```cpp
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/math/easing.hpp"
#include "systems.hpp"

namespace {
  constexpr float AppearSeconds = 0.4f;
}

void growIn(oly::app::Query<oly::essentials2d::Scale, game::Appearing> growing, oly::app::Commands commands, const oly::app::StepInfo& step) {
  growing.each([&](oly::ecs::Entity entity, oly::essentials2d::Scale& scale, game::Appearing& appearing) {
    appearing.elapsed += step.fixedDeltaTime;

    const float size = oly::math::easeOutBack(appearing.elapsed / AppearSeconds);

    scale = oly::essentials2d::Scale{size, size};

    if (appearing.elapsed >= AppearSeconds) {
      commands.remove<game::Appearing>(entity);
    }
  });
}

OLY_SYSTEM(growIn);
```

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&growIn>(oly::app::Update{}, "growIn");

engine.world().spawn(oly::essentials2d::Position{320.0f, 180.0f}, oly::essentials2d::Scale{0.0f, 0.0f}, game::Appearing{0.0f});
```

The drawing code must multiply the size of the entity by its `Scale`.

Pick the curve by the motion you want, with `amount` from 0 to 1:

| Motion | Curve |
|---|---|
| starts slow, such as something that falls or leaves | `easeInQuadratic`; `easeInCubic` for a slower start |
| ends slow, such as something that arrives | `easeOutQuadratic`; `easeOutCubic` for a longer stop |
| starts and ends slow | `smoothstep(0.0f, 1.0f, amount)` |
| passes the end and comes back, such as a popup | `easeOutBack` |
| bounces on the end | `easeOutBounce` |

## See also

- [math](../../reference/plugins/math.md#easing): the curves.
- [Run a sequence of timed steps](sequence-of-timed-steps.md): one animation after another.
