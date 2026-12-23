# Make the camera follow the player

[Docs](../../README.md#how-to-guides)

Center the view on the player every step, after everything that moves the player. It assumes a game made from the template ([The game template](../../reference/game-template.md)) with `PLUGINS camera2d` in `cmake/game.cmake`, which adds the `Camera` resource ([camera2d](../../reference/plugins/camera2d.md)): the system goes in a file of `native/`, declared in `native/systems.hpp`, and the registration and the drawing go in `desktop/main.cpp`.

## Schema

Nothing to add: `Camera { x, y, zoom }` comes from `camera2d`.

## Code

The system runs in `UpdateAfter`, which comes after `Update` and after the phases of `physics2d` and `essentials2d`, so it reads the player's position of this step.

```cpp
#include <tuple>

#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "systems.hpp"

void followPlayer(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Res<oly::camera2d::Camera> camera) {
  auto player = players.trySingle();

  if (!player) {
    return;
  }

  const oly::essentials2d::Position& target = std::get<1>(*player);
  camera->x = target.x;
  camera->y = target.y;
}

OLY_SYSTEM(followPlayer);
```

The engine does not draw, so the camera reaches the screen through the drawing code. A render system cannot read `Camera`, a World resource; `camera2d` publishes it to the render phases as the frame resource `LateCamera` ([The late camera](../../reference/plugins/camera2d.md#the-late-camera)). In `desktop/main.cpp`, include `"oly/camera2d/plugin.hpp"` and replace the template's `draw` with one that applies it:

```cpp
void draw(oly::app::Extracted<PlayerSnapshot> snapshot, oly::app::FrameRes<oly::sdl_renderer::Device> device, oly::app::FrameRes<const oly::camera2d::LateCamera> late) {
  SDL_Renderer* renderer = device->renderer();
  const oly::camera2d::Camera& camera = late->camera;
  const float zoom = camera.zoom;
  const float originX = LogicalWidth / 2.0f - camera.x * zoom;
  const float originY = LogicalHeight / 2.0f - camera.y * zoom;

  SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);

  for (const oly::essentials2d::Position& position : snapshot->positions) {
    const float size = PlayerSize * zoom;
    const SDL_FRect box{originX + position.x * zoom - size / 2, originY + position.y * zoom - size / 2, size, size};
    SDL_RenderFillRect(renderer, &box);
  }
}
```

**Where you own the `Engine`** (native):

```cpp
engine.addSystem<&followPlayer>(oly::app::UpdateAfter{}, "followPlayer");
```

`camera2d` also pans the camera from its `pan` action in `Update`; `followPlayer` writes over it, so leave `pan` unbound.

To follow inside `Update`, order the camera after each system that moves the player: `.after<&movePlayer>()`, or `.after<Movement>()` for the systems of a set `Movement`.

## Follow with a spring

A spring makes the camera speed up and slow down, and pass the player a little. It needs `PLUGINS math camera2d` in `cmake/game.cmake` ([math](../../reference/plugins/math.md#spring)). Add to `<game>.oly` the velocity of the camera:

```
resource CameraFollow { velocity: math::Vector2 }
```

This system replaces `followPlayer`:

```cpp
#include <tuple>

#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/math/spring.hpp"
#include "oly/math/vector.hpp"
#include "systems.hpp"

namespace {
  // Hz and damping; initial values, not measured.
  constexpr float FollowFrequency = 2.0f;
  constexpr float FollowDamping = 0.8f;
}

void followWithSpring(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players, oly::app::Res<game::CameraFollow> follow, oly::app::Res<oly::camera2d::Camera> camera, const oly::app::StepInfo& step) {
  auto player = players.trySingle();

  if (!player) {
    return;
  }

  const oly::math::SpringStep spring = oly::math::springStep(FollowFrequency, FollowDamping, step.fixedDeltaTime);
  oly::math::Vector2 center{camera->x, camera->y};

  oly::math::advanceSpring(spring, center, follow->velocity, oly::math::vectorOf(std::get<1>(*player)));

  camera->x = center.x;
  camera->y = center.y;
}

OLY_SYSTEM(followWithSpring);
```

**Where you own the `Engine`** (native):

```cpp
engine.world().insertResource(game::CameraFollow{});
engine.addSystem<&followWithSpring>(oly::app::UpdateAfter{}, "followWithSpring");
```

The spring gives different bits on `native` and `web`. When the hash of the world must be equal on both, leave `Camera` and `CameraFollow` out of it, and do not let the simulation read them.

## In TypeScript

A TypeScript system runs after another one of its phase with the registration it returns: `engine.addSystem(Phase.Update, "followPlayer", follow).after(movement)`, where `movement` is what `addNativeSystem(Phase.Update, "movePlayer")` returned. `after` also takes a name: with `camera2d` on, a TypeScript system of `Phase.Update` needs an order against `"moveCamera"`.

## See also

- [camera2d](../../reference/plugins/camera2d.md): `Camera` and its system.
- [Loop](../../reference/contract/loop.md): the order of the phases.
- [Engine and systems in C++](../../reference/cpp/engine-and-systems.md): constraints and sets.
- [Plugins](../../explanation/plugins.md).
