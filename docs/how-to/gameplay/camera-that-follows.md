# Make the camera follow the player

[Docs](../../README.md#how-to-guides)

Center the view on the player every step, after everything that moves the player. It assumes a game made from the template ([The game template](../../reference/game-template.md)) with `PLUGINS camera2d` in `cmake/game.cmake`, which adds the `Camera` resource ([camera2d](../../reference/plugins/camera2d.md)): the system goes in a file of `native/`, declared in `native/systems.hpp`, and the registration and the drawing go in `desktop/main.cpp`.

## Schema

Nothing to add: `Camera`, the tag `CameraTarget` and the resource `CameraFollow` come from `camera2d`.

## Code

Put the tag on the entity the camera follows. The plugin moves `Camera` after `UpdateAfter`, so it reads the player's position of this step; no system of the game is needed.

```cpp
commands.spawn(oly::essentials2d::Position{0.0f, 0.0f}, game::Player{}, oly::camera2d::CameraTarget{});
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

## Tune the follow

The camera follows with a damped spring, so it speeds up, slows down and passes the player a little. Change it in `SimulationSettings`, at install or between two steps; a `followFrequency` of 0 holds the camera on the player.

```cpp
engine.world().resource<oly::camera2d::SimulationSettings>().followFrequency = 4.0f;
```

## Teleport with no glide

A system that moves the player far asks for a cut in the same step, up to `Update`:

```cpp
void respawn(oly::app::Res<oly::camera2d::CameraFollow> follow) {
  oly::camera2d::requestCut(*follow);
}
```

The spring gives different bits on `native` and `web`. When the hash of the world must be equal on both, leave `Camera` and `CameraFollow` out of it, and do not let the simulation read them.

## In TypeScript

A TypeScript system runs after another one of its phase with the registration it returns: `engine.addSystem(Phase.Update, "followPlayer", follow).after(movement)`, where `movement` is what `addNativeSystem(Phase.Update, "movePlayer")` returned. `after` also takes a name: with `camera2d` on, a TypeScript system of `Phase.Update` needs an order against `"moveCamera"`.

## See also

- [camera2d](../../reference/plugins/camera2d.md): `Camera`, the follow and the limits.
- [Loop](../../reference/contract/loop.md): the order of the phases.
- [Engine and systems in C++](../../reference/cpp/engine-and-systems.md): constraints and sets.
- [Plugins](../../explanation/plugins.md).
