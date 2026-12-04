# Give an ability a cooldown

[Docs](../../README.md#how-to-guides)

Start a dash when a button is pressed, end it after a short time, and allow the next one only after a longer recharge. It assumes a game made from the template ([The game template](../../reference/game-template.md)): the functions go in a file of `native/`, declared in `native/systems.hpp`, and the registration goes in `onStart` of `desktop/main.cpp`.

## Schema

Add to `<game>.oly`:

```
component Dash { ready: u8, active: u8, duration: f32, recharge: f32 }
action dash: button
```

`ready` and `active` are `u8` fields, not tags: a flag that changes on every use stays in the entity's table, where adding and removing a tag would move the entity between tables.

## Code

The system sets the flags and schedules two tasks. The payload carries the player to each task.

```cpp
#include "oly/app/system.hpp"
#include "oly/app/system_descriptor.hpp"
#include "oly/app/task_context.hpp"
#include "systems.hpp"

namespace {
  struct DashTarget {
    oly::ecs::Entity player;
  };
}

void endDash(oly::app::TaskContext& context) {
  game::Dash* dash = context.tryGet<game::Dash>(context.payload<DashTarget>().player);

  if (dash != nullptr) {
    dash->active = 0;
  }
}

void rechargeDash(oly::app::TaskContext& context) {
  game::Dash* dash = context.tryGet<game::Dash>(context.payload<DashTarget>().player);

  if (dash != nullptr) {
    dash->ready = 1;
  }
}

void startDash(oly::app::Query<game::Dash, oly::ecs::With<game::Player>> players, oly::app::Res<const oly::input::ActionMap> actions, oly::app::Tasks tasks) {
  if (!actions->button(game::dash).pressed) {
    return;
  }

  auto player = players.trySingle();

  if (!player) {
    return;
  }

  auto& [entity, dash] = *player;

  if (dash.ready == 0) {
    return;
  }

  dash.ready = 0;
  dash.active = 1;

  tasks.after(dash.duration, endDash, DashTarget{entity});
  tasks.after(dash.recharge, rechargeDash, DashTarget{entity});
}

OLY_SYSTEM(startDash);
```

`tryGet` returns `nullptr` when the player died before the task ran. The movement system reads `active` to change its speed.

**Where you own the `Engine`** (native):

```cpp
engine.actions().bind(game::dash, oly::input::Key::Space);
engine.addSystem<&startDash>(oly::app::UpdateBefore{}, "startDash");

engine.world().spawn(game::Player{}, oly::essentials2d::Position{LogicalWidth / 2.0f, LogicalHeight / 2.0f}, game::Dash{1, 0, 0.2f, 1.0f});
```

For hundreds of entities with their own cooldown, count down a field in a system instead of one task each: [Fire projectiles with a lifetime](projectile-with-a-lifetime.md).

## In TypeScript

The tasks are closures over the entity, so there is no payload:

```ts
engine.addSystem(Phase.UpdateBefore, "startDash", (context) => {
  if (!context.actions.button(dash).pressed) {
    return;
  }

  const player = context.query({ read: [Dash], with: [Player] }).trySingle();

  if (player === null || player.get(Dash).ready === 0) {
    return;
  }

  const entity = player.entity;
  const { duration, recharge } = player.get(Dash);
  context.set(entity, Dash, { ready: 0, active: 1 });

  context.schedule.after(duration, (task) => {
    if (task.isAlive(entity)) {
      task.set(entity, Dash, { active: 0 });
    }
  });
  context.schedule.after(recharge, (task) => {
    if (task.isAlive(entity)) {
      task.set(entity, Dash, { ready: 1 });
    }
  });
});
```

## See also

- [Schedule](../../reference/contract/schedule.md): when a task runs and what its context may do.
- [Schedule in C++](../../reference/cpp/schedule.md): `after`, payloads and `Tasks`.
- [The game clock](../../explanation/game-clock.md): a task against a timer component.
- [Cost model](../../explanation/cost-model.md): why a flag field is cheaper than a tag that comes and goes.
