# Show the score and a HUD

[Docs](../../README.md#how-to-guides)

Keep the score in TypeScript and draw it, with the player's health, over the game in the browser. It assumes a game made by `oly new <game> --environment web` ([The game template](../../reference/game-template.md)): the gameplay is `startGameplay` in `web/src/gameplay.ts`, and the canvas code is in `web/src/game.ts`.

## 1. Declare what the HUD reads

Add to `<game>.oly`:

```
component Health { value: i32 }
event EnemyDied { entity: entity }
```

## 2. Keep the score and draw it

A rule that belongs to no entity, such as the score, can be a plain TypeScript object: a handler updates it and an `Extract` system draws it. `startGameplay` returns it, so a test reads it directly. The drawer gets a `text` method.

`web/src/gameplay.ts`, the template's file with the score and the HUD:

```ts
import { Phase } from "@oly/core";
import type { Engine } from "@oly/core";

import { Position } from "../schema/essentials2d.generated.js";
import { EnemyDied, Health, Player, move } from "../schema/game.generated.js";

const PlayerSize = 16;

export interface Drawer {
  clear(): void;
  square(x: number, y: number, size: number): void;
  text(x: number, y: number, value: string): void;
}

export interface Score {
  kills: number;
}

export function startGameplay(engine: Engine, drawer: Drawer): Score {
  const score: Score = { kills: 0 };

  engine.actions.bind(move, { up: "KeyW", down: "KeyS", left: "KeyA", right: "KeyD" });
  engine.world.spawn([Player, Position, Health], { "essentials2d::Position": { x: 320, y: 180 }, "game::Health": { value: 3 } });

  engine.addNativeSystem(Phase.Update, "movePlayer");

  engine.on(EnemyDied, "countKill", (_context, batch) => {
    score.kills += batch.count;
  });

  engine.addSystem(Phase.Extract, "draw", (context) => {
    drawer.clear();
    context.query({ read: [Position], with: [Player] }).eachBlock((block) => {
      const position = block.read(Position);

      for (let row = 0; row < block.count; ++row) {
        drawer.square(position.x.get(row), position.y.get(row), PlayerSize);
      }
    });
  });

  engine.addSystem(Phase.Extract, "hud", (context) => {
    drawer.text(16, 24, `Score ${score.kills}`);

    const player = context.query({ read: [Health], with: [Player] }).trySingle();

    if (player !== null) {
      drawer.text(16, 48, `Health ${player.get(Health).value}`);
    }
  });

  return score;
}
```

TypeScript systems of one phase run in the order they are added, so `hud` draws after `draw` clears the canvas.

## 3. Draw text on the canvas

In `web/src/game.ts`, the canvas drawer implements `text`, next to `square`:

```ts
text: (x, y, value) => {
  context.fillStyle = "#ffffff";
  context.font = "16px monospace";
  context.fillText(value, x, y);
},
```

The `RecordingDrawer` of `web/tests/smoke.test.ts` implements `Drawer` too: give it a `text` method.

## 4. Check it

```sh
./oly run
```

Open `http://localhost:8000`: the score and the health show at the top left.

## See also

- [Test a web game](test-a-web-game.md): read the returned score in a test.
- [Engine and systems in TypeScript](../../reference/typescript/engine-and-systems.md): `addSystem` and its order.
- [Events in TypeScript](../../reference/typescript/events.md): `on` and the batch.
- [Web boundary](../../explanation/web-boundary.md): why `trySingle` is for one entity.
