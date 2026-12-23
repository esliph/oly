# Make a crowd separate, chase and flock

[Docs](../../README.md#how-to-guides)

Many agents go after a point and keep their distance from each other. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`. It also assumes `PLUGINS sdl_renderer math physics2d crowd2d` in `cmake/game.cmake` ([crowd2d](../../reference/plugins/crowd2d.md), [math](../../reference/plugins/math.md), [physics2d](../../reference/plugins/physics2d.md)).

## Chase and separate

Add to `<game>.oly`:

```
component Chaser { speed: f32, radius: f32 }
```

A [`PointGrid`](../../reference/plugins/crowd2d.md#pointgridt) holds what one agent needs to know of another. Declare it in `native/systems.hpp`:

```cpp
#include "oly/app/system_parameters.hpp"
#include "oly/crowd2d/point_grid.hpp"
#include "oly/ecs/query.hpp"
#include "oly/physics2d/schema.generated.hpp"
#include "schema.generated.hpp"

struct ChaserNeighbour {
  float x;
  float y;
  float radius;
  oly::ecs::Entity entity;
};

void fillGrid(oly::app::Query<const oly::essentials2d::Position, const game::Chaser> chasers, oly::app::Res<oly::crowd2d::PointGrid<ChaserNeighbour>> grid);
void chaseAndSeparate(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players,
                      oly::app::Query<const oly::essentials2d::Position, const game::Chaser, oly::physics2d::Body> chasers,
                      oly::app::Res<const oly::crowd2d::PointGrid<ChaserNeighbour>> grid, const oly::app::StepInfo& step);
```

In `native/crowd.cpp`:

```cpp
#include <tuple>

#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/crowd2d/flocking.hpp"
#include "oly/math/curves.hpp"
#include "oly/math/vector.hpp"
#include "systems.hpp"

namespace {
  // Initial values, not measured.
  constexpr float LargestRadius = 10.0f;
  constexpr float SeparationSpeed = 200.0f;
  constexpr float TurnRate = 8.0f;
}

void fillGrid(oly::app::Query<const oly::essentials2d::Position, const game::Chaser> chasers, oly::app::Res<oly::crowd2d::PointGrid<ChaserNeighbour>> grid) {
  grid->clear();

  chasers.each([&](oly::ecs::Entity entity, const oly::essentials2d::Position& position, const game::Chaser& chaser) {
    grid->add({position.x, position.y, chaser.radius, entity});
  });

  grid->build();
}

void chaseAndSeparate(oly::app::Query<const oly::essentials2d::Position, oly::ecs::With<game::Player>> players,
                      oly::app::Query<const oly::essentials2d::Position, const game::Chaser, oly::physics2d::Body> chasers,
                      oly::app::Res<const oly::crowd2d::PointGrid<ChaserNeighbour>> grid, const oly::app::StepInfo& step) {
  auto player = players.trySingle();

  if (!player) {
    return;
  }

  const oly::math::Vector2 target = oly::math::vectorOf(std::get<1>(*player));
  const float blend = oly::math::approach(TurnRate, step.fixedDeltaTime);

  chasers.eachParallel([&](oly::app::BlockContext<oly::app::NoOutput>&, oly::ecs::Entity self, const oly::essentials2d::Position& position, const game::Chaser& chaser, oly::physics2d::Body& body) {
    const oly::math::Vector2 center = oly::math::vectorOf(position);
    oly::math::Vector2 desired = oly::math::normalizeOr(target - center, {0.0f, 0.0f}) * chaser.speed;

    grid->forEachWithin(center, chaser.radius + LargestRadius, [&](const ChaserNeighbour& other) {
      if (other.entity != self) {
        desired = desired + oly::crowd2d::separation(center, oly::math::vectorOf(other), chaser.radius + other.radius) * SeparationSpeed;
      }
    });

    const oly::math::Vector2 velocity = oly::math::mix(oly::math::Vector2{body.velocityX, body.velocityY}, desired, blend);

    body = oly::physics2d::Body{velocity.x, velocity.y};
  });
}

OLY_SYSTEM(fillGrid);
OLY_SYSTEM(chaseAndSeparate);
```

The search radius must reach the largest sum of two radii, here `chaser.radius + LargestRadius`: a shorter search misses a pair that still pushes.

**Where you own the `Engine`** (native), in `onStart`:

```cpp
engine.world().insertResource(oly::crowd2d::PointGrid<ChaserNeighbour>{30.0f});
engine.addSystem<&fillGrid>(oly::app::UpdateBefore{}, "fillGrid");
engine.addSystem<&chaseAndSeparate>(oly::app::Update{}, "chaseAndSeparate").after<&movePlayer>();

for (int index = 0; index < 200; ++index) {
  const float column = static_cast<float>(index % 20);
  const float row = static_cast<float>(index / 20);

  engine.world().spawn(game::Chaser{60.0f, 6.0f}, oly::essentials2d::Position{20.0f + column * 12.0f, 20.0f + row * 12.0f}, oly::physics2d::Body{0.0f, 0.0f});
}
```

`fillGrid` runs before the step's systems, so the grid holds the positions of the previous step. `chaseAndSeparate` reads the `Position` of the player, which `movePlayer` writes, so the two need an order.

## Separate, align and group

A school of fish does not chase: each one follows what its neighbours do. Its neighbour carries the velocity. Add to `<game>.oly`:

```
tag Fish
```

Add to `native/systems.hpp`:

```cpp
struct FishNeighbour {
  float x;
  float y;
  float velocityX;
  float velocityY;
  oly::ecs::Entity entity;
};

void fillSchool(oly::app::Query<const oly::essentials2d::Position, const oly::physics2d::Body, oly::ecs::With<game::Fish>> fish, oly::app::Res<oly::crowd2d::PointGrid<FishNeighbour>> grid);
void steerFish(oly::app::Query<const oly::essentials2d::Position, oly::physics2d::Body, oly::ecs::With<game::Fish>> fish, oly::app::Res<const oly::crowd2d::PointGrid<FishNeighbour>> grid,
               const oly::app::StepInfo& step);
```

In `native/school.cpp`:

```cpp
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/crowd2d/flocking.hpp"
#include "oly/math/vector.hpp"
#include "systems.hpp"

namespace {
  // Initial values, not measured.
  constexpr float PersonalSpace = 12.0f;
  constexpr float SightRadius = 40.0f;
}

void fillSchool(oly::app::Query<const oly::essentials2d::Position, const oly::physics2d::Body, oly::ecs::With<game::Fish>> fish, oly::app::Res<oly::crowd2d::PointGrid<FishNeighbour>> grid) {
  grid->clear();

  fish.each([&](oly::ecs::Entity entity, const oly::essentials2d::Position& position, const oly::physics2d::Body& body) {
    grid->add({position.x, position.y, body.velocityX, body.velocityY, entity});
  });

  grid->build();
}

void steerFish(oly::app::Query<const oly::essentials2d::Position, oly::physics2d::Body, oly::ecs::With<game::Fish>> fish, oly::app::Res<const oly::crowd2d::PointGrid<FishNeighbour>> grid,
               const oly::app::StepInfo& step) {
  fish.eachParallel([&, deltaTime = step.fixedDeltaTime](oly::app::BlockContext<oly::app::NoOutput>&, oly::ecs::Entity self, const oly::essentials2d::Position& position, oly::physics2d::Body& body) {
    const oly::math::Vector2 center = oly::math::vectorOf(position);
    oly::crowd2d::Flock flock(center, oly::math::Vector2{body.velocityX, body.velocityY}, PersonalSpace);

    grid->forEachWithin(center, SightRadius, [&](const FishNeighbour& other) {
      if (other.entity != self) {
        flock.add(oly::math::vectorOf(other), oly::math::Vector2{other.velocityX, other.velocityY});
      }
    });

    const oly::math::Vector2 change = flock.separation() * 900.0f + flock.alignment() * 3.4f + flock.cohesion() * 2.0f;

    body.velocityX += change.x * deltaTime;
    body.velocityY += change.y * deltaTime;
  });
}

OLY_SYSTEM(fillSchool);
OLY_SYSTEM(steerFish);
```

The weights 900, 3.4 and 2 set how strong each of the three is. `steerFish` writes `Body` in parallel because it reads the other fish from the grid, never their live `Body`.

In `onStart`:

```cpp
engine.world().insertResource(oly::crowd2d::PointGrid<FishNeighbour>{SchoolCellSize});
engine.addSystem<&fillSchool>(oly::app::UpdateBefore{}, "fillSchool");
engine.addSystem<&steerFish>(oly::app::Update{}, "steerFish").after<&chaseAndSeparate>();

for (int index = 0; index < 100; ++index) {
  const float column = static_cast<float>(index % 10);
  const float row = static_cast<float>(index / 10);

  engine.world().spawn(game::Fish{}, oly::essentials2d::Position{300.0f + column * 16.0f, 100.0f + row * 16.0f}, oly::physics2d::Body{20.0f, 0.0f});
}
```

`SchoolCellSize` is a constant of `main.cpp`, about the sight radius: `constexpr float SchoolCellSize = 40.0f;`. `steerFish` and `chaseAndSeparate` both write `Body`, so they need an order.

## When to use `ColliderIndex`

[`ColliderIndex`](../../reference/plugins/physics2d.md#colliderindex) answers questions about shapes and rays. Use `PointGrid` when many agents look at each other in every step ([the measurement](../../reference/benchmarks/crowd2d/README.md#against-colliderindex)).

## See also

- [crowd2d](../../reference/plugins/crowd2d.md): the contract of `PointGrid`, `separation` and `Flock`.
- [Find the nearest entity](find-the-nearest-entity.md).
- [Keep the hot path fast](../keep-the-hot-path-fast.md).
